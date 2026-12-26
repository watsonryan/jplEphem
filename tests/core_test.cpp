/**
 * @file core_test.cpp
 * @brief Test geometry, derivative orders, split dates and model ownership.
 * @author Watson
 */
// SPDX-License-Identifier: GPL-3.0-or-later
#include "fixture.hpp"
#include "jpl_eph/jpl_eph.hpp"

#include <cmath>
#include <future>
#include <iostream>
#include <limits>
#include <type_traits>
#include <utility>

namespace {
using namespace jpl::eph;
using namespace test;
using enum Body;
using enum DerivativeOrder;
constexpr double mid = start + 16;
int failures = 0;
void check(bool ok, const char *label) {
  if (!ok) {
    ++failures;
    std::cerr << label << '\n';
  }
}
bool near(double a, double b, double tolerance = 1e-8) { return std::abs(a - b) < tolerance; }
static_assert(std::is_nothrow_move_constructible_v<Workspace>);
static_assert(std::is_nothrow_move_assignable_v<Workspace>);
static_assert(!std::is_copy_constructible_v<Workspace> && !std::is_copy_assignable_v<Workspace>);
static_assert(!std::is_assignable_v<Ephemeris &, Ephemeris>);
static_assert(!std::is_move_constructible_v<Ephemeris>);
static_assert(
    std::is_same_v<decltype(Ephemeris::open("x")), Result<std::shared_ptr<const Ephemeris>>>);
static_assert(!std::is_convertible_v<Status, Result<CartesianState>>);
} // namespace

