// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Merge multiple binary DE kernels into one continuous output.

#include "jpl_eph/jpl_eph_c.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

/** Holds metadata for one input kernel file. */
struct InputFile {
  std::string path;
  double start_jd{0.0};
  double end_jd{0.0};
  std::array<char, 84 * 3> header{};
};

/** Prints utility usage. */
void PrintUsage() {
  std::cerr << "usage: merge_de <output-eph> <input1> <input2> [inputN...]\n";
}

/** Byte-swaps 64-bit value. */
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

/** Writes double at fixed offset with optional byte swap. */
void WriteDoubleAt(std::vector<char>& block, std::size_t offset, double value, bool swap) {
  std::uint64_t raw = std::bit_cast<std::uint64_t>(value);
  if (swap) {
    raw = Swap64(raw);
  }
  std::memcpy(block.data() + offset, &raw, sizeof(raw));
}

}  // namespace

/** Entry point for `merge_de` utility. */
int main(int argc, char** argv) {
  if (argc < 4) {
    PrintUsage();
    return 2;
  }

  void* first = jpl_init_ephemeris(argv[2], nullptr, nullptr);
  if (first == nullptr) {
    std::cerr << "failed to open first input: error " << jpl_init_error_code() << "\n";
    return 1;
  }

  const int de_number = static_cast<int>(jpl_get_long(first, JPL_EPHEM_EPHEMERIS_VERSION));
  const int kernel_days = static_cast<int>(jpl_get_double(first, JPL_EPHEM_STEP) + 0.5);
  const std::uint32_t recsize = static_cast<std::uint32_t>(jpl_get_long(first, JPL_EPHEM_KERNEL_RECORD_SIZE));
  const bool swap_bytes = (jpl_get_long(first, JPL_EPHEM_KERNEL_SWAP_BYTES) != 0);
  jpl_close_ephemeris(first);

  std::vector<InputFile> files;
  files.reserve(static_cast<std::size_t>(argc - 2));
  for (int i = 2; i < argc; ++i) {
    void* eph = jpl_init_ephemeris(argv[i], nullptr, nullptr);
    if (eph == nullptr) {
      std::cerr << "failed to open input: " << argv[i] << "\n";
      return 1;
    }

    const int version = static_cast<int>(jpl_get_long(eph, JPL_EPHEM_EPHEMERIS_VERSION));
    if (version != de_number) {
      std::cerr << "ephemeris version mismatch: " << argv[i] << "\n";
      jpl_close_ephemeris(eph);
      return 1;
    }

    InputFile f{};
    f.path = argv[i];
    f.start_jd = jpl_get_double(eph, JPL_EPHEM_START_JD);
    f.end_jd = jpl_get_double(eph, JPL_EPHEM_END_JD);
    jpl_close_ephemeris(eph);

    std::ifstream header_in(f.path, std::ios::binary);
    if (!header_in.is_open()) {
      std::cerr << "failed to open input header: " << f.path << "\n";
      return 1;
    }
    header_in.read(f.header.data(), static_cast<std::streamsize>(f.header.size()));
    if (!header_in) {
      std::cerr << "failed to read header: " << f.path << "\n";
      return 1;
    }

    files.push_back(std::move(f));
  }

  std::sort(files.begin(), files.end(), [](const InputFile& a, const InputFile& b) {
    return a.start_jd < b.start_jd;
  });

  for (std::size_t i = 0; i + 1 < files.size(); ++i) {
    if (files[i + 1].start_jd > files[i].end_jd) {
      std::cerr << "gap detected between " << files[i].path << " and " << files[i + 1].path << "\n";
      return 1;
    }
  }

  std::ofstream out(argv[1], std::ios::binary | std::ios::trunc);
  if (!out.is_open()) {
    std::cerr << "failed to open output: " << argv[1] << "\n";
    return 1;
  }

  std::vector<char> block(recsize);
  for (std::size_t i = 0; i < files.size(); ++i) {
    std::ifstream in(files[i].path, std::ios::binary);
    if (!in.is_open()) {
      std::cerr << "failed to open input while merging: " << files[i].path << "\n";
      return 1;
    }

    if (i == 0) {
      for (int header_block = 0; header_block < 2; ++header_block) {
        in.read(block.data(), static_cast<std::streamsize>(block.size()));
        if (!in) {
          return 1;
        }
        if (header_block == 0) {
          WriteDoubleAt(block, 2652, files.front().start_jd, swap_bytes);
          WriteDoubleAt(block, 2660, files.back().end_jd, swap_bytes);
        }
        out.write(block.data(), static_cast<std::streamsize>(block.size()));
      }
    } else {
      in.seekg(static_cast<std::streamoff>(2ull * recsize), std::ios::beg);
    }

    int n_blocks = 0;
    if (i + 1 == files.size()) {
      n_blocks = static_cast<int>((files[i].end_jd - files[i].start_jd) / kernel_days);
    } else {
      n_blocks = static_cast<int>((files[i + 1].start_jd - files[i].start_jd) / kernel_days);
    }

    while (n_blocks-- > 0) {
      in.read(block.data(), static_cast<std::streamsize>(block.size()));
      if (!in) {
        return 1;
      }
      out.write(block.data(), static_cast<std::streamsize>(block.size()));
      if (!out) {
        return 1;
      }
    }
  }

  out.flush();
  out.close();

  // Match legacy merge_de behavior: patch line 3 of text header from last input header.
  std::fstream patch(argv[1], std::ios::in | std::ios::out | std::ios::binary);
  if (!patch.is_open()) {
    return 1;
  }
  patch.seekp(2L * 84L, std::ios::beg);
  patch.write(files.back().header.data() + 2 * 84, 84);

  return 0;
}
