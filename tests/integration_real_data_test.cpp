// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Integration tests against real JPL ephemeris/testpo assets.

#include "jpl_eph/jpl_eph_c.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include <gtest/gtest.h>

namespace {

/** Returns per-component tolerance consistent with legacy testeph behavior. */
double MaxAcceptedError(int ntarg, int ncoord) {
  if (ntarg <= 13 && ncoord <= 3) {
    return 1e-14;
  }
  if (ntarg <= 13 && ncoord > 3) {
    return 2e-17;
  }
  if (ntarg == 15 && ncoord > 3) {
    return 1e-19;
  }
  return 0.0;
}

/** Returns environment variable string or empty string if unset. */
std::string GetEnv(const char* key) {
  const char* v = std::getenv(key);
  return (v == nullptr) ? std::string{} : std::string(v);
}

/** Computes legacy testeph roundoff_error from a parsed testpo line. */
double ComputeRoundoffError(const char* line) {
  const char* tptr = std::strchr(line + 30, '.');
  if (tptr == nullptr) {
    return 0.0;
  }
  ++tptr;
  double roundoff_error = 0.5;
  while (*tptr >= '0' && *tptr <= '9') {
    ++tptr;
    roundoff_error /= 10.0;
  }
  return roundoff_error;
}

}  // namespace

/** Verifies we can open real ephemeris and evaluate a representative state. */
TEST(IntegrationRealData, OpenAndEvaluateMidpoint) {
  const std::string eph_path = GetEnv("JPL_EPH_TEST_EPH");
  if (eph_path.empty()) {
    GTEST_SKIP() << "JPL_EPH_TEST_EPH not set";
  }

  void* eph = jpl_init_ephemeris(eph_path.c_str(), nullptr, nullptr);
  ASSERT_NE(eph, nullptr) << "init error " << jpl_init_error_code();

  const double start = jpl_get_double(eph, JPL_EPHEM_START_JD);
  const double end = jpl_get_double(eph, JPL_EPHEM_END_JD);
  const double jd = 0.5 * (start + end);

  std::array<double, 6> pv{};
  const int rc = jpl_pleph(eph, jd, 3, 11, pv.data(), 1);
  EXPECT_EQ(rc, 0);
  for (double v : pv) {
    EXPECT_TRUE(std::isfinite(v));
  }

  jpl_close_ephemeris(eph);
}

/** Verifies SI convenience method matches AU results converted to SI units. */
TEST(IntegrationRealData, PlephSiMatchesAuConversion) {
  const std::string eph_path = GetEnv("JPL_EPH_TEST_EPH");
  if (eph_path.empty()) {
    GTEST_SKIP() << "JPL_EPH_TEST_EPH not set";
  }

  void* eph = jpl_init_ephemeris(eph_path.c_str(), nullptr, nullptr);
  ASSERT_NE(eph, nullptr) << "init error " << jpl_init_error_code();

  const double start = jpl_get_double(eph, JPL_EPHEM_START_JD);
  const double end = jpl_get_double(eph, JPL_EPHEM_END_JD);
  const double jd = 0.5 * (start + end);
  const double au_m = jpl_get_double(eph, JPL_EPHEM_AU_IN_KM) * 1000.0;
  const double au_per_day_to_m_per_s = au_m / 86400.0;

  std::array<double, 6> pv_au{};
  std::array<double, 6> pv_si{};
  ASSERT_EQ(jpl_pleph(eph, jd, 11, 3, pv_au.data(), 1), 0);
  ASSERT_EQ(jpl_pleph_si(eph, jd, 11, 3, pv_si.data(), 1), 0);

  EXPECT_DOUBLE_EQ(pv_si[0], pv_au[0] * au_m);
  EXPECT_DOUBLE_EQ(pv_si[1], pv_au[1] * au_m);
  EXPECT_DOUBLE_EQ(pv_si[2], pv_au[2] * au_m);
  EXPECT_DOUBLE_EQ(pv_si[3], pv_au[3] * au_per_day_to_m_per_s);
  EXPECT_DOUBLE_EQ(pv_si[4], pv_au[4] * au_per_day_to_m_per_s);
  EXPECT_DOUBLE_EQ(pv_si[5], pv_au[5] * au_per_day_to_m_per_s);

  jpl_close_ephemeris(eph);
}

/** Compares selected lines from testpo file against computed values. */
TEST(IntegrationRealData, TestpoParitySample) {
  const std::string eph_path = GetEnv("JPL_EPH_TEST_EPH");
  const std::string testpo_path = GetEnv("JPL_EPH_TESTPO");
  if (eph_path.empty() || testpo_path.empty()) {
    GTEST_SKIP() << "Set JPL_EPH_TEST_EPH and JPL_EPH_TESTPO for testpo parity";
  }

  const int max_cases = [] {
    const std::string v = GetEnv("JPL_EPH_TESTPO_MAX_CASES");
    if (v.empty()) {
      return 200;
    }
    const int parsed = std::atoi(v.c_str());
    return parsed > 0 ? parsed : 200;
  }();

  void* eph = jpl_init_ephemeris(eph_path.c_str(), nullptr, nullptr);
  ASSERT_NE(eph, nullptr) << "init error " << jpl_init_error_code();

  FILE* f = std::fopen(testpo_path.c_str(), "rb");
  ASSERT_NE(f, nullptr);

  char line[256];
  bool saw_eot = false;
  while (std::fgets(line, sizeof(line), f) != nullptr) {
    if (std::strncmp(line, "EOT", 3) == 0) {
      saw_eot = true;
      break;
    }
  }
  ASSERT_TRUE(saw_eot);

  double roundoff_error = 0.0;
  int used = 0;
  int compared = 0;
  while (std::fgets(line, sizeof(line), f) != nullptr && used < max_cases) {
    const std::size_t len = std::strlen(line);
    if (len < 32 || line[0] == '\n') {
      continue;
    }

    double et = 0.0;
    int ntarg = 0;
    int nctr = 0;
    int ncoord = 0;
    double answer = 0.0;
    if (std::sscanf(line + 15, " %lf %d %d %d %lf", &et, &ntarg, &nctr, &ncoord, &answer) != 5) {
      continue;
    }
    if (ncoord < 1 || ncoord > 6) {
      continue;
    }

    if (roundoff_error == 0.0) {
      roundoff_error = ComputeRoundoffError(line);
    }

    std::array<double, 6> r{};
    const int rc = jpl_pleph(eph, et, ntarg, nctr, r.data(), 1);
    ASSERT_EQ(rc, 0) << "jpl_pleph failed at line: " << line;

    const double computed = r[static_cast<std::size_t>(ncoord - 1)];
    const double del = std::fabs(computed - answer);
    const double tol = MaxAcceptedError(ntarg, ncoord) + std::fabs(answer) * 1e-14 + roundoff_error;
    EXPECT_LE(del, tol) << "line: " << line;

    ++used;
    ++compared;
  }

  EXPECT_GT(compared, 0);
  std::fclose(f);
  jpl_close_ephemeris(eph);
}
