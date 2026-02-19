// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// C API wrappers.

#include "jpl_eph/jpl_eph.hpp"
#include "jpl_eph/jpl_eph_c.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <fstream>
#include <new>
#include <vector>

namespace {

int g_init_error_code = JPL_INIT_NOT_CALLED;

struct LegacyHandle {
  std::shared_ptr<jpl::eph::Ephemeris> ephemeris;
  jpl::eph::Workspace workspace;
  std::array<double, 9> pvsun{};
  std::array<std::array<double, 6>, 13> last_pv{};
  std::array<double, 4> last_nut{};
};

int MapStatusCode(const jpl::eph::Status& status) {
  switch (status.code) {
    case jpl::eph::ErrorCode::kOutOfRange:
      return JPL_EPH_OUTSIDE_RANGE;
    case jpl::eph::ErrorCode::kInvalidArgument:
      return JPL_EPH_INVALID_INDEX;
    case jpl::eph::ErrorCode::kUnsupported:
      return JPL_EPH_QUANTITY_NOT_IN_EPHEMERIS;
    case jpl::eph::ErrorCode::kIo:
    case jpl::eph::ErrorCode::kCorruptFile:
    default:
      return JPL_EPH_READ_ERROR;
  }
}

}  // namespace

void* DLL_FUNC jpl_init_ephemeris(const char* ephemeris_filename,
                                  char nam[][6], double* val) {
  g_init_error_code = JPL_INIT_NO_ERROR;
  if (ephemeris_filename == nullptr) {
    g_init_error_code = JPL_INIT_FILE_NOT_FOUND;
    return nullptr;
  }

  auto ephemeris = jpl::eph::Ephemeris::Open(ephemeris_filename);
  if (!ephemeris.has_value()) {
    g_init_error_code = JPL_INIT_FILE_CORRUPT;
    return nullptr;
  }

  if (nam != nullptr) {
    const auto& names = ephemeris.value()->ConstantNames();
    for (std::size_t i = 0; i < names.size(); ++i) {
      std::memcpy(nam[i], names[i].data(), 6);
    }
  }
  if (val != nullptr) {
    const auto& values = ephemeris.value()->ConstantValues();
    std::memcpy(val, values.data(), values.size() * sizeof(double));
  }

  auto* handle = new (std::nothrow) LegacyHandle{.ephemeris = ephemeris.value()};
  if (handle == nullptr) {
    g_init_error_code = JPL_INIT_MEMORY_FAILURE;
    return nullptr;
  }
  return handle;
}

void DLL_FUNC jpl_close_ephemeris(void* ephem) {
  delete static_cast<LegacyHandle*>(ephem);
}

int DLL_FUNC jpl_state(void* ephem, const double et, const int list[14],
                       double pv[][6], double nut[4], const int bary) {
  if (ephem == nullptr || list == nullptr || pv == nullptr || nut == nullptr) {
    return JPL_EPH_INVALID_INDEX;
  }
  auto* handle = static_cast<LegacyHandle*>(ephem);

  std::array<int, 14> req_list{};
  for (std::size_t i = 0; i < req_list.size(); ++i) {
    req_list[i] = list[i];
  }

  auto state = handle->ephemeris->State(et, req_list, handle->last_pv, handle->last_nut,
                                        bary != 0, handle->workspace);
  handle->pvsun = handle->workspace.PvSun();
  if (!state.has_value()) {
    return MapStatusCode(state.error());
  }

  for (std::size_t i = 0; i < handle->last_pv.size(); ++i) {
    std::memcpy(pv[i], handle->last_pv[i].data(), sizeof(double) * 6);
  }
  std::memcpy(nut, handle->last_nut.data(), sizeof(double) * 4);
  return 0;
}

int DLL_FUNC jpl_pleph(void* ephem, const double et, const int ntarg,
                       const int ncent, double rrd[6], const int calc_velocity) {
  if (ephem == nullptr || rrd == nullptr) {
    return JPL_EPH_INVALID_INDEX;
  }
  auto* handle = static_cast<LegacyHandle*>(ephem);
  const auto result = handle->ephemeris->Pleph(et,
                                               static_cast<jpl::eph::Body>(ntarg),
                                               static_cast<jpl::eph::Body>(ncent),
                                               calc_velocity != 0,
                                               handle->workspace);
  handle->pvsun = handle->workspace.PvSun();
  if (!result.has_value()) {
    std::memset(rrd, 0, sizeof(double) * 6);
    return MapStatusCode(result.error());
  }
  std::memcpy(rrd, result.value().pv.data(), sizeof(double) * 6);
  return 0;
}

