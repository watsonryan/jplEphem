// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Basic parity driver for jpl_pleph path.

#include "jpl_eph/jpl_eph.hpp"

#include <iostream>

/** Entry point for this CLI utility. */
int main(int argc, char** argv) {
  if (argc != 6) {
    std::cerr << "usage: testeph <path-to-eph> <jed_tdb> <target> <center> <vel:0|1>\n";
    return 2;
  }

  const double jed_tdb = std::stod(argv[2]);
  const int target = std::stoi(argv[3]);
  const int center = std::stoi(argv[4]);
  const bool want_velocity = (std::stoi(argv[5]) != 0);

  auto model = jpl::eph::Ephemeris::Open(argv[1]);
  if (!model.has_value()) {
    std::cerr << "open failed: " << model.error().message << "\n";
    return 1;
  }

  jpl::eph::Workspace workspace;
  auto state = model.value()->Pleph(jed_tdb,
                                    static_cast<jpl::eph::Body>(target),
                                    static_cast<jpl::eph::Body>(center),
                                    want_velocity,
                                    workspace);
  if (!state.has_value()) {
    std::cerr << "pleph failed: " << state.error().message << "\n";
    return 1;
  }

  for (std::size_t i = 0; i < state.value().pv.size(); ++i) {
    std::cout << state.value().pv[i] << (i + 1 == state.value().pv.size() ? '\n' : ' ');
  }
  return 0;
}
