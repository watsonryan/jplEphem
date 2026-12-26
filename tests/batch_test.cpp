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
  if (model->state_si_batch(times, Moon, Earth, velocity, {}, batch) ||
      !model->earth_ephemeris_batch({}, velocity, {}, batch))
    return 1;
  auto invalid = times;
  invalid[2].jd = start - 1;
  pairs.fill({});
  const auto status = model->earth_ephemeris_batch(invalid, velocity, pairs, batch);
  if (status || status.error().code != ErrorCode::kOutOfRange || pairs[1].moon.position_m[0] == 0 ||
      pairs[2].moon.position_m[0] != 0 || pairs[3].moon.position_m[0] != 0)
    return 1;
  return 0;
}