int DLL_FUNC jpl_pleph_si(void* ephem, const double et, const int ntarg,
                          const int ncent, double rrd_si[6], const int calc_velocity) {
  if (ephem == nullptr || rrd_si == nullptr) {
    return JPL_EPH_INVALID_INDEX;
  }
  auto* handle = static_cast<LegacyHandle*>(ephem);
  const auto result = handle->ephemeris->PlephSi(et,
                                                 static_cast<jpl::eph::Body>(ntarg),
                                                 static_cast<jpl::eph::Body>(ncent),
                                                 calc_velocity != 0,
                                                 handle->workspace);
  handle->pvsun = handle->workspace.PvSun();
  if (!result.has_value()) {
    std::memset(rrd_si, 0, sizeof(double) * 6);
    return MapStatusCode(result.error());
  }
  std::memcpy(rrd_si, result.value().pv.data(), sizeof(double) * 6);
  return 0;
}

double DLL_FUNC jpl_get_double(const void* ephem, const int value) {
  if (ephem == nullptr) {
    return -1.0;
  }
  const auto* handle = static_cast<const LegacyHandle*>(ephem);
  const auto& m = handle->ephemeris->GetMetadata();

  switch (value) {
    case JPL_EPHEM_START_JD:
      return m.ephem_start;
    case JPL_EPHEM_END_JD:
      return m.ephem_end;
    case JPL_EPHEM_STEP:
      return m.ephem_step;
    case JPL_EPHEM_AU_IN_KM:
      return m.au_km;
    case JPL_EPHEM_EARTH_MOON_RATIO:
      return m.emrat;
    default:
      return -1.0;
  }
}

long DLL_FUNC jpl_get_long(const void* ephem, const int value) {
  if (ephem == nullptr) {
    return -1;
  }
  const auto* handle = static_cast<const LegacyHandle*>(ephem);
  const auto& m = handle->ephemeris->GetMetadata();

  switch (value) {
    case JPL_EPHEM_N_CONSTANTS:
      return static_cast<long>(m.ncon);
    case JPL_EPHEM_EPHEMERIS_VERSION:
      return static_cast<long>(m.ephemeris_version);
    case JPL_EPHEM_KERNEL_SIZE:
      return static_cast<long>(m.kernel_size);
    case JPL_EPHEM_KERNEL_RECORD_SIZE:
      return static_cast<long>(m.recsize);
    case JPL_EPHEM_KERNEL_NCOEFF:
      return static_cast<long>(m.ncoeff);
    case JPL_EPHEM_KERNEL_SWAP_BYTES:
      return m.swap_bytes ? 1L : 0L;
    default: {
      const int tval = value - JPL_EPHEM_IPT_ARRAY;
      if (tval >= 0 && tval < 45) {
        return static_cast<long>(m.ipt[tval / 3][tval % 3]);
      }
      return -1;
    }
  }
}

double DLL_FUNC jpl_get_constant(const int idx, void* ephem, char* constant_name) {
  if (ephem == nullptr || constant_name == nullptr) {
    return 0.0;
  }
  auto* handle = static_cast<LegacyHandle*>(ephem);
  const auto& names = handle->ephemeris->ConstantNames();
  const auto& values = handle->ephemeris->ConstantValues();

  constant_name[0] = '\0';
  if (idx < 0 || static_cast<std::size_t>(idx) >= values.size()) {
    return 0.0;
  }

  std::memcpy(constant_name, names[static_cast<std::size_t>(idx)].data(), 6);
  constant_name[6] = '\0';
  return values[static_cast<std::size_t>(idx)];
}

const char* DLL_FUNC jpl_get_ephem_name(const void* ephem) {
  if (ephem == nullptr) {
    return "";
  }
  const auto* handle = static_cast<const LegacyHandle*>(ephem);
  return handle->ephemeris->GetMetadata().name.c_str();
}

