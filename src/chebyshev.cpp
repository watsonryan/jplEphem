/**
 * @file chebyshev.cpp
 * @brief Interpolate Chebyshev series and their first two derivatives.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#include "chebyshev.hpp"

#include <algorithm>
#include <cassert>

namespace jpl::eph::internal {
namespace {

// DE reference evaluations sum from highest to lowest degree.
double evaluate(std::span<const double> coefficients, std::span<const double> basis) {
  double value = 0;
  for (auto i = coefficients.size(); i > 0; --i)
    value += coefficients[i - 1] * basis[i - 1];
  return value;
}

} // namespace

void interpolate(InterpolationInfo &cache, std::span<const double> coefficients,
                 InterpolationTime time, std::size_t terms, std::size_t components,
                 std::size_t intervals, int order, std::span<double> output) {
  assert(terms > 0 && terms <= kMaxCheby && intervals > 0);
  assert(coefficients.size() >= terms * components * intervals);
  assert(order >= 1 && order <= 3 && output.size() >= components * static_cast<std::size_t>(order));
  const double count = static_cast<double>(intervals);
  const double phase = count * time.fraction;
  const double correction = count * time.residual;
  auto interval = static_cast<std::size_t>(std::clamp(phase + correction, 0., count));
  // The sum can round up to the next subinterval. Compare the residual to
  // the boundary before centering the polynomial on [-1, 1].
  if (interval == intervals ||
      (interval > 0 && (phase - static_cast<double>(interval)) + correction < 0))
    --interval;
  const double x = (2 * (phase - static_cast<double>(interval)) - 1) + 2 * correction;
  if (x != cache.posn_coeff[1]) {
    cache.n_posn_avail = 2;
    cache.n_vel_avail = 2;
    cache.posn_coeff[1] = x;
    cache.twot = x + x;
  }

  auto &p = cache.posn_coeff;
  auto &v = cache.vel_coeff;
  for (std::size_t i = cache.n_posn_avail; i < terms; ++i)
    p[i] = cache.twot * p[i - 1] - p[i - 2];
  cache.n_posn_avail = std::max(cache.n_posn_avail, terms);

  const auto series = [&](std::size_t component) {
    return coefficients.subspan((interval * components + component) * terms, terms);
  };
  for (std::size_t i = 0; i < components; ++i)
    output[i] = evaluate(series(i), p);
  if (order == 1)
    return;

  for (std::size_t i = cache.n_vel_avail; i < terms; ++i)
    v[i] = cache.twot * v[i - 1] + 2 * p[i - 1] - v[i - 2];
  cache.n_vel_avail = std::max(cache.n_vel_avail, terms);
  const double scale = 2 * count / time.step_days;
  for (std::size_t i = 0; i < components; ++i)
    output[components + i] = evaluate(series(i), v) * scale;
  if (order == 2)
    return;

  std::array<double, kMaxCheby> acceleration{};
  for (std::size_t i = 2; i < terms; ++i)
    acceleration[i] = 4 * v[i - 1] + cache.twot * acceleration[i - 1] - acceleration[i - 2];
  for (std::size_t i = 0; i < components; ++i)
    output[2 * components + i] = evaluate(series(i), acceleration) * scale * scale;
}

int dimension(std::size_t row) {
  if (row == 11)
    return 2; // Nutations
  if (row == 14)
    return 1; // TT minus TDB
  return 3;
}

} // namespace jpl::eph::internal
