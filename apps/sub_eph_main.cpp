// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Extract sub-ephemeris utility.

#include "jpl_eph/jpl_eph_c.h"

#include <cstdlib>
#include <iostream>

namespace {

constexpr double kJ2000 = 2451545.0;

double YearToJd(const double year) {
  return kJ2000 + (year - 2000.0) * 365.25;
}

}  // namespace

/** Entry point for this CLI utility. */
int main(int argc, char** argv) {
  if (argc != 5) {
    std::cerr << "usage: sub_eph <input-eph> <output-eph> <start-year> <end-year>\n";
    return 2;
  }

  void* ephem = jpl_init_ephemeris(argv[1], nullptr, nullptr);
  if (ephem == nullptr) {
    std::cerr << "failed to load input ephemeris\n";
    return 1;
  }

  const double start_jd = YearToJd(std::atof(argv[3]));
  const double end_jd = YearToJd(std::atof(argv[4]));
  const int rc = make_sub_ephem(ephem, argv[2], start_jd, end_jd);
  jpl_close_ephemeris(ephem);

  if (rc != 0) {
    std::cerr << "make_sub_ephem failed with code " << rc << "\n";
    return 1;
  }
  return 0;
}
