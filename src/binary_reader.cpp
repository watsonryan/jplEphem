// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Endian-safe random-access binary reader.

#include "binary_reader.hpp"

#include <bit>
#include <cstring>

namespace jpl::eph::internal {

namespace {

std::uint32_t ByteSwap32(const std::uint32_t x) {
  return ((x & 0x000000FFu) << 24u) |
         ((x & 0x0000FF00u) << 8u) |
         ((x & 0x00FF0000u) >> 8u) |
         ((x & 0xFF000000u) >> 24u);
}

std::uint64_t ByteSwap64(const std::uint64_t x) {
  return ((x & 0x00000000000000FFull) << 56u) |
         ((x & 0x000000000000FF00ull) << 40u) |
         ((x & 0x0000000000FF0000ull) << 24u) |
         ((x & 0x00000000FF000000ull) << 8u) |
         ((x & 0x000000FF00000000ull) >> 8u) |
         ((x & 0x0000FF0000000000ull) >> 24u) |
         ((x & 0x00FF000000000000ull) >> 40u) |
         ((x & 0xFF00000000000000ull) >> 56u);
}

}  // namespace

BinaryReader::BinaryReader(const std::string& path) : file_(path, std::ios::binary) {
  if (!file_.is_open()) {
    return;
  }
  file_.seekg(0, std::ios::end);
  size_ = static_cast<std::uint64_t>(file_.tellg());
  file_.seekg(0, std::ios::beg);
}

bool BinaryReader::ReadExact(const std::uint64_t offset, std::byte* dst, const std::size_t nbytes) {
  if (!file_.is_open() || offset + nbytes > size_) {
    return false;
  }
  file_.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
  if (!file_) {
    return false;
  }
  file_.read(reinterpret_cast<char*>(dst), static_cast<std::streamsize>(nbytes));
  return file_.good();
}

bool BinaryReader::ReadBlock(const std::uint64_t offset, std::vector<std::byte>& dst) {
  if (dst.empty()) {
    return true;
  }
  return ReadExact(offset, dst.data(), dst.size());
}

bool BinaryReader::ReadDoubles(const std::uint64_t offset, double* dst, const std::size_t count, const bool swap) {
  if (count == 0) {
    return true;
  }
  if (!ReadExact(offset, reinterpret_cast<std::byte*>(dst), count * sizeof(double))) {
    return false;
  }
  if (swap) {
    Swap64(dst, count);
  }
  return true;
}

std::uint32_t BinaryReader::ReadU32(const std::byte* p, const bool swap) {
  std::uint32_t value{};
  std::memcpy(&value, p, sizeof(value));
  return swap ? ByteSwap32(value) : value;
}

double BinaryReader::ReadF64(const std::byte* p, const bool swap) {
  std::uint64_t raw{};
  std::memcpy(&raw, p, sizeof(raw));
  if (swap) {
    raw = ByteSwap64(raw);
  }
  return std::bit_cast<double>(raw);
}

void BinaryReader::Swap64(double* values, const std::size_t count) {
  for (std::size_t i = 0; i < count; ++i) {
    auto raw = std::bit_cast<std::uint64_t>(values[i]);
    raw = ByteSwap64(raw);
    values[i] = std::bit_cast<double>(raw);
  }
}

}  // namespace jpl::eph::internal
