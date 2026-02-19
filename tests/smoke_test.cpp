// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Basic smoke tests.

#include "jpl_eph/jpl_eph.hpp"

#include <gtest/gtest.h>

TEST(Smoke, OpenMissingFileFails) {
  auto eph = jpl::eph::Ephemeris::Open("missing-file.bin");
  ASSERT_FALSE(eph.has_value());
}
