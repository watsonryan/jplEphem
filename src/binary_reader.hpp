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

class BinaryReader {
 public:
  explicit BinaryReader(const std::string& path);

  [[nodiscard]] bool IsOpen() const { return file_.is_open(); }
  [[nodiscard]] std::uint64_t Size() const { return size_; }

  [[nodiscard]] bool ReadExact(std::uint64_t offset, std::byte* dst, std::size_t nbytes);
  [[nodiscard]] bool ReadBlock(std::uint64_t offset, std::vector<std::byte>& dst);

  [[nodiscard]] static std::uint32_t ReadU32(const std::byte* p, bool swap);
  [[nodiscard]] static double ReadF64(const std::byte* p, bool swap);
  static void Swap64(double* values, std::size_t count);

 private:
  std::ifstream file_;
  std::uint64_t size_{0};
};

}  // namespace jpl::eph::internal
