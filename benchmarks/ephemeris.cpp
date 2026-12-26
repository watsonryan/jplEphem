/**
 * @file ephemeris.cpp
 * @brief Measure warm interpolation and widely spaced record lookups.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#include "jpl_eph/jpl_eph.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
using namespace jpl::eph;
using enum Body;
using enum DerivativeOrder;
using Clock = std::chrono::steady_clock;

template <class T> T checked(Result<T> result) {
  if (!result)
    throw std::runtime_error(result.error().message);
  return *result;
}

template <class Function>
void measure(std::string_view name, std::size_t count, unsigned repetitions, Function run) {
  Workspace ws;
  const auto expected = run(ws);
  std::vector<double> timings;
  timings.reserve(repetitions);
  for (unsigned i = 0; i < repetitions; ++i) {
    const auto start = Clock::now();
    const auto checksum = run(ws);
    const auto elapsed = Clock::now() - start;
    if (!std::isfinite(checksum) || checksum != expected)
      throw std::runtime_error("Inconsistent benchmark checksum");
    timings.push_back(std::chrono::duration<double, std::nano>(elapsed).count() /
                      static_cast<double>(count));
  }
  std::ranges::sort(timings);
  const auto median = std::midpoint(timings[(repetitions - 1) / 2], timings[repetitions / 2]);
  std::cout << name << ',' << count << ',' << std::fixed << std::setprecision(2) << median << ','
            << std::scientific << std::setprecision(15) << expected << '\n';
}

double signature(const EarthEphemeris &pair) {
  return pair.sun.position_m[0] + pair.sun.velocity_mps[0] + pair.moon.position_m[0];
}
} // namespace

int main(int argc, char **argv) try {
  unsigned repetitions = 11;
  if (argc == 3) {
    const std::string_view arg(argv[2]);
    const auto [end, ec] = std::from_chars(arg.data(), arg.data() + arg.size(), repetitions);
    if (ec != std::errc{} || end != arg.data() + arg.size() || repetitions == 0)
      throw std::runtime_error("Repetitions must be a positive integer");
  } else if (argc != 2) {
    throw std::runtime_error("Usage: jpl_eph_benchmark <kernel> [repetitions]");
  }
  const auto model = checked(Ephemeris::open(argv[1]));
  const auto &m = model->metadata();
  const auto span = m.ephem_end - m.ephem_start;
  std::vector<TdbEpoch> nearby(8640), wide(40);
  const double start = std::midpoint(m.ephem_start, m.ephem_end) - std::min(1., span) / 2;
  for (std::size_t i = 0; i < nearby.size(); ++i)
    nearby[i] = {start,
                 static_cast<double>(i) * std::min(1., span) / static_cast<double>(nearby.size())};
  for (std::size_t i = 0; i < wide.size(); ++i)
    wide[i] = {m.ephem_start,
               (static_cast<double>(i) + 0.5) * span / static_cast<double>(wide.size())};

  const auto sun = [&](TdbEpoch t, Workspace &ws) {
    return checked(model->state_si(t, Sun, Earth, velocity, ws));
  };
  const auto moon = [&](TdbEpoch t, Workspace &ws) {
    return checked(model->state_si(t, Moon, Earth, position, ws));
  };
  std::cout << "query,epochs,median_ns_per_epoch,checksum\n";
  measure("sun_velocity", nearby.size(), repetitions, [&](Workspace &ws) {
    double sum = 0;
    for (auto t : nearby) {
      const auto state = sun(t, ws);
      sum += state.position_m[0] + state.velocity_mps[0];
    }
    return sum;
  });
  measure("moon_position", nearby.size(), repetitions, [&](Workspace &ws) {
    double sum = 0;
    for (auto t : nearby)
      sum += moon(t, ws).position_m[0];
    return sum;
  });
  measure("separate", nearby.size(), repetitions, [&](Workspace &ws) {
    double sum = 0;
    for (auto t : nearby)
      sum += signature({sun(t, ws), moon(t, ws)});
    return sum;
  });
  measure("paired", nearby.size(), repetitions, [&](Workspace &ws) {
    double sum = 0;
    for (auto t : nearby)
      sum += signature(checked(model->earth_ephemeris(t, velocity, ws)));
    return sum;
  });
  std::vector<EarthEphemeris> output(nearby.size());
  measure("paired_batch", nearby.size(), repetitions, [&](Workspace &ws) {
    const auto result = model->earth_ephemeris_batch(nearby, velocity, output, ws);
    if (!result)
      throw std::runtime_error(result.error().status.message);
    double sum = 0;
    for (const auto &pair : output)
      sum += signature(pair);
    return sum;
  });
  measure("wide_sun_velocity", wide.size(), repetitions, [&](Workspace &ws) {
    double sum = 0;
    for (auto t : wide)
      sum += sun(t, ws).velocity_mps[0];
    return sum;
  });
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 1;
}
