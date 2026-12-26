/**
 * @file jpl_eph_info_main.cpp
 * @brief Minimal CLI utility for metadata inspection.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later

#include "jpl_eph/jpl_eph.hpp"

#include <iomanip>
#include <iostream>
#include <limits>

int main(int argc, char **argv) {
  if (argc != 2) {
    std::cerr << "usage: jpl_eph_info <path-to-eph>\n";
    return 2;
  }
  const auto model = jpl::eph::Ephemeris::open(argv[1]);
  if (!model) {
    std::cerr << "open failed: " << model.error().message << "\n";
    return 1;
  }
  const auto &meta = (*model)->metadata();
  std::cout << std::setprecision(std::numeric_limits<double>::max_digits10)
            << "opened: " << (*model)->path() << "\n";
  std::cout << "name: " << meta.name << "\n";
  std::cout << "range: " << meta.ephem_start << " .. " << meta.ephem_end << "\n";
  std::cout << "step: " << meta.ephem_step << " days\n";
  std::cout << "constants: " << meta.ncon << "\n";
  return 0;
}
