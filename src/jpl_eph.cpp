// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Core C++ API stubs.

#include "jpl_eph/jpl_eph.hpp"

namespace jpl::eph {

Result<std::shared_ptr<Ephemeris>> Ephemeris::Open(const std::string& path) {
  return std::shared_ptr<Ephemeris>(new Ephemeris(path));
}

Result<State6> Ephemeris::Pleph(double, Body, Body, bool, Workspace&) const {
  return std::unexpected(Status{ErrorCode::kUnsupported, "Pleph is not implemented yet"});
}

Ephemeris::Ephemeris(std::string path) : path_(std::move(path)) {}

}  // namespace jpl::eph
