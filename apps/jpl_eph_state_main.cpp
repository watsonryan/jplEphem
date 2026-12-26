/**
 * @file jpl_eph_state_main.cpp
 * @brief Evaluate a relative Cartesian state and requested derivatives in SI units.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#include "arguments.hpp"
#include "jpl_eph/jpl_eph.hpp"

#include <algorithm>
#include <array>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <string_view>

namespace {
using jpl::eph::Body;
using jpl::eph::DerivativeOrder;

/// Accept the DE body number or the matching lowercase body name.
std::optional<Body> parse_body(std::string_view text) {
  static constexpr std::array<std::string_view, 13> names{
      "mercury", "venus", "earth", "mars", "jupiter", "saturn", "uranus",
      "neptune", "pluto", "moon",  "sun",  "ssb",     "emb"};
  int id{};
  if (const auto it = std::ranges::find(names, text); it != names.end())
    return static_cast<Body>(1 + (it - names.begin()));
  if (jpl::eph::cli::integer(text, id) && id >= 1 && id <= static_cast<int>(names.size()))
    return static_cast<Body>(id);
  return std::nullopt;
}

/// Parse the highest requested derivative.
std::optional<DerivativeOrder> parse_order(std::string_view text) {
  if (text == "position")
    return DerivativeOrder::position;
  if (text == "velocity")
    return DerivativeOrder::velocity;
  if (text == "acceleration")
    return DerivativeOrder::acceleration;
  return std::nullopt;
}

/// Write one labeled row in x, y, z order.
void print_vector(std::string_view label, const jpl::eph::Vector3 &v) {
  std::cout << label << ' ' << v[0] << ' ' << v[1] << ' ' << v[2] << '\n';
}
} // namespace

int main(int argc, char **argv) {
  if (argc != 5 && argc != 6) {
    std::cerr << "usage: jpl_eph_state <kernel> <jd-tdb> <target> <center> "
                 "[position|velocity|acceleration]\n";
    return 2;
  }
  const auto target = parse_body(argv[3]);
  const auto center = parse_body(argv[4]);
  const auto order = parse_order(argc == 6 ? argv[5] : "velocity");
  double jd{};
  if (!jpl::eph::cli::number(argv[2], jd) || !target || !center || !order) {
    std::cerr << "Expected a finite TDB Julian date, two body names or IDs (1-13), "
                 "and position, velocity, or acceleration.\n";
    return 2;
  }
  const auto model = jpl::eph::Ephemeris::open(argv[1]);
  if (!model) {
    std::cerr << model.error().message << '\n';
    return 1;
  }
  jpl::eph::Workspace workspace;
  const auto state =
      (*model)->state_si(jpl::eph::TdbEpoch{jd}, *target, *center, *order, workspace);
  if (!state) {
    std::cerr << state.error().message << '\n';
    return 1;
  }
  std::cout << std::setprecision(std::numeric_limits<double>::max_digits10);
  print_vector("position_m", state->position_m);
  if (*order != DerivativeOrder::position)
    print_vector("velocity_mps", state->velocity_mps);
  if (*order == DerivativeOrder::acceleration)
    print_vector("acceleration_mps2", state->acceleration_mps2);
  return std::cout.flush() ? 0 : 1;
}
