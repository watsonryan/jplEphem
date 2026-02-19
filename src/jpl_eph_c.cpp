// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// C API wrappers.

#include "jpl_eph/jpl_eph.hpp"
#include "jpl_eph/jpl_eph_c.h"

#include <array>
#include <cstring>
#include <new>

namespace {

struct LegacyHandle {
  std::shared_ptr<jpl::eph::Ephemeris> ephemeris;
  jpl::eph::Workspace workspace;
};

}  // namespace

void* jpl_init_ephemeris(const char* ephemeris_filename, char[6], double*) {
  if (ephemeris_filename == nullptr) {
    return nullptr;
  }
  auto ephemeris = jpl::eph::Ephemeris::Open(ephemeris_filename);
  if (!ephemeris.has_value()) {
    return nullptr;
  }
  auto* handle = new (std::nothrow) LegacyHandle{.ephemeris = ephemeris.value()};
  return handle;
}

void jpl_close_ephemeris(void* ephem) {
  delete static_cast<LegacyHandle*>(ephem);
}

int jpl_pleph(void* ephem, const double et[2], int ntarg, int ncent, double rrd[6], int calc_velocity) {
  if (ephem == nullptr || et == nullptr || rrd == nullptr) {
    return -1;
  }
  auto* handle = static_cast<LegacyHandle*>(ephem);
  const auto result = handle->ephemeris->Pleph(et[0] + et[1], static_cast<jpl::eph::Body>(ntarg),
                                               static_cast<jpl::eph::Body>(ncent), calc_velocity != 0,
                                               handle->workspace);
  if (!result.has_value()) {
    std::memset(rrd, 0, sizeof(double) * 6);
    return -2;
  }
  std::memcpy(rrd, result->pv.data(), sizeof(double) * 6);
  return 0;
}
