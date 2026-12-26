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
void read_title(const Prefix &prefix, Metadata &m) {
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

/// @brief Decode each little- or big-endian field without relying on C++ struct padding.
SeriesDescriptor decode_series(const std::byte *bytes, bool swap) {
  return {BinaryReader::read_u32(bytes, swap), BinaryReader::read_u32(bytes + 4, swap),
          BinaryReader::read_u32(bytes + 8, swap)};
}

/// @brief Decode the original 12 series, NUMDE version and lunar libration pointers.
Metadata decode_header(const Prefix &prefix, bool swap) {
  const auto *header = prefix.data() + kHeaderOffset;
  Metadata m{};
  m.swap_bytes = swap;
  m.ephem_start = BinaryReader::read_f64(header, swap);
  m.ephem_end = BinaryReader::read_f64(header + 8, swap);
  m.ephem_step = BinaryReader::read_f64(header + 16, swap);
  m.ncon = BinaryReader::read_u32(header + 24, swap);
  m.au_km = BinaryReader::read_f64(header + 28, swap);
  m.emrat = BinaryReader::read_f64(header + 36, swap);
  const auto *table = header + 44;
  for (std::size_t i = 0; i < 12; ++i)
    m.series[i] = decode_series(table + 12 * i, swap);
  m.ephemeris_version = BinaryReader::read_u32(table + 144, swap);
  m.series[12] = decode_series(table + 148, swap);
  read_title(prefix, m);
  return m;
}

bool valid_header(const Metadata &m) {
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
bool is_extra_name(const std::array<std::byte, kNameSize> &raw) {
  const std::string_view text(reinterpret_cast<const char *>(raw.data()), raw.size());
  return text.find_first_not_of(' ') != std::string_view::npos &&
         std::ranges::all_of(text, [](char c) { return c >= ' ' && c <= '~'; });
}

/// @brief Resolve the variable-length header and validate all series before sizing records.
Result<void> read_layout(BinaryReader &reader, Metadata &m) {
  std::size_t offset = kExtraNamesOffset;
  if (m.ncon == kFixedNames) {
    std::array<std::byte, kNameSize> raw{};
    while (m.ncon < kMaxWords && reader.read_exact(offset, raw) && is_extra_name(raw)) {
      ++m.ncon;
      offset += kNameSize;
    }
  } else if (m.ncon > kFixedNames) {
    offset += (m.ncon - kFixedNames) * kNameSize;
  }

  if (m.ephemeris_version >= 430) {
    std::array<std::byte, 24> extra{};
    if (!reader.read_exact(offset, extra)) {
      return std::unexpected(Status{ErrorCode::kIo, "Incomplete extended pointer table"});
    }
    m.series[13] = decode_series(extra.data(), m.swap_bytes);
    m.series[14] = decode_series(extra.data() + 12, m.swap_bytes);
    offset += extra.size();
  }

  // Offsets are one-based. Each record begins with two Julian dates, then packed series.
  std::uint32_t words = 2;
  for (std::size_t i = 0; i < m.series.size(); ++i) {
    const auto [first, terms, intervals] = m.series[i];
    if (terms == 0 && intervals == 0) {
      continue;
    }
    if (first != words + 1 || terms == 0 || intervals == 0) {
      return std::unexpected(Status{ErrorCode::kCorruptFile, "Inconsistent series pointer"});
    }
    if (terms > kMaxCheby) {
      return std::unexpected(Status{ErrorCode::kUnsupported, "Too many Chebyshev coefficients"});
    }
    const auto width = static_cast<std::uint32_t>(dimension(i)) * terms;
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
  if (reader.size() < 2 * m.recsize) {
    return std::unexpected(Status{ErrorCode::kIo, "Incomplete header or constant record"});
  }
  return {};
}

bool all_finite(std::span<const double> values) {
  // Scan the full record so a vectorized reduction can reject NaNs and both infinities.
  unsigned invalid = 0;
  for (const double value : values)
    invalid |= static_cast<unsigned>(!std::isfinite(value));
  return invalid == 0;
}

} // namespace

Result<ParsedFile> parse_ephemeris_file(const std::filesystem::path &path) {
  BinaryReader reader(path);
  if (!reader.is_open()) {
    return std::unexpected(Status{ErrorCode::kIo, "Unable to open ephemeris file"});
  }
  Prefix prefix{};
  if (!reader.read_exact(0, prefix)) {
    return std::unexpected(Status{ErrorCode::kIo, "Incomplete DE header"});
  }

  ParsedFile parsed;
  auto &m = parsed.metadata;
  m = decode_header(prefix, false);
  if (!valid_header(m)) {
    m = decode_header(prefix, true);
    if (!valid_header(m)) {
      return std::unexpected(Status{ErrorCode::kCorruptFile, "Invalid DE header fields"});
    }
  }
  if (auto layout = read_layout(reader, m); !layout) {
    return std::unexpected(layout.error());
  }
  parsed.names.resize(m.ncon);
  const std::size_t fixed = std::min(m.ncon, kFixedNames);
  static_assert(sizeof(parsed.names.front()) == kNameSize);
  std::memcpy(parsed.names.data(), prefix.data() + kNamesOffset, fixed * kNameSize);
  if (m.ncon > fixed &&
      !reader.read_exact(kExtraNamesOffset,
                         std::as_writable_bytes(std::span(parsed.names).subspan(fixed)))) {
    return std::unexpected(Status{ErrorCode::kIo, "Unable to read extended constant names"});
  }
  parsed.values.resize(m.ncon);
  if (!reader.read_doubles(m.recsize, parsed.values, m.swap_bytes)) {
    return std::unexpected(Status{ErrorCode::kIo, "Unable to read constant values"});
  }
  if (!all_finite(parsed.values)) {
    return std::unexpected(Status{ErrorCode::kCorruptFile, "Nonfinite ephemeris constant"});
  }
  return parsed;
}

Result<void> read_record(BinaryReader &reader, const Metadata &m, std::uint32_t record_index,
                         std::span<double> destination) {
  if (destination.size() != m.ncoeff) {
    return std::unexpected(Status{ErrorCode::kInvalidArgument, "Incorrect record buffer length"});
  }
  if (record_index >= (m.ephem_end - m.ephem_start) / m.ephem_step) {
    return std::unexpected(Status{ErrorCode::kOutOfRange, "Record outside ephemeris range"});
  }
  const auto offset = (static_cast<std::uint64_t>(record_index) + 2) * m.recsize;
  if (!reader.read_doubles(offset, destination, m.swap_bytes)) {
    return std::unexpected(Status{ErrorCode::kIo, "Unable to read ephemeris record"});
  }
  const double start = m.ephem_start + record_index * m.ephem_step;
  if (destination[0] != start || destination[1] != start + m.ephem_step ||
      !all_finite(destination)) {
    return std::unexpected(Status{ErrorCode::kCorruptFile, "Invalid record dates or coefficients"});
  }
  return {};
}

} // namespace jpl::eph::internal
