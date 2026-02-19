// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Dumps planetary/lunar/major-asteroid masses from JPL ephemeris constants.

#include "jpl_eph/jpl_eph_c.h"

#include <array>
#include <cmath>
#include <cstring>
#include <iostream>

namespace {

/** Seconds per day conversion factor for GM unit conversion. */
constexpr double kSecondsPerDay = 86400.0;

/** Number of mass entries printed by this utility. */
constexpr int kMassCount = 16;

/** Prints utility usage. */
void PrintUsage() {
  std::cerr << "usage: masses <ephemeris-file>\n";
}

}  // namespace

/** Entry point for the `masses` utility. */
int main(int argc, char** argv) {
  if (argc != 2) {
    PrintUsage();
    return 2;
  }

  void* eph = jpl_init_ephemeris(argv[1], nullptr, nullptr);
  if (eph == nullptr) {
    std::cerr << "failed to load ephemeris: error " << jpl_init_error_code() << "\n";
    return 1;
  }

  std::array<double, kMassCount> masses{};
  constexpr std::array<const char*, kMassCount> names = {
      "Sun ", "Merc", "Venu", "EMB ", "Mars", "Jupi", "Satu", "Uran",
      "Nept", "Plut", "Eart", "Moon", "Cere", "Pall", "Juno", "Vest"};

  double emrat = 0.0;
  double gmb = 0.0;
  double au_in_km = jpl_get_double(eph, JPL_EPHEM_AU_IN_KM);

  const int n_constants = static_cast<int>(jpl_get_long(eph, JPL_EPHEM_N_CONSTANTS));
  for (int i = 0; i < n_constants; ++i) {
    char cname[7]{};
    const double val = jpl_get_constant(i, eph, cname);

    if (cname[0] == 'G' && cname[1] == 'M' && cname[3] == ' ') {
      switch (cname[2]) {
        case 'S':
          masses[0] = val;
          break;
        case 'B':
          gmb = val;
          break;
        case '1':
        case '2':
        case '4':
        case '5':
        case '6':
        case '7':
        case '8':
        case '9':
          masses[cname[2] - '0'] = val;
          break;
        default:
          break;
      }
    }

    if (std::memcmp(cname, "EMRAT ", 6) == 0) {
      emrat = val;
    }

    if (std::memcmp(cname, "MA000", 5) == 0) {
      const int idx = cname[5] - '0';
      if (idx >= 1 && idx <= 4) {
        masses[idx + 11] = val;
      }
    }
  }

  masses[3] = gmb;
  masses[11] = gmb / (1.0 + emrat);
  masses[10] = gmb - masses[11];

  std::cout << "Data from " << argv[1] << "\n";
  std::cout << "       mass(obj)/mass(sun)   mass(sun)/mass(obj)    GM (km^3/s^2)  GM (AU^3/day^2)\n";
  for (int i = 0; i < kMassCount; ++i) {
    const double ratio = masses[i] / masses[0];
    const double inv_ratio = masses[0] / masses[i];
    const double gm_km3_s2 = masses[i] * au_in_km * au_in_km * au_in_km / (kSecondsPerDay * kSecondsPerDay);
    std::cout.setf(std::ios::scientific);
    std::cout.precision(15);
    std::cout << names[i] << " " << ratio << " " << inv_ratio << " " << gm_km3_s2 << " " << masses[i]
              << "\n";
  }

  jpl_close_ephemeris(eph);
  return 0;
}
