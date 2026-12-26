/**
 * @file file_format.hpp
 * @brief Decode binary DE headers and validate coefficient records on demand.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "jpl_eph/jpl_eph.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace jpl::eph::internal {

class BinaryReader;

/// @brief Header, constant names and values loaded once per ephemeris.
struct ParsedFile {
  Metadata metadata;
  std::vector<std::array<char, 6>> names;
  std::vector<double> values;
};

/// @brief Parse the two header records and determine the byte order and data layout.
[[nodiscard]] Result<ParsedFile> parse_ephemeris_file(const std::filesystem::path &path);

/**
 * @brief Load and validate one coefficient record.
 * @param reader Reader for the kernel that supplied the metadata.
 * @param metadata Validated kernel metadata.
 * @param record_index Zero-based data record number, excluding both header records.
 * @param[out] destination Storage for exactly one record. Discard its contents on failure.
 * @return Success only if dates and coefficients are valid for this interval.
 */
[[nodiscard]] Result<void> read_record(BinaryReader &reader, const Metadata &metadata,
                                       std::uint32_t record_index, std::span<double> destination);

} // namespace jpl::eph::internal
