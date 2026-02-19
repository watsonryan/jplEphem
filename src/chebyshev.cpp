// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Chebyshev interpolation routines.

#include "chebyshev.hpp"

#include <cassert>
#include <cmath>

namespace jpl::eph::internal {

void Interp(InterpolationInfo& iinfo, const double* coef,
            const std::array<double, 2>& t, const std::size_t ncf,
            const std::size_t ncm, const std::size_t na,
            const int velocity_flag, double* posvel) {
  const double dna = static_cast<double>(na);
  const double temp = dna * t[0];
  std::size_t l = static_cast<std::size_t>(temp);
  double unused = 0.0;
  double tc = 2.0 * std::modf(temp, &unused) - 1.0;

  assert(ncf < kMaxCheby);
  if (l == na) {
    --l;
    tc = 1.0;
  }

  if (tc != iinfo.posn_coeff[1]) {
    iinfo.n_posn_avail = 2;
    iinfo.n_vel_avail = 2;
    iinfo.posn_coeff[1] = tc;
    iinfo.twot = tc + tc;
  }

  if (iinfo.n_posn_avail < ncf) {
    for (std::size_t i = iinfo.n_posn_avail; i < ncf; ++i) {
      iinfo.posn_coeff[i] = iinfo.twot * iinfo.posn_coeff[i - 1] - iinfo.posn_coeff[i - 2];
    }
    iinfo.n_posn_avail = ncf;
  }

  for (std::size_t i = 0; i < ncm; ++i) {
    const double* coeff_ptr = coef + ncf * (i + l * ncm + 1);
    const double* pc_ptr = iinfo.posn_coeff.data() + ncf;
    double accum = 0.0;
    for (std::size_t j = ncf; j; --j) {
      accum += (*--pc_ptr) * (*--coeff_ptr);
    }
    *posvel++ = accum;
  }

  if (velocity_flag <= 1) {
    return;
  }

  if (iinfo.n_vel_avail < ncf) {
    for (std::size_t i = iinfo.n_vel_avail; i < ncf; ++i) {
      iinfo.vel_coeff[i] = iinfo.twot * iinfo.vel_coeff[i - 1] +
                           2.0 * iinfo.posn_coeff[i - 1] - iinfo.vel_coeff[i - 2];
    }
    iinfo.n_vel_avail = ncf;
  }

  const double vfac = (dna + dna) / t[1];
  for (std::size_t i = 0; i < ncm; ++i) {
    double tval = 0.0;
    const double* coeff_ptr = coef + ncf * (i + l * ncm + 1);
    const double* vc_ptr = iinfo.vel_coeff.data() + ncf;
    for (std::size_t j = ncf - 1; j; --j) {
      tval += (*--vc_ptr) * (*--coeff_ptr);
    }
    *posvel++ = tval * vfac;
  }

  if (velocity_flag == 3) {
    std::array<double, kMaxCheby> accel{};
    for (std::size_t i = 2; i < ncf; ++i) {
      accel[i] = 4.0 * iinfo.vel_coeff[i - 1] + iinfo.twot * accel[i - 1] - accel[i - 2];
    }

    for (std::size_t i = 0; i < ncm; ++i) {
      double tval = 0.0;
      const double* coeff_ptr = coef + ncf * (i + l * ncm + 1);
      const double* ac_ptr = accel.data() + ncf;
      for (std::size_t j = ncf; j; --j) {
        tval += (*--ac_ptr) * (*--coeff_ptr);
      }
      *posvel++ = tval * vfac * vfac;
    }
  }
}

int Dimension(const int idx) {
  if (idx == 11) {
    return 2;
  }
  if (idx == 14) {
    return 1;
  }
  return 3;
}

}  // namespace jpl::eph::internal
