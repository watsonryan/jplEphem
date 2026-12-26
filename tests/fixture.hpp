/**
 * @file fixture.hpp
 * @brief Write a two-record DE kernel with known linear and quadratic series.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <random>
#include <stdexcept>
#include <string>

namespace test {
inline constexpr double start = 2451544.5;
inline constexpr double au = 149597870.7;

struct Scratch {
  std::filesystem::path dir = std::filesystem::temp_directory_path() /
                              ("jpl-eph-" + std::to_string(std::random_device{}()));
  Scratch() {
    if (!std::filesystem::create_directory(dir))
      throw std::runtime_error("Cannot create test directory");
  }
  ~Scratch() {
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
  }
};

inline void write_kernel(const std::filesystem::path &path, double sign = 1, int records = 2) {
  constexpr std::size_t words = 414;
  std::ofstream stream(path, std::ios::binary);
  stream.exceptions(std::ios::failbit | std::ios::badbit);
  auto put = [&](const auto &value) {
    stream.write(reinterpret_cast<const char *>(&value), sizeof(value));
  };
  stream.write("JPL Planetary Ephemeris DE440", 29);
  stream.seekp(252);
  stream.write("AU    ", 6);
  stream.seekp(2652);
  put(start);
  put(start + 64);
  put(32.0);
  put(std::uint32_t{1});
  put(au);
  put(81.0);
  std::array<std::array<std::uint32_t, 3>, 12> pointers{};
  pointers[0] = {3, 16, 8};
  pointers[2] = {387, 2, 1};
  pointers[9] = {393, 2, 1};
  pointers[10] = {399, 2, 1};
  pointers[11] = {405, 2, 1};
  put(pointers);
  put(std::uint32_t{440});
  put(std::array<std::uint32_t, 3>{409, 2, 1});
  stream.seekp(words * sizeof(double));
  put(au);
  stream.seekp(words * 2 * sizeof(double));
  for (int i = 0; i < records; ++i) {
    std::array<double, words> coeff{};
    coeff[0] = start + i * 32;
    coeff[1] = coeff[0] + 32;
    coeff[2] = 2;
    coeff[3] = 3;
    coeff[4] = 4;
    coeff[386] = 8200;
    coeff[392] = 82;
    coeff[398] = sign * (i + 1) * au;
    coeff[401] = 16 * 86400.0; // y velocity = 1 km/s
    coeff[404] = 1;
    coeff[406] = 2;
    coeff[408] = 3;
    coeff[410] = 4;
    coeff[412] = 5;
    coeff[413] = 32;
    put(coeff);
  }
  stream.close();
}
} // namespace test
