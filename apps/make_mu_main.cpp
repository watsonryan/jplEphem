// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Builds asteroid mu list from JPL constants.

#include "jpl_eph/jpl_eph_c.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

/** Solar GM in AU^3/day^2 used by legacy tool output. */
constexpr double kSolarGm = 0.01720209895 * 0.01720209895;

/** Prints utility usage. */
void PrintUsage() {
  std::cerr << "usage: make_mu <ephemeris-file> [numbered-mps-file] [mu-template]\n";
}

/** Returns true if a constant name is MAxxxx asteroid mass. */
bool IsAsteroidMassName(const char* name) {
  return name[0] == 'M' && name[1] == 'A' &&
         std::isdigit(static_cast<unsigned char>(name[2])) != 0;
}

/** Parses asteroid number from MAxxxx constant name. */
int ParseAsteroidNumber(const char* name) {
  return std::atoi(name + 2);
}

/** Loads asteroid names keyed by number from NumberedMPs.txt-like file. */
std::unordered_map<int, std::string> LoadNames(const std::string& path) {
  std::unordered_map<int, std::string> names;
  std::ifstream in(path);
  if (!in.is_open()) {
    return names;
  }

  std::string line;
  while (std::getline(in, line)) {
    if (line.size() < 10) {
      continue;
    }
    const int id = std::atoi(line.c_str());
    if (id <= 0) {
      continue;
    }
    std::string label = (line.size() > 9) ? line.substr(9) : std::string{};
    while (!label.empty() && std::isspace(static_cast<unsigned char>(label.back())) != 0) {
      label.pop_back();
    }
    names[id] = label;
  }
  return names;
}

}  // namespace

/** Entry point for `make_mu` utility. */
int main(int argc, char** argv) {
  if (argc < 2 || argc > 4) {
    PrintUsage();
    return 2;
  }

  const std::string names_path = (argc >= 3) ? argv[2] : "";
  const std::string template_path = (argc >= 4) ? argv[3] : "";

  const auto asteroid_names = names_path.empty() ? std::unordered_map<int, std::string>{}
                                                 : LoadNames(names_path);

  void* eph = jpl_init_ephemeris(argv[1], nullptr, nullptr);
  if (eph == nullptr) {
    std::cerr << "failed to load ephemeris: error " << jpl_init_error_code() << "\n";
    return 1;
  }

  std::vector<std::pair<int, std::string>> generated;
  const int n_constants = static_cast<int>(jpl_get_long(eph, JPL_EPHEM_N_CONSTANTS));
  for (int i = 0; i < n_constants; ++i) {
    char cname[7]{};
    const double value = jpl_get_constant(i, eph, cname);
    if (!IsAsteroidMassName(cname)) {
      continue;
    }

    const int asteroid = ParseAsteroidNumber(cname);
    if (asteroid <= 0) {
      continue;
    }

    const double mu_ratio = value / kSolarGm;
    std::ostringstream oss;
    oss.setf(std::ios::scientific);
    oss << std::setw(6) << asteroid << std::setw(12) << std::setprecision(5) << mu_ratio;
    auto it = asteroid_names.find(asteroid);
    if (it != asteroid_names.end() && !it->second.empty()) {
      oss << " " << it->second;
    }
    oss << "\n";
    generated.emplace_back(asteroid, oss.str());
  }
  jpl_close_ephemeris(eph);

  std::sort(generated.begin(), generated.end(), [](const auto& a, const auto& b) {
    return a.first < b.first;
  });

  std::unordered_map<int, std::string> generated_map;
  for (const auto& [id, line] : generated) {
    generated_map[id] = line;
  }

  if (!template_path.empty()) {
    std::ifstream in(template_path);
    std::string line;
    while (std::getline(in, line)) {
      if (!line.empty() && line[0] == ';') {
        std::cout << line << "\n";
        continue;
      }
      const int id = std::atoi(line.c_str());
      auto it = generated_map.find(id);
      if (it != generated_map.end()) {
        std::cout << it->second;
        generated_map.erase(it);
      } else {
        std::cout << line << "\n";
      }
    }
  }

  for (const auto& [id, line] : generated_map) {
    (void)id;
    std::cout << line;
  }
  return 0;
}
