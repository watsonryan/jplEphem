// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Converts binary ephemeris records to a textual coefficient stream.

#include "jpl_eph/jpl_eph_c.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

namespace {

/** Converts decimal year to Julian date using J2000 convention. */
double YearToJd(double year) {
  return 2451545.0 + (year - 2000.0) * 365.25;
}

/** Swaps bytes in a 64-bit value. */
std::uint64_t Swap64(std::uint64_t x) {
  return ((x & 0x00000000000000FFull) << 56u) |
         ((x & 0x000000000000FF00ull) << 40u) |
         ((x & 0x0000000000FF0000ull) << 24u) |
         ((x & 0x00000000FF000000ull) << 8u) |
         ((x & 0x000000FF00000000ull) >> 8u) |
         ((x & 0x0000FF0000000000ull) >> 24u) |
         ((x & 0x00FF000000000000ull) >> 40u) |
         ((x & 0xFF00000000000000ull) >> 56u);
}

/** Reads a double from raw bytes with optional byte swapping. */
double ReadDouble(const char* p, bool swap) {
  std::uint64_t raw{};
  std::memcpy(&raw, p, sizeof(raw));
  if (swap) {
    raw = Swap64(raw);
  }
  return std::bit_cast<double>(raw);
}

/** Prints usage text. */
void PrintUsage() {
  std::cerr << "usage: eph2asc <ephemeris-file> <start-year> <end-year> [output-file]\n";
}

}  // namespace

/** Entry point for `eph2asc` utility. */
int main(int argc, char** argv) {
  if (argc < 4 || argc > 5) {
    PrintUsage();
    return 2;
  }

  void* eph = jpl_init_ephemeris(argv[1], nullptr, nullptr);
  if (eph == nullptr) {
    std::cerr << "failed to open ephemeris: error " << jpl_init_error_code() << "\n";
    return 1;
  }

  const double start_year = std::atof(argv[2]);
  const double end_year = std::atof(argv[3]);
  const double req_start = YearToJd(start_year);
  const double req_end = YearToJd(end_year);

  const double eph_start = jpl_get_double(eph, JPL_EPHEM_START_JD);
  const double eph_end = jpl_get_double(eph, JPL_EPHEM_END_JD);
  const double step = jpl_get_double(eph, JPL_EPHEM_STEP);
  const int ncoeff = static_cast<int>(jpl_get_long(eph, JPL_EPHEM_KERNEL_NCOEFF));
  const std::uint32_t recsize = static_cast<std::uint32_t>(jpl_get_long(eph, JPL_EPHEM_KERNEL_RECORD_SIZE));
  const bool swap = (jpl_get_long(eph, JPL_EPHEM_KERNEL_SWAP_BYTES) != 0);
  jpl_close_ephemeris(eph);

  const double clamped_start = std::max(req_start, eph_start);
  const double clamped_end = std::min(req_end, eph_end);
  if (clamped_start >= clamped_end) {
    std::cerr << "requested range outside ephemeris coverage\n";
    return 1;
  }

  const long start_block = static_cast<long>(std::floor((clamped_start - eph_start) / step));
  const long end_block = static_cast<long>(std::ceil((clamped_end - eph_start) / step));

  std::ifstream in(argv[1], std::ios::binary);
  if (!in.is_open()) {
    return 1;
  }

  std::ostream* out = &std::cout;
  std::ofstream file_out;
  if (argc == 5) {
    file_out.open(argv[4], std::ios::binary | std::ios::trunc);
    if (!file_out.is_open()) {
      return 1;
    }
    out = &file_out;
  }

  *out << "# JPL_EPH_ASCII_V1\n";
  *out << "# source " << argv[1] << "\n";
  *out << "META " << ncoeff << " " << step << " " << eph_start << " " << eph_end << "\n";

  std::vector<char> rec(recsize);
  in.seekg(static_cast<std::streamoff>((start_block + 2L) * static_cast<long>(recsize)), std::ios::beg);
  for (long b = start_block; b < end_block; ++b) {
    in.read(rec.data(), static_cast<std::streamsize>(rec.size()));
    if (!in) {
      return 1;
    }

    *out << "REC " << (b - start_block + 1) << " " << ncoeff << "\n";
    for (int i = 0; i < ncoeff; ++i) {
      const double v = ReadDouble(rec.data() + static_cast<std::size_t>(i) * sizeof(double), swap);
      out->setf(std::ios::scientific);
      *out << std::setprecision(17) << v;
      if (i % 3 == 2) {
        *out << "\n";
      } else {
        *out << " ";
      }
    }
    if (ncoeff % 3 != 0) {
      *out << "\n";
    }
  }

  return 0;
}
