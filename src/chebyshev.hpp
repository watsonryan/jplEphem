/**
 * @file chebyshev.hpp
 * @brief Interpolate Chebyshev series and their first two derivatives.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <cstddef>
#include <span>

namespace jpl::eph::internal {

/** Maximum supported Chebyshev polynomial order cache. */
inline constexpr std::size_t kMaxCheby = 32;

/** Cached Chebyshev recurrence values for repeated interpolation calls. */
struct InterpolationInfo {
  std::array<double, kMaxCheby> posn_coeff{};
  std::array<double, kMaxCheby> vel_coeff{};
  double twot{0.0};
  std::size_t n_posn_avail{2};
  std::size_t n_vel_avail{2};

  /** Initializes recurrence caches with baseline seeds. */
  InterpolationInfo() {
    posn_coeff[0] = 1.0;
    posn_coeff[1] = -2.0;
    vel_coeff[0] = 0.0;
    vel_coeff[1] = 1.0;
  }
};

/// @brief Normalized record time with the residual kept separate until subinterval selection.
struct InterpolationTime {
  double fraction;
  double step_days;
  double residual{};
};

/// @brief Interpolate a packed series, optionally including rates and accelerations.
void interpolate(InterpolationInfo &cache, std::span<const double> coefficients,
                 InterpolationTime time, std::size_t terms, std::size_t components,
                 std::size_t intervals, int order, std::span<double> output);

/// @brief Number of independent components in a zero-based IPT row.
int dimension(std::size_t row);

} // namespace jpl::eph::internal
