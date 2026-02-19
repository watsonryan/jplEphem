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
class Result {
 public:
  Result(const T& value) : storage_(value) {}
  Result(T&& value) : storage_(std::move(value)) {}
  Result(const Status& error) : storage_(error) {}
  Result(Status&& error) : storage_(std::move(error)) {}

  [[nodiscard]] bool has_value() const { return std::holds_alternative<T>(storage_); }
  [[nodiscard]] explicit operator bool() const { return has_value(); }
  [[nodiscard]] const T& value() const { return std::get<T>(storage_); }
  [[nodiscard]] T& value() { return std::get<T>(storage_); }
  [[nodiscard]] const Status& error() const { return std::get<Status>(storage_); }

 private:
  std::variant<T, Status> storage_;
};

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

struct State6 {
  std::array<double, 6> pv{};
};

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

class Ephemeris {
 public:
  static Result<std::shared_ptr<Ephemeris>> Open(const std::string& path);

  Result<State6> Pleph(double jed_tdb, Body target, Body center,
                       bool want_velocity, Workspace& workspace) const;

  Result<int> State(double jed_tdb, const std::array<int, 14>& list,
                    std::array<std::array<double, 6>, 13>& pv,
                    std::array<double, 4>& nut, bool barycentric,
                    Workspace& workspace) const;

  [[nodiscard]] const std::string& Path() const noexcept { return path_; }
  [[nodiscard]] const Metadata& GetMetadata() const noexcept { return metadata_; }
  [[nodiscard]] const std::vector<double>& ConstantValues() const noexcept { return constant_values_; }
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

class Workspace {
 public:
  Workspace();
  ~Workspace();
  [[nodiscard]] const std::array<double, 9>& PvSun() const noexcept { return pvsun; }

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