int main() {
  const Scratch tmp;
  const auto file = tmp.dir / "a.de", other = tmp.dir / "b.de", bad = tmp.dir / "short.de";
  check(!Ephemeris::open(file), "Missing file accepted");
  write_kernel(file);
  write_kernel(other, -1);
  write_kernel(bad, 1, 1);
  const auto model = Ephemeris::open(file).value();
  Workspace ws;
  const auto sun = [&](const Ephemeris &eph, double jd) {
    return eph.state_au({jd}, Sun, SolarSystemBarycenter, velocity, ws);
  };
  check(sun(*model, mid)->position_au[0] == 1, "Sun direction");
  // Move a warm reader over a different live reader, then reuse both moved-from workspaces.
  {
    const auto alternate = Ephemeris::open(other).value();
    check(sun(*alternate, mid).value().position_au[0] == -1, "New file");
    Workspace moved(std::move(ws));
    check(sun(*model, mid).value().position_au[0] == 1, "Reuse after move construction");
    check(alternate->state_au({mid}, Sun, SolarSystemBarycenter, velocity, moved)
                  .value()
                  .position_au[0] == -1,
          "Moved workspace selects the requested kernel");
    ws = std::move(moved);
    check(sun(*alternate, mid).value().position_au[0] == -1,
          "Move assignment replaces cached reader");
    check(model->state_au({mid}, Sun, SolarSystemBarycenter, velocity, moved)
                  .value()
                  .position_au[0] == 1,
          "Reuse after move assignment");
  }
  write_kernel(other, 1);
  check(sun(*Ephemeris::open(other).value(), mid)->position_au[0] == 1, "Same path, new model");
  check(sun(*model, start)->position_au[0] == 1, "First record start");
  // Distinct solar constants on either side make the record choice observable.
  constexpr double edge = start + 32;
  constexpr double tick = 1e-6 / 86400;
  const auto solar_x = [&](TdbEpoch t) {
    return model->state_au(t, Sun, SolarSystemBarycenter, velocity, ws).value().position_au[0];
  };
  check(solar_x({edge, -tick}) == 1, "Microsecond before an interior boundary");
  check(solar_x({edge}) == 2, "Exact boundary must start the following record");
  check(solar_x({start + 64, -32}) == 2, "Equivalent split date at an interior boundary");
  check(solar_x({edge, tick}) == 2, "Microsecond after an interior boundary");
  check(solar_x({edge, -tick}) == 1, "Earlier record after a backward seek");
  check(solar_x({start + 64, -tick}) == 2, "Microsecond before the final endpoint");
  check(sun(*model, start + 64)->position_au[0] == 2, "Final endpoint");
  const auto broken = Ephemeris::open(bad).value();
  for (int i = 0; i < 2; ++i) {
    const auto state = sun(*broken, start + 48);
    check(!state && state.error().code == ErrorCode::kIo, "Short read and retry");
  }
  check(sun(*broken, mid)->position_au[0] == 1, "Recovery after failure");

  for (const auto sign : {-1., 1.}) {
    const auto pair = model->earth_ephemeris({mid, sign * tick}, velocity, ws).value();
    check(near(pair.sun.position_m[1], sign * 0.001, 1e-12), "Microsecond offset");
  }
  check(!model->earth_ephemeris({start, -tick}, velocity, ws), "Before lower limit");
  check(!model->earth_ephemeris({start + 64, tick}, velocity, ws), "Past upper limit");
  const auto earth = model->state_si({mid}, Earth, SolarSystemBarycenter, velocity, ws).value();
  check(near(earth.position_m[0], 8199000), "Earth from EMB");
  const auto pair = model->earth_ephemeris({mid}, velocity, ws).value();
  check(near(pair.moon.position_m[0], 82000), "Geocentric Moon");
  check(near(model->state_si({mid}, Earth, Moon, position, ws)->position_m[0], -82000),
        "Reverse Moon");
  check(near(pair.sun.velocity_mps[1], 1000), "Sun velocity");
  check(model->earth_ephemeris({mid}, position, ws)->sun.velocity_mps[1] == 0, "Position only");
  // Test kernel Mercury X = 2 T0 + 3 T1 + 4 T2 in km. One subinterval lasts four days.
  const auto mercury =
      model->state_si({start + 2}, Mercury, SolarSystemBarycenter, acceleration, ws).value();
  check(near(mercury.position_m[0], -2000) && near(mercury.velocity_mps[0], 1500. / 86400) &&
            near(mercury.acceleration_mps2[0], 4000. / (86400. * 86400.), 1e-19),
        "Quadratic state in SI");
  check(model->state_si({start + 2}, Mercury, SolarSystemBarycenter, velocity, ws)
                ->acceleration_mps2[0] == 0,
        "Stale acceleration");
  check(model->supports(Sun, Earth) && model->supports(Moon, Earth) &&
            !model->supports(Mars, Earth) && !model->supports(Body(14), Earth),
        "Header coverage");
  const auto mars = model->state_si({mid}, Mars, Earth, velocity, ws);
  check(!mars && mars.error().code == ErrorCode::kUnsupported, "Missing Mars");
  check(!model->state_si({mid}, Body(0), Body(0), position, ws), "Invalid bodies");
  check(!model->state_si({mid}, Body(14), Earth, position, ws), "Auxiliary series used as body");
  check(!model->state_si({mid}, Earth, Earth, DerivativeOrder(4), ws), "Invalid order");
  check(!model->state_si({start - 1}, Sun, Sun, position, ws), "Check coverage before zero vector");
  check(!model->state_si({std::numeric_limits<double>::quiet_NaN()}, Sun, Sun, position, ws),
        "NaN date");
  const auto nut = model->nutations({mid}, ws).value();
  check(nut.angles_rad == std::array<double, 2>{1, 2}, "Nutation angles");
  const auto lib = model->librations({mid}, ws).value();
  check(lib.angles_rad == std::array<double, 3>{3, 4, 5} &&
            lib.rates_rad_per_day == std::array<double, 3>{0, 0, 2},
        "Librations and rates");
  check(!model->tt_minus_tdb({mid}, ws), "Unavailable time offset");
  auto calc = [&] {
    Workspace own;
    for (int i = 0; i < 250; ++i)
      if (!near(model->earth_ephemeris({mid}, velocity, own)->sun.velocity_mps[1], 1000))
        return false;
    return true;
  };
  auto worker = std::async(std::launch::async, calc);
  check(calc() && worker.get(), "Independent workers");
  return failures != 0;
}
