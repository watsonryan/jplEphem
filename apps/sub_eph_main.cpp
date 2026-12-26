/**
 * @file sub_eph_main.cpp
 * @brief Extract complete DE records without changing their byte order or coefficients.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#include "arguments.hpp"
#include "jpl_eph/jpl_eph.hpp"
#include "kernel_output.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

namespace {
/// Update a packed header date in the same byte order as the input file.
void write_date(char *field, double jd, bool swap) {
  auto bits = std::bit_cast<std::uint64_t>(jd);
  if (swap)
    bits = std::byteswap(bits);
  std::memcpy(field, &bits, sizeof(bits));
}
} // namespace

int main(int argc, char **argv) try {
  double first{}, last{};
  if (argc != 5 || !jpl::eph::cli::years(argv[3], argv[4], first, last) || first == last) {
    std::cerr << "usage: sub_eph <input> <output> <start-year> <end-year>\n";
    return 2;
  }
  const auto model = jpl::eph::Ephemeris::open(argv[1]);
  if (!model) {
    std::cerr << model.error().message << '\n';
    return 1;
  }
  const auto &path = (*model)->path();
  const std::filesystem::path output(argv[2]);
  if (std::filesystem::exists(output) && std::filesystem::equivalent(path, output)) {
    std::cerr << "Output would overwrite the input kernel.\n";
    return 1;
  }
  const auto &meta = (*model)->metadata();
  first = std::max(first, meta.ephem_start);
  last = std::min(last, meta.ephem_end);
  if (first >= last) {
    std::cerr << "Requested years are outside the ephemeris.\n";
    return 1;
  }
  const auto begin =
      static_cast<std::int64_t>(std::floor((first - meta.ephem_start) / meta.ephem_step));
  const auto end =
      static_cast<std::int64_t>(std::ceil((last - meta.ephem_start) / meta.ephem_step));

  std::ifstream in(path, std::ios::binary);
  in.exceptions(std::ios::failbit | std::ios::badbit);
  jpl::eph::internal::KernelOutput destination(output);
  auto &out = destination.stream();
  std::vector<char> record(meta.recsize);
  const auto size = static_cast<std::streamsize>(record.size());
  // Record zero holds the date limits. Record one holds the constants.
  in.read(record.data(), size);
  write_date(record.data() + 2652, meta.ephem_start + static_cast<double>(begin) * meta.ephem_step,
             meta.swap_bytes);
  write_date(record.data() + 2660, meta.ephem_start + static_cast<double>(end) * meta.ephem_step,
             meta.swap_bytes);
  out.write(record.data(), size);
  in.read(record.data(), size);
  out.write(record.data(), size);
  in.seekg((begin + 2) * size);
  for (auto i = begin; i < end; ++i) {
    in.read(record.data(), size);
    out.write(record.data(), size);
  }
  destination.finish();
  return 0;
} catch (const std::exception &error) {
  std::cerr << "sub_eph: " << error.what() << '\n';
  return 1;
}
