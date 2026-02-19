// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Micro-benchmark for jpl_pleph hot path.

#include "jpl_eph/jpl_eph_c.h"

#include <array>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {

/** Returns environment variable or fallback value. */
std::string GetEnvOr(const char* key, const std::string& fallback) {
  const char* v = std::getenv(key);
  return (v == nullptr) ? fallback : std::string(v);
}

/** Returns environment variable as integer or fallback value. */
int GetEnvIntOr(const char* key, const int fallback) {
  const char* v = std::getenv(key);
  if (v == nullptr) {
    return fallback;
  }
  const int parsed = std::atoi(v);
  return parsed > 0 ? parsed : fallback;
}

}  // namespace

/** Entry point for perf benchmark executable. */
int main() {
  const std::string eph_path = GetEnvOr("JPL_EPH_TEST_EPH", "");
  if (eph_path.empty()) {
    std::cerr << "set JPL_EPH_TEST_EPH to run benchmark\n";
    return 2;
  }

  const int samples = GetEnvIntOr("JPL_EPH_PERF_SAMPLES", 40);
  const int iterations = GetEnvIntOr("JPL_EPH_PERF_ITERATIONS", 10000);

  void* eph = jpl_init_ephemeris(eph_path.c_str(), nullptr, nullptr);
  if (eph == nullptr) {
    std::cerr << "failed to open ephemeris: error " << jpl_init_error_code() << "\n";
    return 1;
  }

  const double start = jpl_get_double(eph, JPL_EPHEM_START_JD);
  const double end = jpl_get_double(eph, JPL_EPHEM_END_JD);
  const double span = end - start;

  std::vector<double> epochs;
  epochs.reserve(static_cast<std::size_t>(samples));
  for (int i = 0; i < samples; ++i) {
    const double f = (static_cast<double>(i) + 0.5) / static_cast<double>(samples);
    epochs.push_back(start + span * f);
  }

  std::array<double, 6> r{};
  volatile double sink = 0.0;

  const auto t0 = std::chrono::steady_clock::now();
  for (int k = 0; k < iterations; ++k) {
    for (double et : epochs) {
      const int rc = jpl_pleph(eph, et, 3, 11, r.data(), 1);
      if (rc != 0) {
        std::cerr << "jpl_pleph failed rc=" << rc << "\n";
        jpl_close_ephemeris(eph);
        return 1;
      }
      sink += r[0] + r[3];
    }
  }
  const auto t1 = std::chrono::steady_clock::now();

  jpl_close_ephemeris(eph);

  const auto total_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count();
  const long long calls = static_cast<long long>(samples) * static_cast<long long>(iterations);
  const double ns_per_call = static_cast<double>(total_ns) / static_cast<double>(calls);

  std::cout << "calls=" << calls << " total_ns=" << total_ns << " ns_per_call=" << ns_per_call
            << " sink=" << sink << "\n";
  return 0;
}
