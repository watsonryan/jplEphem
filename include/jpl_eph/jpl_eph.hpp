/**
 * @file jpl_eph.hpp
 * @brief Read JPL DE kernels and evaluate relative states at TDB epochs.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>

/// @brief Binary ephemeris readers and caller-owned interpolation workspaces.
namespace jpl::eph {

/// @brief Failure categories shared by the loader and state queries.
enum class ErrorCode {
  kInvalidArgument, ///< Invalid body, epoch or request.
  kIo,              ///< File open or read failed.
  kCorruptFile,     ///< Inconsistent metadata or record contents.
  kOutOfRange,      ///< Epoch outside the kernel.
  kUnsupported      ///< Requested series absent or unsupported.
};

/// @brief Diagnostic attached to a failed operation.
struct Status {
  ErrorCode code{ErrorCode::kInvalidArgument}; ///< Machine-readable failure.
  std::string message{};                       ///< Human-readable detail.
};

/// @brief A value on success or a diagnostic on failure.
template <typename T> using Result = std::expected<T, Status>;

/// @brief Failure of a batch query. Only the first completed outputs were written.
struct BatchError {
  std::size_t completed{}; ///< Number of valid results, or zero for a length mismatch.
  Status status;           ///< Cause of the failure, including the original query diagnostic.
};

/// @brief Success for all epochs or the length of the valid prefix and the first failure.
using BatchResult = std::expected<void, BatchError>;

/// @brief Cartesian bodies with their JPL numerical identifiers.
enum class Body : int {
  Mercury = 1,                ///< Mercury.
  Venus = 2,                  ///< Venus.
  Earth = 3,                  ///< Earth's center.
  Mars = 4,                   ///< Mars system.
  Jupiter = 5,                ///< Jupiter system.
  Saturn = 6,                 ///< Saturn system.
  Uranus = 7,                 ///< Uranus system.
  Neptune = 8,                ///< Neptune system.
  Pluto = 9,                  ///< Pluto system.
  Moon = 10,                  ///< Moon.
  Sun = 11,                   ///< Sun.
  SolarSystemBarycenter = 12, ///< Solar system barycenter.
  EarthMoonBarycenter = 13,   ///< Earth-Moon barycenter.
};

/// @brief Two-part TDB Julian date. Keep small time increments in offset_days.
struct TdbEpoch {
  double jd{};          ///< Reference Julian date, TDB.
  double offset_days{}; ///< Signed offset from jd in days.
};

/// @brief Highest requested time derivative. Unrequested fields are zero.
enum class DerivativeOrder {
  position,    ///< Position only.
  velocity,    ///< Include velocity.
  acceleration ///< Include velocity and acceleration.
};

/// @brief Three Cartesian components in the kernel axes.
using Vector3 = std::array<double, 3>;

/// @brief Target minus center in SI units.
struct CartesianState {
  Vector3 position_m{};        ///< Position in meters.
  Vector3 velocity_mps{};      ///< Velocity in meters per second.
  Vector3 acceleration_mps2{}; ///< Acceleration in meters per second squared.

  /// @brief Compare all nine components.
  /// @return True if every component compares equal.
  bool operator==(const CartesianState &) const = default;
};

/// @brief Target minus center in astronomical units and days.
struct AstronomicalState {
  Vector3 position_au{};              ///< Position in astronomical units.
  Vector3 velocity_au_per_day{};      ///< Velocity in AU per day.
  Vector3 acceleration_au_per_day2{}; ///< Acceleration in AU per day squared.
};

/// @brief Simultaneous geocentric states in the kernel axes.
struct EarthEphemeris {
  CartesianState sun;  ///< Sun relative to Earth.
  CartesianState moon; ///< Moon relative to Earth.
};

/// @brief Angular coordinates and rates in kernel order.
/// @tparam N Number of angles.
template <std::size_t N> struct AngularState {
  std::array<double, N> angles_rad{};        ///< Angles in radians.
  std::array<double, N> rates_rad_per_day{}; ///< Time derivatives in radians per day.
};

/// @brief Lunar mantle angular velocity and acceleration.
struct MantleRotation {
  Vector3 angular_velocity_rad_per_day{};      ///< Angular velocity in radians per day.
  Vector3 angular_acceleration_rad_per_day2{}; ///< Angular acceleration in radians per day squared.
};

/// @brief Terrestrial time minus barycentric dynamical time.
struct TimeOffset {
  double seconds{};         ///< TT minus TDB in seconds.
  double seconds_per_day{}; ///< Rate of change in seconds per TDB day.
};

/// @brief Layout of one Chebyshev series in a DE coefficient record.
struct SeriesDescriptor {
  std::uint32_t offset{};    ///< One-based index of the first coefficient.
  std::uint32_t terms{};     ///< Coefficients per component per subinterval.
  std::uint32_t intervals{}; ///< Subintervals per record.

  /// @brief Check whether the kernel supplies this series.
  /// @return True when the series has coefficients.
  [[nodiscard]] constexpr bool available() const noexcept { return terms != 0; }

  /// @brief Compare the complete layout of two series.
  /// @return True if all three fields match.
  constexpr bool operator==(const SeriesDescriptor &) const = default;
};

/// @brief Header and record layout of a binary ephemeris.
struct Metadata {
  double ephem_start{}; ///< First TDB Julian date, inclusive.
  double ephem_end{};   ///< Last TDB Julian date, inclusive.
  double ephem_step{};  ///< Days per record.
  std::uint32_t ncon{}; ///< Number of constants.
  double au_km{};       ///< Astronomical unit in kilometers.
  double emrat{};       ///< Earth-to-Moon mass ratio.
  /// @brief Series in DE record order. Row 2 is the Earth-Moon barycenter, row 9 the geocentric
  /// Moon.
  std::array<SeriesDescriptor, 15> series{};
  std::uint32_t ephemeris_version{}; ///< Ephemeris version number.
  std::uint32_t kernel_size{};       ///< 32-bit words per record.
  std::uint32_t recsize{};           ///< Bytes per record.
  std::uint32_t ncoeff{};            ///< Doubles per record, including time bounds.
  bool swap_bytes{};                 ///< True if the file and host have different byte orders.
  std::string name{};                ///< Ephemeris label.
};

/// @brief Caller-owned, reusable record and interpolation storage.
/// @details Use one workspace per concurrent caller. Switching models resets its reader.
class Workspace final {
public:
  /// @brief Start with no open reader.
  Workspace() noexcept;
  /// @brief Transfer the reader and cache. The source can be used again.
  /// @param other Workspace to move from.
  Workspace(Workspace &&other) noexcept;
  /// @brief Replace this reader and cache. The source can be used again.
  /// @param other Workspace to move from.
  /// @return This workspace.
  Workspace &operator=(Workspace &&other) noexcept;
  /// @brief Release the reader and cached record.
  ~Workspace();

private:
  Workspace(const Workspace &) = delete;
  Workspace &operator=(const Workspace &) = delete;
  friend class Ephemeris;
  struct Storage;
  std::unique_ptr<Storage> storage_;
};

/// @brief A read-only ephemeris shared across independent workspaces.
class Ephemeris final {
public:
  /// @brief Load metadata and constants once. Keep the file unchanged during use.
  /// @param file Binary JPL DE file.
  /// @return An immutable model or a file diagnostic.
  [[nodiscard]] static Result<std::shared_ptr<const Ephemeris>>
  open(const std::filesystem::path &file);

  /// @brief Check the header for the series needed by a relative state.
  /// @param target Body whose state is requested.
  /// @param center Reference body.
  /// @return True for valid bodies with the required series. Records are checked on access.
  [[nodiscard]] bool supports(Body target, Body center) const noexcept;

  /// @brief Read and validate all coefficient records touched by a closed interval.
  /// @param start First TDB epoch, in either propagation direction.
  /// @param stop Last TDB epoch. Equal endpoints validate a single record.
  /// @return Success or a diagnostic identifying an invalid endpoint or zero-based record.
  [[nodiscard]] Result<void> validate_records(TdbEpoch start, TdbEpoch stop) const;

  /// @brief Evaluate a relative Cartesian state in SI units.
  /// @param epoch TDB Julian date and signed offset in days.
  /// @param target Body whose state is requested.
  /// @param center Origin of the relative state.
  /// @param order Highest derivative to evaluate.
  /// @param[in,out] workspace Caller-owned storage.
  /// @return Target minus center, or a diagnostic.
  [[nodiscard]] Result<CartesianState> state_si(TdbEpoch epoch, Body target, Body center,
                                                DerivativeOrder order, Workspace &workspace) const;

  /// @brief Evaluate a relative Cartesian state in AU and days.
  /// @param epoch TDB Julian date and signed offset in days.
  /// @param target Body whose state is requested.
  /// @param center Origin of the relative state.
  /// @param order Highest derivative to evaluate.
  /// @param[in,out] workspace Caller-owned storage.
  /// @return Target minus center, or a diagnostic.
  [[nodiscard]] Result<AstronomicalState> state_au(TdbEpoch epoch, Body target, Body center,
                                                   DerivativeOrder order,
                                                   Workspace &workspace) const;

  /// @brief Evaluate both geocentric states using the lunar series once.
  /// @param epoch TDB Julian date and signed offset in days.
  /// @param order Highest derivative for both bodies.
  /// @param[in,out] workspace Caller-owned storage.
  /// @return Sun and Moon relative to Earth in SI units, or a diagnostic.
  [[nodiscard]] Result<EarthEphemeris> earth_ephemeris(TdbEpoch epoch, DerivativeOrder order,
                                                       Workspace &workspace) const;

  /// @brief Sample one body pair in input order without allocating an output buffer.
  /// @param epochs TDB dates, in any order.
  /// @param target Body whose state is requested.
  /// @param center Origin of the relative states.
  /// @param order Highest derivative to evaluate.
  /// @param[out] output One SI state per epoch. A failed query leaves its slot and later slots
  /// untouched.
  /// @param[in,out] workspace Caller-owned storage.
  /// @return Success or the first error with the number of completed samples.
  [[nodiscard]] BatchResult state_si_batch(std::span<const TdbEpoch> epochs, Body target,
                                           Body center, DerivativeOrder order,
                                           std::span<CartesianState> output,
                                           Workspace &workspace) const;

  /// @brief Sample both geocentric states in input order.
  /// @param epochs TDB dates, in any order.
  /// @param order Highest derivative for both bodies.
  /// @param[out] output One pair per epoch. A failed query leaves its slot and later slots
  /// untouched.
  /// @param[in,out] workspace Caller-owned storage.
  /// @return Success or the first error with the number of completed samples.
  [[nodiscard]] BatchResult earth_ephemeris_batch(std::span<const TdbEpoch> epochs,
                                                  DerivativeOrder order,
                                                  std::span<EarthEphemeris> output,
                                                  Workspace &workspace) const;

  /// @brief Read the two nutation angles and rates.
  /// @param epoch TDB epoch.
  /// @param[in,out] workspace Caller-owned storage.
  /// @return Nutation series or a diagnostic.
  [[nodiscard]] Result<AngularState<2>> nutations(TdbEpoch epoch, Workspace &workspace) const;
  /// @brief Read the three lunar libration angles and rates.
  /// @param epoch TDB epoch.
  /// @param[in,out] workspace Caller-owned storage.
  /// @return Libration series or a diagnostic.
  [[nodiscard]] Result<AngularState<3>> librations(TdbEpoch epoch, Workspace &workspace) const;
  /// @brief Evaluate the lunar mantle rotation series.
  /// @param epoch TDB epoch.
  /// @param[in,out] workspace Caller-owned storage.
  /// @return Mantle rotation or a diagnostic.
  [[nodiscard]] Result<MantleRotation> mantle_rotation(TdbEpoch epoch, Workspace &workspace) const;
  /// @brief Evaluate the difference between TT and TDB.
  /// @param epoch TDB epoch.
  /// @param[in,out] workspace Caller-owned storage.
  /// @return Time offset and rate or a diagnostic.
  [[nodiscard]] Result<TimeOffset> tt_minus_tdb(TdbEpoch epoch, Workspace &workspace) const;

  /// @brief Inspect the source location.
  /// @return Canonical path resolved when the model opened.
  [[nodiscard]] const std::filesystem::path &path() const noexcept { return *path_; }
  /// @brief Inspect coverage, constants count and layout.
  /// @return Header fields in host byte order.
  [[nodiscard]] const Metadata &metadata() const noexcept { return metadata_; }
  /// @brief Inspect constant values.
  /// @return Values in file order.
  [[nodiscard]] const std::vector<double> &constant_values() const noexcept { return values_; }
  /// @brief Inspect constant names.
  /// @return Six-byte names without null termination in file order.
  [[nodiscard]] const std::vector<std::array<char, 6>> &constant_names() const noexcept {
    return names_;
  }

private:
  Ephemeris(std::filesystem::path path, Metadata metadata, std::vector<std::array<char, 6>> names,
            std::vector<double> values);
  Ephemeris(const Ephemeris &) = delete;
  Ephemeris &operator=(const Ephemeris &) = delete;
  Result<Workspace::Storage *> prepare(TdbEpoch epoch, Workspace &workspace) const;
  Result<std::array<double, 6>> auxiliary(TdbEpoch epoch, std::size_t row,
                                          Workspace &workspace) const;
  std::shared_ptr<const std::filesystem::path> path_;
  Metadata metadata_;
  std::vector<std::array<char, 6>> names_;
  std::vector<double> values_;
};
} // namespace jpl::eph
