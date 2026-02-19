// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Unit tests for the Chebyshev interpolation engine.

#include "chebyshev.hpp"

#include <array>

#include <gtest/gtest.h>

TEST(Chebyshev, PositionAndVelocityAtMidpoint) {
  jpl::eph::internal::InterpolationInfo info;

  const std::array<double, 3> coeff{2.0, 3.0, 4.0};
  const std::array<double, 2> t{0.5, 1.0};
  std::array<double, 2> out{};

  jpl::eph::internal::Interp(info, coeff.data(), t, 3, 1, 1, 2, out.data());

  EXPECT_NEAR(out[0], -2.0, 1e-15);
  EXPECT_NEAR(out[1], 6.0, 1e-15);
}
