/**
 * @file binary_reader.hpp
 * @brief Random access to binary ephemerides in either byte order.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>

namespace jpl::eph::internal {

/// @brief A seekable binary input stream with a fixed length.
class BinaryReader {
public:
  /// @brief Open an existing binary file and record its size.
  explicit BinaryReader(const std::filesystem::path &path);

  /// @brief Return whether the file opened successfully.
  [[nodiscard]] bool is_open() const { return file_.is_open(); }
  /// @brief Return the file length in bytes at open time.
  [[nodiscard]] std::uint64_t size() const noexcept { return size_; }

  /// @brief Read a complete byte range, clearing any earlier stream failure before seeking.
  [[nodiscard]] bool read_exact(std::uint64_t offset, std::span<std::byte> dst);
  /// @brief Read consecutive binary64 values, swapping bytes when required.
  [[nodiscard]] bool read_doubles(std::uint64_t offset, std::span<double> dst, bool swap);

  /// @brief Decode an unaligned unsigned 32-bit field.
  [[nodiscard]] static std::uint32_t read_u32(const std::byte *p, bool swap);
  /// @brief Decode an unaligned binary64 field.
  [[nodiscard]] static double read_f64(const std::byte *p, bool swap);

private:
  std::ifstream file_;
  std::uint64_t size_{0};
};

} // namespace jpl::eph::internal
