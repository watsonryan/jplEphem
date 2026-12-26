/**
 * @file file_format.cpp
 * @brief Decode fixed and extended DE fields before computing the record stride.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#include "file_format.hpp"

#include "binary_reader.hpp"
#include "chebyshev.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <expected>
#include <limits>
#include <string_view>

namespace jpl::eph::internal {
namespace {

constexpr std::size_t kTitleSize = 84;
constexpr std::size_t kNamesOffset = 3 * kTitleSize;
constexpr std::size_t kNameSize = 6;
constexpr std::uint32_t kFixedNames = 400;
constexpr std::size_t kHeaderOffset = kNamesOffset + kFixedNames * kNameSize;
constexpr std::size_t kExtraNamesOffset =
    kHeaderOffset + 5 * sizeof(double) + 41 * sizeof(std::uint32_t);
constexpr std::uint32_t kMaxWords = 5000;
using Prefix = std::array<std::byte, kExtraNamesOffset>;

/// @brief Decode the title token, retaining support for INPOP and kernels without NUMDE.
void ReadTitle(const Prefix &prefix, Metadata &m) {
  std::string_view title(reinterpret_cast<const char *>(prefix.data()), kTitleSize);
  title = title.substr(0, title.find('\0'));
  const bool inpop = title.starts_with("INPOP");
  if (!inpop && title.size() > 24) {
    title.remove_prefix(24);
  }
  const auto begin = title.find_first_not_of(" \t");
  if (begin == std::string_view::npos) {
    return;
  }
  title.remove_prefix(begin);
  m.name = title.substr(0, title.find_first_of(" \t"));
  if (inpop || m.ephemeris_version == 0) {
    const auto pos = m.name.find_first_of("0123456789");
    if (pos != std::string::npos) {
      std::from_chars(m.name.data() + pos, m.name.data() + m.name.size(), m.ephemeris_version);
    }
  }
}

/// @brief Decode the original 12 series, NUMDE version and lunar libration pointers.
Metadata Decode(const Prefix &prefix, bool swap) {
  const auto *header = prefix.data() + kHeaderOffset;
  Metadata m{};
  m.swap_bytes = swap;
  m.ephem_start = BinaryReader::ReadF64(header, swap);
  m.ephem_end = BinaryReader::ReadF64(header + 8, swap);
  m.ephem_step = BinaryReader::ReadF64(header + 16, swap);
  m.ncon = BinaryReader::ReadU32(header + 24, swap);
  m.au_km = BinaryReader::ReadF64(header + 28, swap);
  m.emrat = BinaryReader::ReadF64(header + 36, swap);
  const auto *ipt = header + 44;
  for (std::size_t i = 0; i < 36; ++i) {
    m.ipt[i / 3][i % 3] = BinaryReader::ReadU32(ipt + 4 * i, swap);
  }
  m.ephemeris_version = BinaryReader::ReadU32(ipt + 144, swap);
  for (std::size_t i = 0; i < 3; ++i) {
    m.ipt[12][i] = BinaryReader::ReadU32(ipt + 148 + 4 * i, swap);
  }
  ReadTitle(prefix, m);
  return m;
}

bool ValidHeader(const Metadata &m) {
  if (!std::isfinite(m.ephem_start) || !std::isfinite(m.ephem_end) ||
      !(m.ephem_step > 0 && m.ephem_step <= 128) ||
      !(m.au_km > 0 && std::isfinite(m.au_km * 1000) && std::isfinite(1. / m.au_km)) ||
      !(m.emrat >= 81 && m.emrat <= 82) || m.ncon == 0 || m.ncon > kMaxWords) {
    return false;
  }
  const double records = (m.ephem_end - m.ephem_start) / m.ephem_step;
  return records >= 1 && records <= std::numeric_limits<std::uint32_t>::max() - 2 &&
         std::trunc(records) == records;
}

/// @brief Older converters clamp NCON to 400 and store additional names in the padding.
bool IsExtraName(const std::array<std::byte, kNameSize> &raw) {
  const std::string_view text(reinterpret_cast<const char *>(raw.data()), raw.size());
  return text.find_first_not_of(' ') != std::string_view::npos &&
         std::ranges::all_of(text, [](char c) { return c >= ' ' && c <= '~'; });
}

/// @brief Resolve the variable-length header and validate all series before sizing records.
Result<void> ReadLayout(BinaryReader &reader, Metadata &m) {
  std::size_t offset = kExtraNamesOffset;
  if (m.ncon == kFixedNames) {
    std::array<std::byte, kNameSize> raw{};
    while (m.ncon < kMaxWords && reader.ReadExact(offset, raw) && IsExtraName(raw)) {
      ++m.ncon;
      offset += kNameSize;
    }
  } else if (m.ncon > kFixedNames) {
    offset += (m.ncon - kFixedNames) * kNameSize;
  }

  if (m.ephemeris_version >= 430) {
    std::array<std::byte, 24> extra{};
    if (!reader.ReadExact(offset, extra)) {
      return std::unexpected(Status{ErrorCode::kIo, "Incomplete extended pointer table"});
    }
    for (std::size_t i = 0; i < 6; ++i) {
      m.ipt[13 + i / 3][i % 3] = BinaryReader::ReadU32(extra.data() + 4 * i, m.swap_bytes);
    }
    offset += extra.size();
  }

  // Offsets are one-based. Each record begins with two Julian dates, then packed series.
  std::uint32_t words = 2;
  for (int i = 0; i < 15; ++i) {
    const auto [first, terms, intervals] = m.ipt[i];
    if (terms == 0 && intervals == 0) {
      continue;
    }
    if (first != words + 1 || terms == 0 || intervals == 0) {
      return std::unexpected(Status{ErrorCode::kCorruptFile, "Inconsistent series pointer"});
    }
    if (terms > kMaxCheby) {
      return std::unexpected(Status{ErrorCode::kUnsupported, "Too many Chebyshev coefficients"});
    }
    const auto width = static_cast<std::uint32_t>(Dimension(i)) * terms;
    if (intervals > (kMaxWords - words) / width) {
      return std::unexpected(
          Status{ErrorCode::kCorruptFile, "Coefficient record exceeds supported size"});
    }
    words += width * intervals;
  }
  m.ncoeff = words;
  m.kernel_size = 2 * words;
  m.recsize = words * sizeof(double);
  if (offset > m.recsize || m.ncon > words) {
    return std::unexpected(
        Status{ErrorCode::kCorruptFile, "Header or constants exceed record size"});
  }
  // Allow files with partial data coverage. Validate each data record only when queried.
  if (reader.Size() < 2 * m.recsize) {
    return std::unexpected(Status{ErrorCode::kIo, "Incomplete header or constant record"});
  }
  return {};
}

bool Finite(std::span<const double> values) {
  // Scan the full record so a vectorized reduction can reject NaNs and both infinities.
  unsigned invalid = 0;
  for (const double value : values)
    invalid |= static_cast<unsigned>(!std::isfinite(value));
  return invalid == 0;
}

} // namespace

Result<ParsedFile> ParseEphemerisFile(const std::string &path) {
  BinaryReader reader(path);
  if (!reader.IsOpen()) {
    return std::unexpected(Status{ErrorCode::kIo, "Unable to open file: " + path});
  }
  Prefix prefix{};
  if (!reader.ReadExact(0, prefix)) {
    return std::unexpected(Status{ErrorCode::kIo, "Incomplete DE header"});
  }

  ParsedFile parsed;
  auto &m = parsed.metadata;
  m = Decode(prefix, false);
  if (!ValidHeader(m)) {
    m = Decode(prefix, true);
    if (!ValidHeader(m)) {
      return std::unexpected(Status{ErrorCode::kCorruptFile, "Invalid DE header fields"});
    }
  }
  if (auto layout = ReadLayout(reader, m); !layout) {
    return std::unexpected(layout.error());
  }
  parsed.names.resize(m.ncon);
  const std::size_t fixed = std::min(m.ncon, kFixedNames);
  static_assert(sizeof(parsed.names.front()) == kNameSize);
  std::memcpy(parsed.names.data(), prefix.data() + kNamesOffset, fixed * kNameSize);
  if (m.ncon > fixed &&
      !reader.ReadExact(kExtraNamesOffset,
                        std::as_writable_bytes(std::span(parsed.names).subspan(fixed)))) {
    return std::unexpected(Status{ErrorCode::kIo, "Unable to read extended constant names"});
  }
  parsed.values.resize(m.ncon);
  if (!reader.ReadDoubles(m.recsize, parsed.values, m.swap_bytes)) {
    return std::unexpected(Status{ErrorCode::kIo, "Unable to read constant values"});
  }
  if (!Finite(parsed.values)) {
    return std::unexpected(Status{ErrorCode::kCorruptFile, "Nonfinite ephemeris constant"});
  }
  return parsed;
}

Result<void> ReadRecord(BinaryReader &reader, const Metadata &m, std::uint32_t record_index,
                        std::span<double> destination) {
  if (destination.size() != m.ncoeff) {
    return std::unexpected(Status{ErrorCode::kInvalidArgument, "Incorrect record buffer length"});
  }
  if (record_index >= (m.ephem_end - m.ephem_start) / m.ephem_step) {
    return std::unexpected(Status{ErrorCode::kOutOfRange, "Record outside ephemeris range"});
  }
  const auto offset = (static_cast<std::uint64_t>(record_index) + 2) * m.recsize;
  if (!reader.ReadDoubles(offset, destination, m.swap_bytes)) {
    return std::unexpected(Status{ErrorCode::kIo, "Unable to read ephemeris record"});
  }
  const double start = m.ephem_start + record_index * m.ephem_step;
  if (destination[0] != start || destination[1] != start + m.ephem_step || !Finite(destination)) {
    return std::unexpected(Status{ErrorCode::kCorruptFile, "Invalid record dates or coefficients"});
  }
  return {};
}

} // namespace jpl::eph::internal
