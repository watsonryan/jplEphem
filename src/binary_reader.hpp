// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Endian-safe random-access binary reader.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

namespace jpl::eph::internal {

/** Random-access binary reader with endian conversion helpers. */
class BinaryReader {
 public:
  /** Opens binary file and caches file size. */
  explicit BinaryReader(const std::string& path);

  /** Returns true when underlying file stream is open. */
  [[nodiscard]] bool IsOpen() const { return file_.is_open(); }
  /** Returns file size in bytes. */
  [[nodiscard]] std::uint64_t Size() const { return size_; }

  /** Reads exact byte range from file into caller buffer. */
  [[nodiscard]] bool ReadExact(std::uint64_t offset, std::byte* dst, std::size_t nbytes);
  /** Reads exact byte range from file into dynamic byte vector. */
  [[nodiscard]] bool ReadBlock(std::uint64_t offset, std::vector<std::byte>& dst);
  [[nodiscard]] bool ReadDoubles(std::uint64_t offset, double* dst, std::size_t count, bool swap);

  /** Decodes 32-bit unsigned integer from raw bytes with optional swap. */
  [[nodiscard]] static std::uint32_t ReadU32(const std::byte* p, bool swap);
  /** Decodes 64-bit floating-point value from raw bytes with optional swap. */
  [[nodiscard]] static double ReadF64(const std::byte* p, bool swap);
  /** Byte-swaps an array of double values in place. */
  static void Swap64(double* values, std::size_t count);

 private:
  std::ifstream file_;
  std::uint64_t size_{0};
};

}  // namespace jpl::eph::internal
