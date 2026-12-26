/**
 * @file asc2eph_main.cpp
 * @brief Convert JPL ASCII headers and coefficient files to a binary DE kernel.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
/* asc2eph.cpp: convert ASCII JPL ephemerides to binary

Copyright (C) 2011, Project Pluto

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA
02110-1301, USA.    */

// Based on JPL Fortran, ASC2EPH.C by Piotr A. Dybczynski (1997), and
// the subsequent changes by Bill J. Gray.
#include "arguments.hpp"
#include "kernel_output.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
namespace fs = std::filesystem;
using namespace jpl::eph::cli;
using std::runtime_error;

struct Options {
  fs::path directory{"."};
  fs::path header;
  fs::path output;
  std::string release;
  double start = std::numeric_limits<double>::lowest();
  double end = std::numeric_limits<double>::max();
  int verbose{};
};

/// Accept JPL release suffixes (e.g. 440, 430t) and either years or Julian dates.
Options arguments(int argc, char **argv) {
  Options options;
  bool have_path = false;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (!arg.starts_with('-') && !have_path) {
      options.directory = arg;
      have_path = true;
    } else if (arg == "-v" || arg == "-v1" || arg == "-v2") {
      options.verbose = arg == "-v2" ? 2 : 1;
    } else if (arg.size() <= 2) {
      throw std::invalid_argument("Missing option value.");
    } else if (arg.starts_with("-d")) {
      options.release = arg.substr(2);
    } else if (arg.starts_with("-o")) {
      options.output = arg.substr(2);
    } else if (arg.starts_with("-h")) {
      options.header = arg.substr(2);
    } else if (arg.starts_with("-r")) {
      const auto comma = arg.find(',');
      if (comma == std::string::npos || !number(arg.substr(2, comma - 2).c_str(), options.start) ||
          !number(arg.c_str() + comma + 1, options.end))
        throw std::invalid_argument("Expected two finite years or Julian dates.");
      if (options.start < 30000)
        options.start = year_to_jd(options.start);
      if (options.end < 30000)
        options.end = year_to_jd(options.end);
      if (!std::isfinite(options.start) || !std::isfinite(options.end) ||
          options.start >= options.end)
        throw std::invalid_argument("Expected an increasing epoch range.");
    } else {
      throw std::invalid_argument("Unknown argument: " + arg);
    }
  }
  if (argc < 2)
    throw std::invalid_argument("Specify the input directory or a DE release.");
  if (options.release.empty()) {
    const auto ext = options.output.extension().string();
    options.release = ext.size() > 1 && ext[1] >= '0' && ext[1] <= '9' ? ext.substr(1) : "405";
  }
  if (options.header.empty())
    options.header = "header." + options.release;
  options.header = options.directory / options.header;
  if (options.output.empty())
    options.output = "jpleph." + options.release;
  return options;
}

/// Return the next nonblank header or coefficient line.
std::string next_line(std::istream &in) {
  std::string line;
  while (std::getline(in, line)) {
    if (line.ends_with('\r'))
      line.pop_back();
    if (line.find_first_not_of(" \t") != std::string::npos)
      return line;
  }
  throw runtime_error("Unexpected end of ASCII ephemeris.");
}

void group(std::istream &in, int expected) {
  std::string label;
  int id{};
  if (!(in >> label >> id) || label != "GROUP" || id != expected)
    throw runtime_error("Expected GROUP " + std::to_string(expected));
}

/// JPL uses Fortran's D notation for the exponent.
double read_number(std::istream &in) {
  std::string token;
  double result{};
  if (!(in >> token))
    throw runtime_error("Missing coefficient.");
  std::ranges::replace(token, 'D', 'E');
  if (!number(token.c_str(), result))
    throw runtime_error("Invalid coefficient: " + token);
  return result;
}

struct Header {
  std::vector<char> bytes;
  std::vector<double> values;
  double start{}, end{}, step{};

