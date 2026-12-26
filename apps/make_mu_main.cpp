/**
 * @file make_mu_main.cpp
 * @brief Write asteroid GM relative to the conventional solar GM.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#include "arguments.hpp"
#include "jpl_eph/jpl_eph.hpp"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

namespace {

/// Conventional solar GM in AU³/day² used by the original mu table.
constexpr double kSolarGm = 0.01720209895 * 0.01720209895;
using Table = std::map<int, std::string>;

/// Read the optional NumberedMPs table with names beginning in column ten.
Table read_names(std::istream &in) {
  Table names;
  for (std::string line; std::getline(in, line);) {
    int id{};
    if (line.size() < 10 || !(std::istringstream(line.substr(0, 9)) >> id) || id <= 0)
      continue;
    auto label = line.substr(9);
    label.erase(label.find_last_not_of(" \t\r\n") + 1);
    names[id] = std::move(label);
  }
  return names;
}

/// Format MAxxxx constants in numeric order, including optional names.
Table mass_lines(const jpl::eph::Ephemeris &model, const Table &names) {
  Table lines;
  for (std::size_t i = 0; i < model.constant_names().size(); ++i) {
    const auto &name = model.constant_names()[i];
    const std::string_view key(name.data(), name.size());
    int id{};
    if (!key.starts_with("MA") || !jpl::eph::cli::integer(key.substr(2), id) || id <= 0)
      continue;
    std::ostringstream line;
    line << std::setw(6) << id << std::scientific << std::setw(12) << std::setprecision(5)
         << model.constant_values()[i] / kSolarGm;
    const auto it = names.find(id);
    if (it != names.end() && !it->second.empty())
      line << ' ' << it->second;
    lines[id] = line.str();
  }
  return lines;
}

} // namespace

/// Replace matching rows in the requested template, then append new asteroids.
int main(int argc, char **argv) {
  if (argc < 2 || argc > 4) {
    std::cerr << "usage: make_mu <ephemeris-file> [numbered-mps-file] [mu-template]\n";
    return 2;
  }

  const auto model = jpl::eph::Ephemeris::open(argv[1]);
  if (!model) {
    std::cerr << model.error().message << '\n';
    return 1;
  }
  Table names;
  if (argc >= 3 && *argv[2]) {
    std::ifstream in(std::filesystem::path{argv[2]});
    if (!in) {
      std::cerr << "Cannot open " << argv[2] << '\n';
      return 1;
    }
    names = read_names(in);
    if (in.bad())
      return 1;
  }

  auto lines = mass_lines(**model, names);
  if (argc == 4 && *argv[3]) {
    std::ifstream in(std::filesystem::path{argv[3]});
    if (!in) {
      std::cerr << "Cannot open " << argv[3] << '\n';
      return 1;
    }
    for (std::string text; std::getline(in, text);) {
      int id{};
      if ((std::istringstream(text) >> id) && lines.contains(id)) {
        std::cout << lines.at(id) << '\n';
        lines.erase(id);
      } else {
        std::cout << text << '\n';
      }
    }
    if (in.bad())
      return 1;
  }
  for (const auto &[id, line] : lines)
    std::cout << line << '\n';
  return std::cout.flush() ? 0 : 1;
}
