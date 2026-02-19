// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Ephemeris file parsing helpers.

#include "file_format.hpp"

#include "binary_reader.hpp"
#include "chebyshev.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <sstream>

namespace jpl::eph::internal {

namespace {

constexpr std::uint64_t kHeaderOffset = 2652;
constexpr std::size_t kHeaderSize = 5 * sizeof(double) + 41 * sizeof(std::int32_t);
constexpr std::uint64_t kConstantNamesOffset = 84u * 3u;
constexpr std::uint64_t kStart400thConstantName =
    84u * 3u + 400u * 6u + 5u * sizeof(double) + 41u * sizeof(std::int32_t);

bool LooksReasonable(const Metadata& m) {
  if (!(m.ephem_start < m.ephem_end)) {
    return false;
  }
  if (m.ephem_step <= 0.0 || m.ephem_step > 128.0) {
    return false;
  }
  if (m.ncon == 0 || m.ncon > 100000u) {
    return false;
  }
  if (m.emrat < 81.0 || m.emrat > 82.0) {
    return false;
  }
  return true;
}

std::string ReadKernelName(const std::array<std::byte, 84>& title1) {
  std::array<char, 85> line{};
  for (std::size_t i = 0; i < 84; ++i) {
    line[i] = static_cast<char>(title1[i]);
  }
  line[84] = '\0';

  std::string s(line.data());
  if (s.rfind("INPOP", 0) == 0) {
    std::istringstream iss(s);
    std::string token;
    iss >> token;
    return token;
  }

  if (s.size() > 24) {
    s = s.substr(24);
  }
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front())) != 0) {
    s.erase(s.begin());
  }
  std::istringstream iss(s);
  std::string token;
  iss >> token;
  return token;
}

std::uint32_t ReadVersion(const std::array<std::byte, 84>& title1) {
  std::array<char, 85> line{};
  for (std::size_t i = 0; i < 84; ++i) {
    line[i] = static_cast<char>(title1[i]);
  }
  line[84] = '\0';
  std::string s(line.data());

  if (s.rfind("INPOP", 0) == 0) {
    const std::string digits = s.substr(5);
    return static_cast<std::uint32_t>(std::strtoul(digits.c_str(), nullptr, 10));
  }

  if (s.size() >= 29) {
    const std::string digits = s.substr(26, 3);
    return static_cast<std::uint32_t>(std::strtoul(digits.c_str(), nullptr, 10));
  }
  return 0;
}

Metadata ParseHeader(const std::array<std::byte, 84>& title1,
                     const std::array<std::byte, kHeaderSize>& header,
                     const bool swap) {
  Metadata m{};
  m.ephem_start = BinaryReader::ReadF64(header.data() + 0, swap);
  m.ephem_end = BinaryReader::ReadF64(header.data() + 8, swap);
  m.ephem_step = BinaryReader::ReadF64(header.data() + 16, swap);
  m.ncon = BinaryReader::ReadU32(header.data() + 24, swap);
  m.au_km = BinaryReader::ReadF64(header.data() + 28, swap);
  m.emrat = BinaryReader::ReadF64(header.data() + 36, swap);
  for (std::size_t i = 0; i < 40; ++i) {
    m.ipt[i / 3][i % 3] = BinaryReader::ReadU32(header.data() + 44 + i * 4, swap);
  }

  m.ipt[12][0] = m.ipt[12][1];
  m.ipt[12][1] = m.ipt[12][2];
  m.ipt[12][2] = m.ipt[13][0];
  m.ephemeris_version = ReadVersion(title1);
  m.name = ReadKernelName(title1);
  m.swap_bytes = swap;

  m.kernel_size = 4;
  for (int i = 0; i < 15; ++i) {
    m.kernel_size += 2u * m.ipt[i][1] * m.ipt[i][2] * static_cast<std::uint32_t>(Dimension(i));
  }
  m.recsize = m.kernel_size * 4u;
  m.ncoeff = m.kernel_size / 2u;

  return m;
}

bool ValidExtraName(const std::array<char, 6>& name) {
  for (char c : name) {
    if (c == '\0') {
      return false;
    }
  }
  return true;
}

Result<Metadata> LoadMetadata(BinaryReader& reader,
                              std::array<std::byte, 84>& title1,
                              std::array<std::byte, kHeaderSize>& header) {
  if (!reader.ReadExact(0, title1.data(), title1.size())) {
    return Status{ErrorCode::kIo, "Failed to read title"};
  }
  if (!reader.ReadExact(kHeaderOffset, header.data(), header.size())) {
    return Status{ErrorCode::kIo, "Failed to read binary header"};
  }

  Metadata native = ParseHeader(title1, header, false);
  if (LooksReasonable(native)) {
    return native;
  }

  Metadata swapped = ParseHeader(title1, header, true);
  if (LooksReasonable(swapped)) {
    return swapped;
  }

  return Status{ErrorCode::kCorruptFile, "Header sanity checks failed"};
}