  /// Binary DE fields are packed, so write them without unaligned loads or stores.
  template <class T> void put(std::size_t offset, T value) {
    if (offset + sizeof(T) > bytes.size())
      throw runtime_error("Header exceeds record size.");
    std::memcpy(bytes.data() + offset, &value, sizeof(value));
  }
};

/// Pack the fixed DE header followed by extra names, lunar rates and TT minus TDB.
Header read_header(const Options &options) {
  std::ifstream in(options.header);
  if (!in)
    throw runtime_error("Cannot open " + options.header.string());
  Header header;
  std::string label1, label2;
  std::size_t words{}, count{};
  if (!(in >> label1 >> words >> label2 >> count) || label1 != "KSIZE=" || label2 != "NCOEFF=" ||
      count < 357 || count > 5000 || words != 2 * count)
    throw runtime_error("Invalid KSIZE or NCOEFF.");
  header.bytes.resize(count * sizeof(double));
  header.values.resize(count);
  group(in, 1010);
  for (std::size_t i = 0; i < 3; ++i) {
    auto title = next_line(in);
    title.resize(84, ' ');
    std::memcpy(header.bytes.data() + 84 * i, title.data(), 84);
  }
  group(in, 1030);
  header.start = read_number(in);
  header.end = read_number(in);
  header.step = read_number(in);
  if (options.release == "403")
    header.start = 2305424.5;
  if (header.end <= header.start || header.step <= 0)
    throw runtime_error("Invalid GROUP 1030 date range.");
  header.put(2668, header.step);

  group(in, 1040);
  std::uint32_t n{};
  if (!(in >> n) || n == 0 || n > count)
    throw runtime_error("Invalid constant count.");
  header.put(2676, n);
  const auto extra = n > 400 ? 6u * (n - 400) : 0u;
  const auto extended = 2856u + extra;
  if (extended > header.bytes.size())
    throw runtime_error("Too many constant names.");
  std::vector<std::string> names(n);
  for (std::size_t i = 0; i < n; ++i) {
    if (!(in >> names[i]) || names[i].size() > 6)
      throw runtime_error("Invalid constant name.");
    auto name = names[i];
    name.resize(6, ' ');
    const auto offset = i < 400 ? 252 + 6 * i : 2856 + 6 * (i - 400);
    std::memcpy(header.bytes.data() + offset, name.data(), 6);
  }
  group(in, 1041);
  std::size_t size{};
  if (!(in >> size) || size != n)
    throw runtime_error("Constant count mismatch.");
  double au{}, emrat{};
  for (std::size_t i = 0; i < n; ++i) {
    const double value = read_number(in);
    header.values[i] = value;
    if (names[i] == "AU")
      au = value;
    if (names[i] == "EMRAT")
      emrat = value;
    if (names[i] == "DENUM") {
      if (value < 0 || value > std::numeric_limits<std::uint32_t>::max())
        throw runtime_error("Invalid DENUM.");
      header.put(2840, static_cast<std::uint32_t>(std::round(value)));
    }
    if (options.verbose > 1)
      std::cout << names[i] << " " << value << '\n';
  }
  if (au <= 0 || emrat <= 0)
    throw runtime_error("Missing AU or EMRAT.");
  header.put(2680, au);
  header.put(2688, emrat);
  // The last row of values may include padding.
  in.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
  group(in, 1050);
  for (std::size_t row = 0; row < 3; ++row) {
    std::istringstream line(next_line(in));
    std::size_t column = 0;
    for (std::uint32_t value{}; line >> value; ++column) {
      if (column >= 15)
        throw runtime_error("Too many pointer columns.");
      const auto base = column < 12    ? 2696 + 12 * column
                        : column == 12 ? 2844
                                       : extended + 12 * (column - 13);
      header.put(base + row * 4, value);
    }
    if (column < 12 || !line.eof())
      throw runtime_error("Invalid GROUP 1050 pointer table.");
  }
  group(in, 1070);
  return header;
}

