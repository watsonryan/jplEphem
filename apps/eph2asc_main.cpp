/**
 * @file eph2asc_main.cpp
 * @brief Write DE coefficient records in JPL ASCII format.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#include "arguments.hpp"
#include "binary_reader.hpp"
#include "file_format.hpp"
#include "jpl_eph/jpl_eph.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

/// JPL prints a signed fraction with a D exponent and three fields per line.
bool write_field(double value, bool end_line) {
  if (!std::isfinite(value))
    return false;
  char field[32]{};
  // Format a single leading digit first to carry rounding into the exponent.
  const int length = std::snprintf(field, sizeof(field), "%.15E", std::abs(value));
  if (length < 0 || length >= static_cast<int>(sizeof(field)) || field[17] != 'E')
    return false;
  const int exponent = value == 0.0 ? 0 : std::atoi(field + 18) + 1;
  return std::printf("   %c0.%c%.15sD%+03d%s", std::signbit(value) ? '-' : ' ', field[0], field + 2,
                     exponent, end_line ? "\n" : "") >= 0;
}

} // namespace

/// Read complete coefficient records that intersect the selected Julian years.
int main(int argc, char **argv) {
  double first{}, last{};
  if (argc != 4 || !jpl::eph::cli::years(argv[2], argv[3], first, last)) {
    std::fprintf(stderr, "usage: eph2asc <ephemeris> <start-year> <end-year>\n");
    return 2;
  }
  const auto model = jpl::eph::Ephemeris::open(argv[1]);
  if (!model) {
    std::fprintf(stderr, "%s\n", model.error().message.c_str());
    return 1;
  }
  const auto &meta = (*model)->metadata();
  first = std::max(first, meta.ephem_start);
  last = std::min(last, meta.ephem_end);
  if (first > last || first >= meta.ephem_end) {
    std::fprintf(stderr, "Requested years are outside the ephemeris.\n");
    return 1;
  }
  const auto begin = static_cast<std::uint32_t>((first - meta.ephem_start) / meta.ephem_step);
  const auto count =
      static_cast<std::uint32_t>((meta.ephem_end - meta.ephem_start) / meta.ephem_step);
  const auto end =
      std::min(count - 1, static_cast<std::uint32_t>((last - meta.ephem_start) / meta.ephem_step));

  jpl::eph::internal::BinaryReader reader((*model)->path().string());
  std::vector<double> data(meta.ncoeff);
  for (auto i = begin; i <= end; ++i) {
    const auto loaded = jpl::eph::internal::ReadRecord(reader, meta, i, data);
    if (!loaded) {
      std::fprintf(stderr, "%s\n", loaded.error().message.c_str());
      return 1;
    }
    const auto written = static_cast<std::size_t>(i - begin) + 1;
    if (std::printf("%6zu%6zu\n", written, data.size()) < 0)
      return 1;
    for (std::size_t j = 0; j < (data.size() + 2) / 3 * 3; ++j) {
      if (!write_field(j < data.size() ? data[j] : 0.0, j % 3 == 2)) {
        std::fprintf(stderr, "Cannot encode or write coefficient %zu in record %zu.\n", j, written);
        return 1;
      }
    }
  }
  return std::fflush(stdout) == 0 ? 0 : 1;
}
