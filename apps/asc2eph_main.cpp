// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Rebuilds a binary ephemeris from `eph2asc` textual coefficient stream.

#include "jpl_eph/jpl_eph_c.h"

#include <bit>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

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

/** Writes double to raw bytes with optional swapping. */
void WriteDouble(char* p, double v, bool swap) {
  std::uint64_t raw = std::bit_cast<std::uint64_t>(v);
  if (swap) {
    raw = Swap64(raw);
  }
  std::memcpy(p, &raw, sizeof(raw));
}

/** Prints usage text. */
void PrintUsage() {
  std::cerr << "usage: asc2eph <template-eph> <ascii-file> <output-eph>\n";
}

}  // namespace

/** Entry point for `asc2eph` utility. */
int main(int argc, char** argv) {
  if (argc != 4) {
    PrintUsage();
    return 2;
  }

  void* eph = jpl_init_ephemeris(argv[1], nullptr, nullptr);
  if (eph == nullptr) {
    std::cerr << "failed to open template ephemeris: error " << jpl_init_error_code() << "\n";
    return 1;
  }

  const int ncoeff = static_cast<int>(jpl_get_long(eph, JPL_EPHEM_KERNEL_NCOEFF));
  const std::uint32_t recsize = static_cast<std::uint32_t>(jpl_get_long(eph, JPL_EPHEM_KERNEL_RECORD_SIZE));
  const bool swap = (jpl_get_long(eph, JPL_EPHEM_KERNEL_SWAP_BYTES) != 0);
  jpl_close_ephemeris(eph);

  std::ifstream template_in(argv[1], std::ios::binary);
  std::ifstream ascii_in(argv[2]);
  std::ofstream out(argv[3], std::ios::binary | std::ios::trunc);
  if (!template_in.is_open() || !ascii_in.is_open() || !out.is_open()) {
    return 1;
  }

  std::vector<char> header(recsize * 2u);
  template_in.read(header.data(), static_cast<std::streamsize>(header.size()));
  if (!template_in) {
    return 1;
  }
  out.write(header.data(), static_cast<std::streamsize>(header.size()));

  std::string line;
  while (std::getline(ascii_in, line)) {
    if (line.rfind("REC ", 0) != 0) {
      continue;
    }

    std::istringstream rec_info(line);
    std::string rec_tag;
    int rec_no = 0;
    int coeff_count = 0;
    rec_info >> rec_tag >> rec_no >> coeff_count;
    if (coeff_count != ncoeff) {
      return 1;
    }

    std::vector<double> coeffs;
    coeffs.reserve(static_cast<std::size_t>(ncoeff));
    while (static_cast<int>(coeffs.size()) < ncoeff && std::getline(ascii_in, line)) {
      if (line.rfind("REC ", 0) == 0) {
        return 1;
      }
      std::istringstream vals(line);
      double v = 0.0;
      while (vals >> v) {
        coeffs.push_back(v);
        if (static_cast<int>(coeffs.size()) == ncoeff) {
          break;
        }
      }
    }

    if (static_cast<int>(coeffs.size()) != ncoeff) {
      return 1;
    }

    std::vector<char> rec(recsize, 0);
    for (int i = 0; i < ncoeff; ++i) {
      WriteDouble(rec.data() + static_cast<std::size_t>(i) * sizeof(double), coeffs[static_cast<std::size_t>(i)], swap);
    }
    out.write(rec.data(), static_cast<std::streamsize>(rec.size()));
  }

  return 0;
}
