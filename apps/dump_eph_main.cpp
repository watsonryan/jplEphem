/**
 * @file dump_eph_main.cpp
 * @brief Dump key ephemeris metadata and constant summary.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later

#include "jpl_eph/jpl_eph.hpp"

#include <algorithm>
#include <iomanip>
#include <iostream>
#include <limits>
#include <string>

int main(int argc, char **argv) {
  if (argc != 2) {
    std::cerr << "usage: dump_eph <path-to-eph>\n";
    return 2;
  }

  const auto model = jpl::eph::Ephemeris::open(argv[1]);
  if (!model) {
    std::cerr << "open failed: " << model.error().message << "\n";
    return 1;
  }

  const auto &m = (*model)->metadata();
  std::cout << std::setprecision(std::numeric_limits<double>::max_digits10) << "name: " << m.name
            << "\n";
  std::cout << "start_jd: " << m.ephem_start << "\n";
  std::cout << "end_jd: " << m.ephem_end << "\n";
  std::cout << "step_days: " << m.ephem_step << "\n";
  std::cout << "ncon: " << m.ncon << "\n";
  std::cout << "au_km: " << m.au_km << "\n";
  std::cout << "emrat: " << m.emrat << "\n";
  std::cout << "kernel_size_words: " << m.kernel_size << "\n";
  std::cout << "record_size_bytes: " << m.recsize << "\n";
  std::cout << "ncoeff: " << m.ncoeff << "\n";
  std::cout << "swap_bytes: " << (m.swap_bytes ? 1 : 0) << "\n";

  const auto &names = (*model)->constant_names();
  const auto &values = (*model)->constant_values();
  const std::size_t count = std::min<std::size_t>(names.size(), 10);
  for (std::size_t i = 0; i < count; ++i) {
    std::string name(names[i].data(), names[i].size());
    std::cout << "const[" << i << "] " << name << " = " << values[i] << "\n";
  }

  return 0;
}
