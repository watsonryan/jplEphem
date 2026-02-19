// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Minimal CLI smoke utility.

#include "jpl_eph/jpl_eph.hpp"

#include <iostream>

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
  std::cout << "opened: " << model.value()->Path() << "\n";
  return 0;
}
