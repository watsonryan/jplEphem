/**
 * @file binary_reader.cpp
 * @brief Read complete records and convert binary values to native byte order.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#include "binary_reader.hpp"

#include <bit>
#include <cstring>
#include <limits>
#include <utility>

namespace jpl::eph::internal {

static_assert(sizeof(double) == 8 && std::numeric_limits<double>::is_iec559);

BinaryReader::BinaryReader(const std::filesystem::path &path)
    : file_(path, std::ios::binary | std::ios::ate) {
  if (!file_.is_open()) {
    return;
  }
  const std::streamoff end = file_.tellg();
  if (end < 0) {
    file_.close();
    return;
  }
  size_ = static_cast<std::uint64_t>(end);
}

bool BinaryReader::read_exact(std::uint64_t offset, std::span<std::byte> dst) {
  const auto nbytes = dst.size();
  if (!is_open() || offset > size_ || nbytes > size_ - offset ||
      !std::in_range<std::streamsize>(nbytes)) {
    return false;
  }
  if (nbytes == 0) {
    return true;
  }
  file_.clear();
  file_.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
  file_.read(reinterpret_cast<char *>(dst.data()), static_cast<std::streamsize>(nbytes));
  return file_.good();
}

bool BinaryReader::read_doubles(std::uint64_t offset, std::span<double> dst, bool swap) {
  if (!read_exact(offset, std::as_writable_bytes(dst))) {
    return false;
  }
  if (swap) {
    for (double &v : dst) {
      v = std::bit_cast<double>(std::byteswap(std::bit_cast<std::uint64_t>(v)));
    }
  }
  return true;
}

std::uint32_t BinaryReader::read_u32(const std::byte *p, bool swap) {
  std::uint32_t value{};
  std::memcpy(&value, p, sizeof(value));
  return swap ? std::byteswap(value) : value;
}

double BinaryReader::read_f64(const std::byte *p, bool swap) {
  std::uint64_t raw{};
  std::memcpy(&raw, p, sizeof(raw));
  return std::bit_cast<double>(swap ? std::byteswap(raw) : raw);
}

} // namespace jpl::eph::internal
