/**
 * @file batch_test.cpp
 * @brief Compare scalar and batch results across record boundaries and failures.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#include "fixture.hpp"
#include "jpl_eph/jpl_eph.hpp"
#include <iostream>

int main() {
  using namespace jpl::eph;
  using enum DerivativeOrder;
  using enum Body;
  const test::Scratch tmp;
  const auto file = tmp.dir / "batch.de";
  test::write_kernel(file);
  const auto model = Ephemeris::open(file).value();
  Workspace batch, scalar;
  using test::start;
  const std::array<TdbEpoch, 6> times{
      {{start}, {start + 64}, {start + 32}, {start + 32, 1e-12}, {start + 5}, {start + 5}}};
  std::array<CartesianState, times.size()> output{};
  std::array<EarthEphemeris, times.size()> pairs{};
  for (auto order : {position, velocity, acceleration}) {
    if (!model->state_si_batch(times, Moon, Earth, order, output, batch) ||
        !model->earth_ephemeris_batch(times, order, pairs, batch))
      return 1;
    for (std::size_t i = 0; i < times.size(); ++i) {
      const auto sun = model->state_si(times[i], Sun, Earth, order, scalar).value();
      const auto moon = model->state_si(times[i], Moon, Earth, order, scalar).value();
      if (output[i] != moon || pairs[i].moon != moon || pairs[i].sun != sun) {
        std::cerr << "Different state at sample " << i << '\n';
        return 1;
      }
    }
  }
  if (!model->state_si_batch({}, Moon, Earth, velocity, {}, batch) ||
      !model->earth_ephemeris_batch({}, velocity, {}, batch))
    return 1;

  // A truncated kernel still covers the last instant before the second record.
  const auto partial = tmp.dir / "partial.de";
  test::write_kernel(partial, 1., 1);
  const auto truncated = Ephemeris::open(partial).value();
  const std::array<TdbEpoch, 3> boundary{{{start + 32, -1.e-12}, {start + 32}, {start}}};
  if (!model->validate_records({start + 64}, {start}) ||
      model->validate_records({start, -1.e-12}, {start}) ||
      model->validate_records({start}, {start + 64, 1.e-12}) ||
      !truncated->validate_records(boundary[2], boundary[0]) ||
      truncated->validate_records(boundary[1], boundary[1]) ||
      truncated->validate_records(boundary[1], boundary[0])) {
    std::cerr << "Record coverage must respect split TDB boundaries in both directions\n";
    return 1;
  }
  std::array<EarthEphemeris, 3> samples{};
  const auto failed = truncated->earth_ephemeris_batch(boundary, velocity, samples, batch);
  if (failed || failed.error().completed != 1 || failed.error().status.code != ErrorCode::kIo ||
      samples[0].moon.position_m[0] == 0 || samples[1].moon.position_m[0] != 0 ||
      samples[2].moon.position_m[0] != 0) {
    std::cerr << "Truncated file must fail at the first epoch of the missing record\n";
    return 1;
  }

  // Reject a short output before the first write, even when some samples fit.
  const auto prior = output;
  const auto short_result =
      model->state_si_batch(times, Moon, Earth, velocity, std::span(output).first(2), batch);
  if (short_result || short_result.error().completed != 0 ||
      short_result.error().status.code != ErrorCode::kInvalidArgument || output != prior)
    return 1;

  // Both APIs must identify the first bad epoch and preserve the remaining slots.
  const CartesianState marker{{-1, -2, -3}};
  for (std::size_t stop : {0u, 2u, 5u}) {
    auto invalid = times;
    invalid[stop].jd = start - 1;
    output.fill(marker);
    pairs.fill({marker, marker});
    const auto states = model->state_si_batch(invalid, Moon, Earth, velocity, output, batch);
    const auto combined = model->earth_ephemeris_batch(invalid, velocity, pairs, batch);
    for (const auto *result : {&states, &combined}) {
      if (*result || result->error().completed != stop ||
          result->error().status.code != ErrorCode::kOutOfRange ||
          result->error().status.message.empty())
        return 1;
    }
    for (std::size_t i = 0; i < times.size(); ++i) {
      const auto expected = i < stop ? model->earth_ephemeris(times[i], velocity, scalar).value()
                                     : EarthEphemeris{marker, marker};
      if (pairs[i].sun != expected.sun || pairs[i].moon != expected.moon ||
          output[i] != expected.moon)
        return 1;
    }
  }
  return 0;
}
