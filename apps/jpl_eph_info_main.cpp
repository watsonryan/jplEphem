// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Minimal CLI utility for metadata inspection.

#include "jpl_eph/jpl_eph.hpp"

#include <iostream>

/** Entry point for this CLI utility. */
int main(int argc, char** argv) {
  if (argc != 2) {
    std::cerr << "usage: jpl_eph_info <path-to-eph>\n";
    return 2;
  }
  const auto model = jpl::eph::Ephemeris::Open(argv[1]);
  if (!model.has_value()) {
    std::cerr << "open failed: " << model.error().message << "\n";
    return 1;
  }
  const auto& meta = model.value()->GetMetadata();
  std::cout << "opened: " << model.value()->Path() << "\n";
  std::cout << "name: " << meta.name << "\n";
  std::cout << "range: " << meta.ephem_start << " .. " << meta.ephem_end << "\n";
  std::cout << "step: " << meta.ephem_step << " days\n";
  std::cout << "constants: " << meta.ncon << "\n";
  return 0;
}
