// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Basic test target bootstrap.

#include "jpl_eph/jpl_eph.hpp"

#include <gtest/gtest.h>

TEST(Smoke, OpenStoresPath) {
  auto eph = jpl::eph::Ephemeris::Open("dummy.bin");
  ASSERT_TRUE(eph.has_value());
  EXPECT_EQ(eph.value()->Path(), "dummy.bin");
}
