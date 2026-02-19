// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Core C++ API implementation.

#include "jpl_eph/jpl_eph.hpp"

#include "binary_reader.hpp"
#include "chebyshev.hpp"
#include "file_format.hpp"

#include <array>
#include <cmath>
#include <cstring>
#include <utility>

namespace jpl::eph {

namespace {

using internal::BinaryReader;
using internal::InterpolationInfo;

}  // namespace

Workspace::Workspace() = default;
Workspace::~Workspace() = default;

struct Workspace::InterpCache {
  explicit InterpCache(const std::string& path) : reader(path) {}

  BinaryReader reader;
  InterpolationInfo interp{};
};

Ephemeris::Ephemeris(std::string path, Metadata metadata,
                     std::vector<std::array<char, 6>> names,
                     std::vector<double> values)
    : path_(std::move(path)),
      metadata_(std::move(metadata)),
      constant_names_(std::move(names)),
      constant_values_(std::move(values)) {}

Result<std::shared_ptr<Ephemeris>> Ephemeris::Open(const std::string& path) {
  auto parsed = internal::ParseEphemerisFile(path);
  if (!parsed.has_value()) {
    return parsed.error();
  }
  return std::shared_ptr<Ephemeris>(new Ephemeris(path,
                                                  parsed.value().metadata,
                                                  std::move(parsed.value().names),
                                                  std::move(parsed.value().values)));
}

Result<int> Ephemeris::State(double jed_tdb, const std::array<int, 14>& list,
                             std::array<std::array<double, 6>, 13>& pv,
                             std::array<double, 4>& nut, const bool barycentric,
                             Workspace& workspace) const {
  if (jed_tdb < metadata_.ephem_start || jed_tdb > metadata_.ephem_end) {
    return Status{ErrorCode::kOutOfRange, "Epoch outside ephemeris range"};
  }

  if (!workspace.interp_cache) {
    workspace.interp_cache = std::make_unique<Workspace::InterpCache>(path_);
  }
  if (!workspace.interp_cache->reader.IsOpen()) {
    return Status{ErrorCode::kIo, "Unable to open ephemeris file for workspace"};
  }

  if (!workspace.initialized) {
    workspace.cache.assign(metadata_.ncoeff, 0.0);
    workspace.curr_cache_loc = 0xFFFFFFFFu;
    workspace.pvsun.fill(0.0);
    workspace.pvsun_t = -1e80;
    workspace.initialized = true;
  }

  const double block_loc = (jed_tdb - metadata_.ephem_start) / metadata_.ephem_step;
  std::uint32_t nr = static_cast<std::uint32_t>(block_loc);
  std::array<double, 2> t{};
  t[0] = block_loc - static_cast<double>(nr);
  if (t[0] == 0.0 && nr > 0) {
    t[0] = 1.0;
    --nr;
  }
  t[1] = metadata_.ephem_step;

  if (nr != workspace.curr_cache_loc) {
    workspace.curr_cache_loc = nr;
    const std::uint64_t read_off = static_cast<std::uint64_t>(nr + 2u) * metadata_.recsize;
    if (!workspace.interp_cache->reader.ReadDoubles(read_off, workspace.cache.data(), workspace.cache.size(),
                                                    metadata_.swap_bytes)) {
      return Status{ErrorCode::kIo, "Failed to read ephemeris record"};
    }
  }

  const bool recompute_pvsun = (workspace.pvsun_t != jed_tdb);
  workspace.pvsun_t = jed_tdb;

  const double aufac = 1.0 / metadata_.au_km;

  for (unsigned n_intervals = 1; n_intervals <= 8; n_intervals *= 2) {
    for (int i = 0; i < 15; ++i) {
      unsigned quantities = 0;
      const std::uint32_t* iptr = nullptr;

      if (i == 14) {
        quantities = recompute_pvsun ? 3u : 0u;
        iptr = &metadata_.ipt[10][0];
      } else {
        quantities = static_cast<unsigned>(list[static_cast<std::size_t>(i)]);
        iptr = &metadata_.ipt[(i < 10) ? i : i + 1][0];
      }

      if (quantities == 0 || iptr[2] != n_intervals) {
        continue;
      }
      if (iptr[0] == 0 || iptr[1] == 0) {
        continue;
      }
      const std::size_t coeff_off = static_cast<std::size_t>(iptr[0] - 1u);
      if (coeff_off >= workspace.cache.size()) {
        return Status{ErrorCode::kCorruptFile, "Coefficient offset out of range"};
      }

      double* dest = nullptr;
      if (i < 10) {
        dest = pv[static_cast<std::size_t>(i)].data();
      } else if (i == 14) {
        dest = workspace.pvsun.data();
      } else {
        dest = nut.data();
      }

      internal::Interp(workspace.interp_cache->interp,
                       workspace.cache.data() + coeff_off,
                       t,
                       iptr[1],
                       static_cast<std::size_t>(internal::Dimension(i + 1)),
                       n_intervals,
                       static_cast<int>(quantities),
                       dest);

      if (i < 10 || i == 14) {
        for (unsigned j = 0; j < quantities * 3u; ++j) {
          dest[j] *= aufac;
        }
      }
    }
  }

  if (!barycentric) {
    for (int i = 0; i < 9; ++i) {
      for (int j = 0; j < list[static_cast<std::size_t>(i)] * 3; ++j) {
        pv[static_cast<std::size_t>(i)][static_cast<std::size_t>(j)] -=
            workspace.pvsun[static_cast<std::size_t>(j)];
      }
    }
  }

  return 0;
}

Result<State6> Ephemeris::Pleph(const double jed_tdb, const Body target, const Body center,
                                const bool want_velocity, Workspace& workspace) const {
  State6 out{};
  if (target == center) {
    return out;
  }

  const int ntarg = static_cast<int>(target);
  const int ncent = static_cast<int>(center);
  const int list_val = want_velocity ? 2 : 1;

  if ((ntarg > 13 || ntarg < 1) && (ntarg < 14 || ntarg > 17)) {
    return Status{ErrorCode::kInvalidArgument, "Invalid target index"};
  }
  if (ncent > 13 || ncent < 0) {
    return Status{ErrorCode::kInvalidArgument, "Invalid center index"};
  }

  std::array<int, 14> list{};
  std::array<std::array<double, 6>, 13> pv{};
  std::array<double, 4> nut{};

  for (int i = 0; i < 4; ++i) {
    if (ntarg == i + 14) {
      if (metadata_.ipt[i + 11][1] == 0) {
        return Status{ErrorCode::kUnsupported, "Requested quantity is not present"};
      }
      list[static_cast<std::size_t>(i + 10)] = list_val;
      auto state_result = State(jed_tdb, list, pv, nut, false, workspace);
      if (!state_result.has_value()) {
        return state_result.error();
      }
      if (ntarg == 14) {
        out.pv[0] = nut[0];
        out.pv[1] = nut[1];
        out.pv[2] = want_velocity ? nut[2] : 0.0;
        out.pv[3] = want_velocity ? nut[3] : 0.0;
      } else {
        for (int k = 0; k < (want_velocity ? 6 : 3); ++k) {
          out.pv[static_cast<std::size_t>(k)] = nut[static_cast<std::size_t>(k)];
        }
      }
      return out;
    }
  }

  if (ntarg > 13 || ncent > 13 || ntarg < 1 || ncent < 1) {
    return Status{ErrorCode::kInvalidArgument, "Invalid body index"};
  }

  for (int i = 0; i < 2; ++i) {
    const unsigned k = static_cast<unsigned>((i ? ncent : ntarg) - 1);
    if (k <= 9u) {
      list[k] = list_val;
    }
    if (k == 9u) {
      list[2] = list_val;
    }
    if (k == 2u) {
      list[9] = list_val;
    }
    if (k == 12u) {
      list[2] = list_val;
    }
  }

  auto state_result = State(jed_tdb, list, pv, nut, true, workspace);
  if (!state_result.has_value()) {
    return state_result.error();
  }

  if (ntarg == 11 || ncent == 11) {
    for (int i = 0; i < 6; ++i) {
      pv[10][static_cast<std::size_t>(i)] = workspace.pvsun[static_cast<std::size_t>(i)];
    }
  }

  if (ntarg == 12 || ncent == 12) {
    pv[11].fill(0.0);
  }

  if (ntarg == 13 || ncent == 13) {
    pv[12] = pv[2];
  }

  if ((ntarg * ncent) == 30 && (ntarg + ncent) == 13) {
    pv[2].fill(0.0);
  } else {
    if (list[2] != 0) {
      for (int i = 0; i < list[2] * 3; ++i) {
        pv[2][static_cast<std::size_t>(i)] -= pv[9][static_cast<std::size_t>(i)] / (1.0 + metadata_.emrat);
      }
    }
    if (list[9] != 0) {
      for (int i = 0; i < list[9] * 3; ++i) {
        pv[9][static_cast<std::size_t>(i)] += pv[2][static_cast<std::size_t>(i)];
      }
    }
  }

  for (int i = 0; i < list_val * 3; ++i) {
    out.pv[static_cast<std::size_t>(i)] =
        pv[static_cast<std::size_t>(ntarg - 1)][static_cast<std::size_t>(i)] -
        pv[static_cast<std::size_t>(ncent - 1)][static_cast<std::size_t>(i)];
  }

  return out;
}

Result<State6Si> Ephemeris::PlephSi(const double jed_tdb, const Body target, const Body center,
                                    const bool want_velocity, Workspace& workspace) const {
  const auto state_au = Pleph(jed_tdb, target, center, want_velocity, workspace);
  if (!state_au.has_value()) {
    return state_au.error();
  }

  constexpr double kSecondsPerDay = 86400.0;
  const double au_m = metadata_.au_km * 1000.0;
  const double au_per_day_to_m_per_s = au_m / kSecondsPerDay;

  State6Si out{};
  out.pv[0] = state_au.value().pv[0] * au_m;
  out.pv[1] = state_au.value().pv[1] * au_m;
  out.pv[2] = state_au.value().pv[2] * au_m;
  out.pv[3] = state_au.value().pv[3] * au_per_day_to_m_per_s;
  out.pv[4] = state_au.value().pv[4] * au_per_day_to_m_per_s;
  out.pv[5] = state_au.value().pv[5] * au_per_day_to_m_per_s;
  return out;
}

}  // namespace jpl::eph
