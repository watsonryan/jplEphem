/**
 * @file arguments.hpp
 * @brief Parse numeric arguments for the ephemeris tools.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <string_view>

namespace jpl::eph::cli {

/// Accept a finite number only if the entire field was consumed.
inline bool number(const char *text, double &value) {
  char *end = nullptr;
  errno = 0;
  value = std::strtod(text, &end);
  return end != text && *end == '\0' && errno != ERANGE && std::isfinite(value);
}

/// Parse a decimal integer without discarding trailing characters.
inline bool integer(std::string_view text, int &value) {
  if (text.starts_with('+'))
    text.remove_prefix(1);
  const auto end = text.data() + text.size();
  const auto [ptr, error] = std::from_chars(text.data(), end, value);
  return error == std::errc{} && ptr == end;
}

/// Convert a Julian year to a Julian date, with J2000 at 2451545.0.
inline double year_to_jd(double year) { return 2451545.0 + (year - 2000.0) * 365.25; }

/// Parse an ordered pair of Julian years.
inline bool years(const char *start, const char *end, double &first, double &last) {
  if (!number(start, first) || !number(end, last))
    return false;
  first = year_to_jd(first);
  last = year_to_jd(last);
  return std::isfinite(first) && std::isfinite(last) && first <= last;
}

} // namespace jpl::eph::cli
