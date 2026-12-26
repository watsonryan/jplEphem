/**
 * @file earth_moon.cpp
 * @brief Print the Moon's geocentric state at the midpoint of a JPL kernel.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#include <jpl_eph/jpl_eph.hpp>

#include <iomanip>
#include <iostream>
#include <numeric>

int main(int argc, char **argv) {
  using namespace jpl::eph;
  if (argc != 2) {
    std::cerr << "Usage: jpl_eph_example <binary-ephemeris>\n";
    return 2;
  }
  const auto model = Ephemeris::open(argv[1]);
  if (!model) {
    std::cerr << model.error().message << '\n';
    return 1;
  }
  const auto &meta = (*model)->metadata();
  const auto jd = std::midpoint(meta.ephem_start, meta.ephem_end);
  Workspace workspace;
  const auto state = (*model)->state_si(TdbEpoch{jd}, Body::Moon, Body::Earth,
                                        DerivativeOrder::velocity, workspace);
  if (!state) {
    std::cerr << state.error().message << '\n';
    return 1;
  }
  const auto &position = state->position_m;
  const auto &velocity = state->velocity_mps;
  std::cout << std::setprecision(16) << "JD TDB " << jd << "\nPosition (m) " << position[0] << ' '
            << position[1] << ' ' << position[2] << "\nVelocity (m/s) " << velocity[0] << ' '
            << velocity[1] << ' ' << velocity[2] << '\n';
}
