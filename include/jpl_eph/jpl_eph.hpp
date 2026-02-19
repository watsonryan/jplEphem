// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Modern C++20 API declarations.

#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace jpl::eph {

/** Error category returned by library operations. */
enum class ErrorCode {
  kOk = 0,
  kInvalidArgument,
  kIo,
  kCorruptFile,
  kOutOfRange,
  kUnsupported
};

/** Structured status payload for failed operations. */
struct Status {
  ErrorCode code{ErrorCode::kOk};
  std::string message{};
};

/** Tagged result container for value-or-error outcomes. */
template <typename T>
class Result {
 public:
  /** Constructs a successful result from an lvalue. */
  Result(const T& value) : storage_(value) {}
  /** Constructs a successful result from an rvalue. */
  Result(T&& value) : storage_(std::move(value)) {}
  /** Constructs a failed result from an lvalue status. */
  Result(const Status& error) : storage_(error) {}
  /** Constructs a failed result from an rvalue status. */
  Result(Status&& error) : storage_(std::move(error)) {}

  /** Returns true when result contains a value. */
  [[nodiscard]] bool has_value() const { return std::holds_alternative<T>(storage_); }
  /** Boolean conversion helper for success checks. */
  [[nodiscard]] explicit operator bool() const { return has_value(); }
  /** Returns immutable successful value. */
  [[nodiscard]] const T& value() const { return std::get<T>(storage_); }
  /** Returns mutable successful value. */
  [[nodiscard]] T& value() { return std::get<T>(storage_); }
  /** Returns failure status. */
  [[nodiscard]] const Status& error() const { return std::get<Status>(storage_); }

 private:
  std::variant<T, Status> storage_;
};

/** Body identifiers matching legacy JPL numbering. */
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
  LunarMantleOmegas = 16,
  TtMinusTdb = 17
};

/** Position/velocity state vector in AU and AU/day. */
struct State6 {
  std::array<double, 6> pv{};
};

/** Position/velocity state vector in meters and meters per second. */
struct State6Si {
  std::array<double, 6> pv{};
};

/** Parsed ephemeris metadata from binary header and layout. */
struct Metadata {
  double ephem_start{0.0};
  double ephem_end{0.0};
  double ephem_step{0.0};
  std::uint32_t ncon{0};
  double au_km{0.0};
  double emrat{0.0};
  std::uint32_t ipt[15][3]{};
  std::uint32_t ephemeris_version{0};
  std::uint32_t kernel_size{0};
  std::uint32_t recsize{0};
  std::uint32_t ncoeff{0};
  bool swap_bytes{false};
  std::string name{};
};

class Workspace;

/** Immutable ephemeris model with thread-local evaluation via Workspace. */
class Ephemeris {
 public:
  /** Opens and parses a binary JPL/INPOP ephemeris file. */
  static Result<std::shared_ptr<Ephemeris>> Open(const std::string& path);

  /** Computes target-center state vector at epoch. */
  Result<State6> Pleph(double jed_tdb, Body target, Body center,
                       bool want_velocity, Workspace& workspace) const;
  /** Computes target-center state vector at epoch in SI units (m, m/s). */
  Result<State6Si> PlephSi(double jed_tdb, Body target, Body center,
                           bool want_velocity, Workspace& workspace) const;

  /** Computes list-based state quantities equivalent to legacy jpl_state. */
  Result<int> State(double jed_tdb, const std::array<int, 14>& list,
                    std::array<std::array<double, 6>, 13>& pv,
                    std::array<double, 4>& nut, bool barycentric,
                    Workspace& workspace) const;

  /** Returns source file path used to open this model. */
  [[nodiscard]] const std::string& Path() const noexcept { return path_; }
  /** Returns immutable metadata snapshot. */
  [[nodiscard]] const Metadata& GetMetadata() const noexcept { return metadata_; }
  /** Returns loaded constant values. */
  [[nodiscard]] const std::vector<double>& ConstantValues() const noexcept { return constant_values_; }
  /** Returns loaded constant names (6-char legacy tokens). */
  [[nodiscard]] const std::vector<std::array<char, 6>>& ConstantNames() const noexcept { return constant_names_; }

 private:
  Ephemeris(std::string path, Metadata metadata,
            std::vector<std::array<char, 6>> names,
            std::vector<double> values);

  std::string path_;
  Metadata metadata_;
  std::vector<std::array<char, 6>> constant_names_;
  std::vector<double> constant_values_;
};

/** Mutable per-caller workspace that caches records and interpolation state. */
class Workspace {
 public:
  /** Constructs an empty workspace. */
  Workspace();
  /** Destroys workspace and owned caches. */
  ~Workspace();
  /** Returns cached solar-system-barycentric sun state. */
  [[nodiscard]] const std::array<double, 9>& PvSun() const noexcept { return pvsun; }
  [[nodiscard]] const std::vector<double>& Cache() const noexcept { return cache; }

 private:
  friend class Ephemeris;
  std::vector<double> cache{};
  std::uint32_t curr_cache_loc{0xFFFFFFFFu};
  std::array<double, 9> pvsun{};
  double pvsun_t{-1e80};
  bool initialized{false};
  struct InterpCache;
  std::unique_ptr<InterpCache> interp_cache;
};

}  // namespace jpl::eph
