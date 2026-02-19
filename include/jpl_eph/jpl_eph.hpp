// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Modern C++20 API declarations.

#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>

namespace jpl::eph {

enum class ErrorCode {
  kOk = 0,
  kInvalidArgument,
  kIo,
  kCorruptFile,
  kOutOfRange,
  kUnsupported
};

struct Status {
  ErrorCode code{ErrorCode::kOk};
  std::string message{};
};

template <typename T>
using Result = std::expected<T, Status>;

enum class Body : int {
  Mercury = 1,
  Venus = 2,
  Earth = 3,
  Mars = 4,
  Jupiter = 5,
  Saturn = 6,
  Uranus = 7,
  Neptune = 8,
  Pluto = 9,
  Moon = 10,
  Sun = 11,
  SolarSystemBarycenter = 12,
  EarthMoonBarycenter = 13,
  Nutations = 14,
  Librations = 15,
  TtMinusTdb = 17
};

struct State6 {
  std::array<double, 6> pv{};
};

class Workspace;

class Ephemeris {
 public:
  static Result<std::shared_ptr<Ephemeris>> Open(const std::string& path);

  Result<State6> Pleph(double jed_tdb, Body target, Body center,
                       bool want_velocity, Workspace& workspace) const;

  [[nodiscard]] const std::string& Path() const noexcept { return path_; }

 private:
  explicit Ephemeris(std::string path);

  std::string path_;
};

class Workspace {
 public:
  Workspace() = default;
};

}  // namespace jpl::eph