int DLL_FUNC make_sub_ephem(void* ephem, const char* sub_filename,
                           double start_jd, double end_jd) {
  if (ephem == nullptr || sub_filename == nullptr) {
    return JPL_EPH_INVALID_INDEX;
  }
  auto* handle = static_cast<LegacyHandle*>(ephem);
  const auto& meta = handle->ephemeris->GetMetadata();

  if (start_jd < meta.ephem_start) {
    start_jd = meta.ephem_start;
  }
  if (end_jd > meta.ephem_end) {
    end_jd = meta.ephem_end;
  }
  if (start_jd >= end_jd) {
    return JPL_EPH_INVALID_INDEX;
  }

  const auto start_block = static_cast<long>(std::floor((start_jd - meta.ephem_start) / meta.ephem_step));
  const auto end_block = static_cast<long>(std::ceil((end_jd - meta.ephem_start) / meta.ephem_step));

  const double snapped_start = meta.ephem_start + static_cast<double>(start_block) * meta.ephem_step;
  const double snapped_end = meta.ephem_start + static_cast<double>(end_block) * meta.ephem_step;

  std::ifstream input(handle->ephemeris->Path(), std::ios::binary);
  std::ofstream output(sub_filename, std::ios::binary | std::ios::trunc);
  if (!input.is_open() || !output.is_open()) {
    return JPL_EPH_READ_ERROR;
  }

  std::vector<char> record(meta.recsize);

  auto write_f64 = [](char* dst, const double val, const bool swap) {
    auto raw = std::bit_cast<std::uint64_t>(val);
    if (swap) {
      raw = ((raw & 0x00000000000000FFull) << 56u) |
            ((raw & 0x000000000000FF00ull) << 40u) |
            ((raw & 0x0000000000FF0000ull) << 24u) |
            ((raw & 0x00000000FF000000ull) << 8u) |
            ((raw & 0x000000FF00000000ull) >> 8u) |
            ((raw & 0x0000FF0000000000ull) >> 24u) |
            ((raw & 0x00FF000000000000ull) >> 40u) |
            ((raw & 0xFF00000000000000ull) >> 56u);
    }
    std::memcpy(dst, &raw, sizeof(raw));
  };

  input.seekg(0, std::ios::beg);
  input.read(record.data(), static_cast<std::streamsize>(record.size()));
  if (!input) {
    return JPL_EPH_READ_ERROR;
  }

  write_f64(record.data() + 2652, snapped_start, meta.swap_bytes);
  write_f64(record.data() + 2660, snapped_end, meta.swap_bytes);
  output.write(record.data(), static_cast<std::streamsize>(record.size()));
  if (!output) {
    return JPL_EPH_READ_ERROR;
  }

  input.read(record.data(), static_cast<std::streamsize>(record.size()));
  if (!input) {
    return JPL_EPH_READ_ERROR;
  }
  output.write(record.data(), static_cast<std::streamsize>(record.size()));
  if (!output) {
    return JPL_EPH_READ_ERROR;
  }

  input.seekg(static_cast<std::streamoff>((start_block + 2L) * static_cast<long>(meta.recsize)), std::ios::beg);
  if (!input) {
    return JPL_EPH_FSEEK_ERROR;
  }

  for (long block = start_block; block < end_block; ++block) {
    input.read(record.data(), static_cast<std::streamsize>(record.size()));
    if (!input) {
      return JPL_EPH_READ_ERROR;
    }
    output.write(record.data(), static_cast<std::streamsize>(record.size()));
    if (!output) {
      return JPL_EPH_READ_ERROR;
    }
  }

  return 0;
}

int DLL_FUNC jpl_init_error_code(void) {
  return g_init_error_code;
}

double* DLL_FUNC jpl_get_pvsun_ptr(void* ephem) {
  if (ephem == nullptr) {
    return nullptr;
  }
  auto* handle = static_cast<LegacyHandle*>(ephem);
  return handle->pvsun.data();
}

const double* DLL_FUNC jpl_get_cache_ptr(void* ephem) {
  if (ephem == nullptr) {
    return nullptr;
  }
  auto* handle = static_cast<LegacyHandle*>(ephem);
  const auto& cache = handle->workspace.Cache();
  return cache.empty() ? nullptr : cache.data();
}
