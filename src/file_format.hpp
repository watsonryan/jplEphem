// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Ephemeris file parsing helpers.

#pragma once

#include "jpl_eph/jpl_eph.hpp"

namespace jpl::eph::internal {

/** Fully parsed binary ephemeris payload used to build Ephemeris object. */
struct ParsedFile {
  Metadata metadata;
  std::vector<std::array<char, 6>> names;
  std::vector<double> values;
};

/** Parses binary file metadata, constant names, and constant values. */
Result<ParsedFile> ParseEphemerisFile(const std::string& path);

}  // namespace jpl::eph::internal