/// Identify both four- and five-digit years, including years before zero.
std::map<int, fs::path> sources(const Options &options) {
  std::map<int, fs::path> files;
  const bool existing = fs::exists(options.output);
  if (existing && fs::equivalent(options.output, options.header))
    throw runtime_error("Output is the input header.");
  for (const auto &entry : fs::directory_iterator(options.directory)) {
    const auto &path = entry.path();
    if (path.extension() != "." + options.release)
      continue;
    const auto stem = path.stem().string();
    if ((stem.size() != 8 && stem.size() != 9) ||
        !(stem.starts_with("ascp") || stem.starts_with("ascm")))
      continue;
    int year{};
    if (!integer(std::string_view(stem).substr(4), year))
      continue;
    if (existing && fs::equivalent(options.output, path))
      throw runtime_error("Output is an input file.");
    if (stem[3] == 'm')
      year = -year;
    if (!files.contains(year) || stem.size() == 8)
      files[year] = path;
  }
  if (files.empty())
    throw runtime_error("No ASCII records found for DE" + options.release);
  return files;
}

/// Convert complete intersecting records and verify that adjacent spans agree.
void convert(const Options &options, Header &header) {
  const auto files = sources(options);
  const double first = std::max(header.start, options.start);
  const double last = std::min(header.end, options.end);
  if (last <= first)
    throw runtime_error("No overlap with kernel coverage.");
  const auto count = header.values.size();
  const auto size = static_cast<std::streamsize>(header.bytes.size());
  std::vector<double> record(count);
  jpl::eph::internal::KernelOutput output(options.output);
  auto &out = output.stream();
  std::size_t written = 0;
  double end{};
  for (const auto &[year, path] : files) {
    if (year_to_jd(year - 3) > last || (written && end >= last))
      break;
    auto next = files.upper_bound(year);
    if (next != files.end() && year_to_jd(next->first + 3) < first)
      continue;
    if (options.verbose)
      std::cout << "Reading " << path << '\n';
    std::ifstream in(path);
    if (!in)
      throw runtime_error("Cannot open " + path.string());
    while (in >> std::ws && in.peek() != std::char_traits<char>::eof()) {
      std::size_t index{}, length{};
      if (!(in >> index >> length) || length != count)
        throw runtime_error("Bad record header in " + path.string());
      for (auto &value : record)
        value = read_number(in);
      in.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
      // Early DE431 files contain rounding noise around half-integral dates.
      if (options.release == "431") {
        record[0] = std::floor(record[0]) + 0.5;
        record[1] = std::floor(record[1]) + 0.5;
      }
      if (record[1] - record[0] != header.step)
        throw runtime_error("Incorrect record span in " + path.string());
      if (record[0] >= last)
        break;
      if (record[1] <= first || (written && record[1] == end))
        continue;
      if (written && record[0] != end)
        throw runtime_error("Nonconsecutive record in " + path.string());
      if (!written) {
        header.put(2652, record[0]);
        out.write(header.bytes.data(), size);
        out.write(reinterpret_cast<const char *>(header.values.data()), size);
      }
      out.write(reinterpret_cast<const char *>(record.data()), size);
      ++written;
      end = record[1];
      if (end >= last)
        break;
    }
    if (in.bad())
      throw runtime_error("Failed reading " + path.string());
  }
  if (!written)
    throw runtime_error("No records in the requested interval.");
  header.put(2660, end);
  out.seekp(0);
  out.write(header.bytes.data(), size);
  output.finish();
  if (options.verbose)
    std::cout << written << " records written to " << options.output << '\n';
}

} // namespace

/// Return 2 for invalid arguments and 1 for input or output errors.
int main(int argc, char **argv) try {
  const auto options = arguments(argc, argv);
  auto header = read_header(options);
  convert(options, header);
  return 0;
} catch (const std::invalid_argument &error) {
  std::cerr << error.what()
            << "\nusage: asc2eph [directory] [-dDE] [-hheader] [-ooutput] "
               "[-rstart,end] [-v|-v2]\n";
  return 2;
} catch (const std::exception &error) {
  std::cerr << "asc2eph: " << error.what() << '\n';
  return 1;
}
