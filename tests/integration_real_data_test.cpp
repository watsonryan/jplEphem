/**
 * @file integration_real_data_test.cpp
 * @brief Check every supplied JPL testpo row and compare SI and astronomical states.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#include "jpl_eph/jpl_eph.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {
// Retain the original testpo bounds in the native units of each series.
double native_tolerance(int target, int coordinate) {
  if (target <= 13)
    return coordinate <= 3 ? 1e-14 : 2e-17;
  return target == 15 && coordinate > 3 ? 1e-19 : 0.;
}

using namespace jpl::eph;
using enum DerivativeOrder;

template <typename T> T checked(Result<T> value) {
  if (!value)
    throw std::runtime_error(value.error().message);
  return *value;
}

template <std::size_t N>
double element(const std::array<double, N> &values, const std::array<double, N> &rates,
               std::size_t i) {
  return i < N ? values[i] : rates.at(i - N);
}

double coordinate(const Ephemeris &model, TdbEpoch t, int target, int center, std::size_t i,
                  Workspace &ws) {
  switch (target) {
  case 14: {
    const auto a = checked(model.nutations(t, ws));
    return element(a.angles_rad, a.rates_rad_per_day, i);
  }
  case 15: {
    const auto a = checked(model.librations(t, ws));
    return element(a.angles_rad, a.rates_rad_per_day, i);
  }
  case 16: {
    const auto a = checked(model.mantle_rotation(t, ws));
    return element(a.angular_velocity_rad_per_day, a.angular_acceleration_rad_per_day2, i);
  }
  case 17: {
    const auto a = checked(model.tt_minus_tdb(t, ws));
    return i == 0 ? a.seconds : a.seconds_per_day;
  }
  default: {
    const auto a = checked(model.state_au(t, Body(target), Body(center), velocity, ws));
    return element(a.position_au, a.velocity_au_per_day, i);
  }
  }
}

bool check_pair(const Ephemeris &model, TdbEpoch t, Workspace &ws) {
  for (const auto order : {position, velocity, acceleration}) {
    const auto pair = checked(model.earth_ephemeris(t, order, ws));
    if (pair.sun != checked(model.state_si(t, Body::Sun, Body::Earth, order, ws)) ||
        pair.moon != checked(model.state_si(t, Body::Moon, Body::Earth, order, ws)))
      return false;
  }
  return true;
}

// testpo has no Cartesian accelerations. Differentiate geocentric velocities
// away from record and subinterval boundaries with a centered five-point stencil.
double check_acceleration(const Ephemeris &model, Workspace &ws) {
  constexpr double h = 120; // seconds
  const auto &meta = model.metadata();
  double worst = 0;
  for (int i = 0; i < 128; ++i) {
    const double date = std::lerp(meta.ephem_start, meta.ephem_end, (i + 0.5) / 128.);
    // Sample inside the first lunar subinterval of the selected record.
    const double start = meta.ephem_start +
                         std::floor((date - meta.ephem_start) / meta.ephem_step) * meta.ephem_step;
    for (auto body : {Body::Sun, Body::Moon}) {
      const auto sample = [&](int step, DerivativeOrder order = velocity) {
        return checked(
            model.state_si({start, 0.125 + step * h / 86400.}, body, Body::Earth, order, ws));
      };
      const auto a = sample(0, acceleration).acceleration_mps2;
      const auto lo = sample(-1).velocity_mps, hi = sample(1).velocity_mps;
      const auto left = sample(-2).velocity_mps, right = sample(2).velocity_mps;
      for (std::size_t k = 0; k < 3; ++k) {
        const double numeric = (8 * (hi[k] - lo[k]) - (right[k] - left[k])) / (12 * h);
        const double error = std::abs(a[k] - numeric);
        if (!(error <= 5.e-13))
          throw std::runtime_error("DE440 acceleration mismatch at JD " +
                                   std::to_string(start + 0.125));
        worst = std::max(worst, error);
      }
    }
  }
  return worst;
}

// Match the canonical binary64 stream from tests/reference/de440.py on both byte orders.
void write_value(std::ostream &out, double value) {
  out << std::hex << std::setfill('0') << std::setw(16) << std::bit_cast<std::uint64_t>(value)
      << '\n';
}

void write_boundaries(const Ephemeris &model, Workspace &ws, const char *file) {
  std::ofstream out;
  out.exceptions(std::ios::failbit | std::ios::badbit);
  out.open(file, std::ios::binary);
  const auto &m = model.metadata();
  const auto records = static_cast<std::uint32_t>((m.ephem_end - m.ephem_start) / m.ephem_step);
  for (std::uint32_t i = 0; i <= records; ++i) {
    const TdbEpoch t{m.ephem_start + i * m.ephem_step};
    for (const auto body : {Body::Sun, Body::Moon}) {
      const auto state = checked(model.state_au(t, body, Body::Earth, velocity, ws));
      for (const double value : state.position_au)
        write_value(out, value);
      for (const double value : state.velocity_au_per_day)
        write_value(out, value);
    }
  }
  out.close();
}

bool midpoint(const Ephemeris &model, Workspace &ws) {
  const auto &meta = model.metadata();
  const TdbEpoch t{std::midpoint(meta.ephem_start, meta.ephem_end)};
  const auto native = checked(model.state_au(t, Body::Sun, Body::Earth, acceleration, ws));
  const auto si = checked(model.state_si(t, Body::Sun, Body::Earth, acceleration, ws));
  const double meters = meta.au_km * 1000;
  for (std::size_t i = 0; i < 3; ++i)
    if (si.position_m[i] != native.position_au[i] * meters ||
        si.velocity_mps[i] != native.velocity_au_per_day[i] * (meters / 86400) ||
        si.acceleration_mps2[i] !=
            native.acceleration_au_per_day2[i] * (meters / (86400. * 86400.)))
      return false;
  return true;
}
} // namespace

int main(int argc, char **argv) try {
  const auto *file = std::getenv("JPL_EPH_TEST_EPH");
  const auto *testpo = std::getenv("JPL_EPH_TESTPO");
  if (!file || !testpo) {
    std::cerr << "Supply JPL_EPH_TEST_EPH and JPL_EPH_TESTPO\n";
    return 1;
  }
  if (argc != 1 && (argc != 4 || std::string_view(argv[1]) != "--de440")) {
    std::cerr << "Expected no arguments or --de440 ROWS_FILE BOUNDARIES_FILE\n";
    return 1;
  }
  const auto model = checked(Ephemeris::open(file));
  Workspace workspace;
  if (!midpoint(*model, workspace)) {
    std::cerr << "SI midpoint evaluation failed\n";
    return 1;
  }
  std::ifstream input(testpo);
  std::string line;
  std::size_t row = 0, count = 0;
  while (std::getline(input, line)) {
    ++row;
    if (line.starts_with("EOT"))
      break;
  }
  if (!input) {
    std::cerr << "Missing testpo header or EOT marker\n";
    return 1;
  }

  std::ofstream rows;
  if (argc == 4) {
    rows.exceptions(std::ios::failbit | std::ios::badbit);
    rows.open(argv[2], std::ios::binary);
  }
  double worst = 0;
  while (std::getline(input, line)) {
    ++row;
    if (line.find_first_not_of(" \t\r") == std::string::npos)
      continue;
    std::uint32_t version;
    int target, center, component;
    std::string date, token, extra;
    double jd;
    std::istringstream record(line);
    if (!(record >> version >> date >> jd >> target >> center >> component >> token) ||
        (record >> extra) || version != model->metadata().ephemeris_version || !std::isfinite(jd) ||
        target < 1 || target > 17 || (target <= 13 ? center < 1 || center > 13 : center != 0) ||
        component < 1 ||
        component > (target == 14   ? 4
                     : target == 17 ? 2
                                    : 6)) {
      std::cerr << "Invalid or mismatched testpo row " << row << ": " << line << '\n';
      return 1;
    }
    std::istringstream field(token);
    double expected;
    const auto point = token.find('.');
    if (point == std::string::npos || point + 1 == token.size() ||
        token.find_first_not_of("0123456789", point + 1) != std::string::npos ||
        !(field >> expected) || !field.eof() || !std::isfinite(expected)) {
      std::cerr << "Invalid reference value on row " << row << '\n';
      return 1;
    }
    const auto places = token.size() - point - 1;
    const double roundoff = 0.5 * std::pow(10.0, -static_cast<double>(places));
    const double bound =
        native_tolerance(target, component) + std::abs(expected) * 1e-14 + roundoff;
    const double result = coordinate(*model, {jd}, target, center, component - 1, workspace);
    const double delta = std::abs(result - expected);
    if (!check_pair(*model, {jd}, workspace)) {
      std::cerr << "Combined state mismatch on row " << row << '\n';
      return 1;
    }
    if (!(delta <= bound)) {
      std::cerr << std::setprecision(17) << "testpo row " << row << ": " << line << "\nerror "
                << delta << ", tolerance " << bound << '\n';
      return 1;
    }
    if (rows.is_open())
      write_value(rows, result);
    worst = std::max(worst, delta / bound);
    ++count;
  }
  if (!input.eof() || !count) {
    std::cerr << "Incomplete or empty testpo input\n";
    return 1;
  }
  if (rows.is_open()) {
    rows.close();
    write_boundaries(*model, workspace, argv[3]);
  }
  std::cout << count << " reference rows passed. Largest error / tolerance = " << worst << '\n';
  if (model->metadata().ephemeris_version == 440) {
    const auto error = check_acceleration(*model, workspace);
    std::cout << "Largest acceleration difference = " << error << " m/s^2\n";
  }
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 1;
}
