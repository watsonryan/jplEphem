/**
 * @file chebyshev_test.cpp
 * @brief Compare the recurrence with a quadratic and its first two derivatives.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#include "chebyshev.hpp"
#include <array>
#include <iostream>

int main() {
  using namespace jpl::eph::internal;
  InterpolationInfo info;
  // 2 T0 + 3 T1 + 4 T2 = 8 x^2 + 3 x - 2. A one-day interval has dx/dt = 2.
  constexpr std::array<double, 3> series{2, 3, 4};
  std::array<double, 3> out{};
  for (double t : {0., 0.5, 1., 0.25, 0.5}) {
    interpolate(info, series, {t, 1.}, 3, 1, 1, 3, out);
    const double x = 2 * t - 1;
    if (out != std::array<double, 3>{8 * x * x + 3 * x - 2, 32 * x + 6, 64}) {
      std::cerr << "Quadratic interpolation failed at " << t << '\n';
      return 1;
    }
  }
  constexpr std::array<double, 6> linear{0, 1, 10, 1, 20, 1};
  interpolate(info, linear, {0.5, 6.0}, 2, 1, 3, 2, out);
  if (out[0] != 10 || out[1] != 1)
    return 1;
  interpolate(info, linear, {1., 6.0}, 2, 1, 3, 2, out);
  if (out[0] != 21 || out[1] != 1)
    return 1;
  // The rounded date and its residual lie on opposite sides of a subinterval boundary.
  constexpr std::array<double, 3> steps{1, 2, 3};
  interpolate(info, steps, {1. / 3 - 1.e-12, 32, 2.e-12}, 1, 1, 3, 1, out);
  if (out[0] != 2) {
    std::cerr << "Expected later subinterval\n";
    return 1;
  }
  interpolate(info, steps, {2. / 3 + 1.e-12, 32, -2.e-12}, 1, 1, 3, 1, out);
  if (out[0] != 2) {
    std::cerr << "Expected earlier subinterval\n";
    return 1;
  }
  std::array<double, kMaxCheby> high{};
  high.back() = 1;
  interpolate(info, high, {1., 2.0}, high.size(), 1, 1, 2, out);
  // T_n(1) = 1 and T'_n(1) = n^2.
  return out[0] != 1 || out[1] != 961;
}