void TryLoadExtendedIpt(BinaryReader& reader, Metadata& metadata) {
  if (metadata.ephemeris_version < 430u || metadata.ncon == 400u) {
    return;
  }
  std::uint64_t off = kStart400thConstantName;
  if (metadata.ncon > 400u) {
    off += static_cast<std::uint64_t>(metadata.ncon - 400u) * 6u;
  }

  std::array<std::byte, 24> extra{};
  if (!reader.ReadExact(off, extra.data(), extra.size())) {
    return;
  }

  for (int i = 0; i < 3; ++i) {
    metadata.ipt[13][i] = BinaryReader::ReadU32(extra.data() + static_cast<std::size_t>(i) * 4u,
                                                metadata.swap_bytes);
    metadata.ipt[14][i] = BinaryReader::ReadU32(extra.data() + 12u + static_cast<std::size_t>(i) * 4u,
                                                metadata.swap_bytes);
  }

  const std::uint32_t expected13 = metadata.ipt[12][0] + metadata.ipt[12][1] * metadata.ipt[12][2] * 3u;
  const std::uint32_t expected14 = metadata.ipt[13][0] + metadata.ipt[13][1] * metadata.ipt[13][2] * 3u;
  if (metadata.ipt[13][0] != expected13 || metadata.ipt[14][0] != expected14) {
    for (int i = 13; i < 15; ++i) {
      for (int j = 0; j < 3; ++j) {
        metadata.ipt[i][j] = 0u;
      }
    }
  }
}

}  // namespace

Result<ParsedFile> ParseEphemerisFile(const std::string& path) {
  BinaryReader reader(path);
  if (!reader.IsOpen()) {
    return Status{ErrorCode::kIo, "Unable to open file: " + path};
  }

  std::array<std::byte, 84> title1{};
  std::array<std::byte, kHeaderSize> header{};
  auto metadata_res = LoadMetadata(reader, title1, header);
  if (!metadata_res.has_value()) {
    return metadata_res.error();
  }

  ParsedFile parsed{};
  parsed.metadata = metadata_res.value();
  if (parsed.metadata.recsize == 0 || parsed.metadata.ncoeff == 0 ||
      (parsed.metadata.recsize % 8) != 0 || parsed.metadata.ncoeff > 5000) {
    return Status{ErrorCode::kCorruptFile, "Computed kernel sizing is invalid"};
  }

  std::uint32_t ncon = parsed.metadata.ncon;
  if (ncon == 400u) {
    std::uint64_t off = kStart400thConstantName;
    std::array<std::byte, 6> name_buf{};
    while (reader.ReadExact(off, name_buf.data(), name_buf.size())) {
      std::array<char, 6> name{};
      for (std::size_t i = 0; i < 6; ++i) {
        name[i] = static_cast<char>(name_buf[i]);
      }
      if (!ValidExtraName(name)) {
        break;
      }
      ++ncon;
      off += 6;
    }
    parsed.metadata.ncon = ncon;
  }

  TryLoadExtendedIpt(reader, parsed.metadata);

  parsed.names.resize(parsed.metadata.ncon);
  for (std::uint32_t i = 0; i < parsed.metadata.ncon; ++i) {
    const std::uint64_t off = (i < 400u)
                                  ? (kConstantNamesOffset + static_cast<std::uint64_t>(i) * 6u)
                                  : (kStart400thConstantName + static_cast<std::uint64_t>(i - 400u) * 6u);
    std::array<std::byte, 6> name_bytes{};
    if (!reader.ReadExact(off, name_bytes.data(), name_bytes.size())) {
      return Status{ErrorCode::kIo, "Failed to read constant names"};
    }
    for (std::size_t j = 0; j < 6; ++j) {
      parsed.names[i][j] = static_cast<char>(name_bytes[j]);
    }
  }

  parsed.values.resize(parsed.metadata.ncon);
  std::vector<std::byte> raw_values(parsed.values.size() * sizeof(double));
  if (!reader.ReadBlock(parsed.metadata.recsize, raw_values)) {
    return Status{ErrorCode::kIo, "Failed to read constant values"};
  }
  for (std::size_t i = 0; i < parsed.values.size(); ++i) {
    parsed.values[i] = BinaryReader::ReadF64(raw_values.data() + i * sizeof(double),
                                             parsed.metadata.swap_bytes);
  }

  return parsed;
}

}  // namespace jpl::eph::internal
