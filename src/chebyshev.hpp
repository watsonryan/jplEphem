// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Chebyshev interpolation routines.

#pragma once

#include <array>
#include <cstddef>

namespace jpl::eph::internal {

inline constexpr std::size_t kMaxCheby = 32;

struct InterpolationInfo {
  std::array<double, kMaxCheby> posn_coeff{};
  std::array<double, kMaxCheby> vel_coeff{};
  double twot{0.0};
  std::size_t n_posn_avail{2};
  std::size_t n_vel_avail{2};

  InterpolationInfo() {
    posn_coeff[0] = 1.0;
    posn_coeff[1] = -2.0;
    vel_coeff[0] = 0.0;
    vel_coeff[1] = 1.0;
  }
};

void Interp(InterpolationInfo& iinfo, const double* coef,
            const std::array<double, 2>& t, std::size_t ncf,
            std::size_t ncm, std::size_t na,
            int velocity_flag, double* posvel);

int Dimension(int idx);

}  // namespace jpl::eph::internal
