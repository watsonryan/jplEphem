/**
 * @file masses_main.cpp
 * @brief Print mass ratios and GM values from the kernel's constant table.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#include "jpl_eph/jpl_eph.hpp"

#include <array>
#include <iomanip>
#include <iostream>
#include <string_view>

/// Report available bodies, deriving Earth and Moon from the barycenter and EMRAT.
int main(int argc, char **argv) {
  if (argc != 2) {
    std::cerr << "usage: masses <ephemeris-file>\n";
    return 2;
  }

  const auto model = jpl::eph::Ephemeris::open(argv[1]);
  if (!model) {
    std::cerr << model.error().message << '\n';
    return 1;
  }
  const auto &eph = **model;
  constexpr std::array names{"Sun ", "Merc", "Venu", "EMB ", "Mars", "Jupi", "Satu", "Uran",
                             "Nept", "Plut", "Eart", "Moon", "Cere", "Pall", "Juno", "Vest"};
  std::array<double, names.size()> gm{};
  double emrat = eph.metadata().emrat;
  for (std::size_t i = 0; i < eph.constant_names().size(); ++i) {
    const auto &key = eph.constant_names()[i];
    const std::string_view name(key.data(), key.size());
    const double value = eph.constant_values()[i];
    if (name == "GMS   ")
      gm[0] = value;
    else if (name == "GMB   ")
      gm[3] = value;
    else if (name == "EMRAT ")
      emrat = value;
    else if (name.starts_with("GM") && name[3] == ' ' && name[2] >= '1' && name[2] <= '9' &&
             name[2] != '3')
      gm[name[2] - '0'] = value;
    else if (name.starts_with("MA000") && name[5] >= '1' && name[5] <= '4')
      gm[11 + name[5] - '0'] = value;
  }
  if (!(gm[0] > 0.0) || !(emrat > 0.0)) {
    std::cerr << "The ephemeris lacks a positive solar GM or Earth-Moon mass ratio.\n";
    return 1;
  }
  gm[11] = gm[3] / (1.0 + emrat);
  gm[10] = gm[3] - gm[11];

  const double au = eph.metadata().au_km;
  constexpr double seconds_per_day = 86400.0;
  std::cout
      << "Data from " << argv[1] << "\n"
      << "       mass(obj)/mass(sun)   mass(sun)/mass(obj)    GM (km^3/s^2)  GM (AU^3/day^2)\n"
      << std::scientific << std::setprecision(15);
  for (std::size_t i = 0; i < gm.size(); ++i) {
    if (gm[i] <= 0.0)
      continue;
    const double gm_km3_s2 = gm[i] * au * au * au / (seconds_per_day * seconds_per_day);
    std::cout << names[i] << ' ' << gm[i] / gm[0] << ' ' << gm[0] / gm[i] << ' ' << gm_km3_s2 << ' '
              << gm[i] << '\n';
  }
  return std::cout.flush() ? 0 : 1;
}
