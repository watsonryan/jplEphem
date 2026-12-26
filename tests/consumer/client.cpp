/**
 * @file client.cpp
 * @brief Query a synthetic kernel through the installed or embedded C++23 target.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#include <jpl_eph/jpl_eph.hpp>

#include "../fixture.hpp"

#include <cmath>
#include <expected>
#include <memory>
#include <type_traits>
#include <utility>

int main() {
  using namespace jpl::eph;
  const test::Scratch tmp;
  const auto path = tmp.dir / u8"Δ orbit 月.de";
  const auto missing = Ephemeris::open(path);
  if (missing || missing.error().code != ErrorCode::kIo)
    return 1;
  test::write_kernel(path);
  auto model = Ephemeris::open(path);
  static_assert(
      std::is_same_v<decltype(model), std::expected<std::shared_ptr<const Ephemeris>, Status>>);
  if (!model)
    return 1;

  Workspace workspace;
  const TdbEpoch epoch{test::start + 16.0};
  const auto pair = (*model)->earth_ephemeris(epoch, DerivativeOrder::velocity, workspace);
  const auto moon =
      (*model)->state_si(epoch, Body::Moon, Body::Earth, DerivativeOrder::position, workspace);
  const bool valid = pair && moon && std::abs(pair->sun.velocity_mps[1] - 1000.0) < 1e-8 &&
                     std::abs(moon->position_m[0] - 82000.0) < 1e-8 &&
                     pair->moon.position_m == moon->position_m;
  if (!valid || (*model)->path() != std::filesystem::canonical(path) ||
      !(*model)->metadata().series[9].available())
    return 1;
  Workspace worker = std::move(workspace);
  const std::array<TdbEpoch, 2> times{{epoch, {test::start - 1}}};
  std::array<EarthEphemeris, 2> samples{};
  const auto batch =
      (*model)->earth_ephemeris_batch(times, DerivativeOrder::velocity, samples, worker);
  return !batch && batch.error().completed == 1 &&
                 batch.error().status.code == ErrorCode::kOutOfRange && samples[0].sun == pair->sun
             ? 0
             : 1;
}
