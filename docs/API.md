# State queries

All epochs are Julian dates on the TDB time scale. Convert UTC or TT before
calling the library. The result is the geometric state of the target minus
the center at the same epoch.

## Geocentric Sun and Moon

```cpp
#include <jpl_eph/jpl_eph.hpp>
#include <iostream>

int main(int argc, char **argv) {
  using namespace jpl::eph;
  if (argc != 2) return 2;
  const auto model = Ephemeris::open(argv[1]);
  if (!model) {
    std::cerr << model.error().message << '\n';
    return 1;
  }
  Workspace workspace;
  const TdbEpoch epoch{2451545.0, 1e-6 / 86400.0};
  const auto pair = (*model)->earth_ephemeris(epoch, DerivativeOrder::velocity, workspace);
  if (!pair) {
    std::cerr << pair.error().message << '\n';
    return 1;
  }
  for (double x : pair->moon.position_m) std::cout << x << '\n';
  for (double v : pair->sun.velocity_mps) std::cout << v << '\n';
}
```

The example evaluates one microsecond after J2000 TDB. For J2000 itself
use `TdbEpoch{2451545.0}`. Keep small offsets separate to avoid rounding
them away when adding them to the Julian date.

## Queries

| Method | Result | Units |
|---|---|---|
| `state_si` | Cartesian state | m, m/s, m/s² |
| `state_au` | Cartesian state | AU, AU/day, AU/day² |
| `earth_ephemeris` | Geocentric Sun and Moon | m, m/s, m/s² |
| `nutations` | Two angles and rates | rad, rad/day |
| `librations` | Three angles and rates | rad, rad/day |
| `mantle_rotation` | Lunar angular velocity and acceleration | rad/day, rad/day² |
| `tt_minus_tdb` | Time offset and rate | s, s/day |

Use `DerivativeOrder::position`, `velocity`, or `acceleration` to specify the
highest derivative for Cartesian queries. Unrequested derivatives are zero.
For example, a lunar position needs only the geocentric lunar series.

```cpp
const auto moon = (*model)->state_si(epoch, Body::Moon, Body::Earth,
                                     DerivativeOrder::position, workspace);
```

`supports(target, center)` checks series availability in the header. An
absent series returns `ErrorCode::kUnsupported`. The library checks each
record when it reads it. All queries return `std::expected<T, Status>`.

## Batches

`state_si_batch` and `earth_ephemeris_batch` accept spans of epochs and
caller-owned results of the same length. They process epochs in input order
and reuse the workspace. A length mismatch leaves the output untouched.
On a failed query, the diagnostic gives the zero-based index. Only earlier
entries contain results from the call.

```cpp
const std::array<TdbEpoch, 2> times{{epoch, {2451545.0, 10.0 / 86400.0}}};
std::array<EarthEphemeris, 2> pairs;
const auto result = (*model)->earth_ephemeris_batch(
    times, DerivativeOrder::velocity, pairs, workspace);
if (!result) std::cerr << result.error().message << '\n';
```

## Ownership and interpolation

`Ephemeris::open` reads metadata and constants once. Keep the file unchanged
while the model is in use. Share the model between threads and give each
worker a `Workspace`. A workspace opens its reader lazily and caches one
record. Switching models replaces the reader. A failed read invalidates
the cache, so a retry must read the file again.

The reader accepts either byte order and packed records of up to 5,000
doubles with up to 32 terms per component. It checks the record dates and
coefficients on first access. Both coverage endpoints are valid. At a shared
record boundary, interpolation uses the preceding record.

The kernel stores the Earth-Moon barycenter and the Moon relative to Earth.
For a barycentric Earth state, the library subtracts the geocentric Moon
state divided by `1 + EMRAT` from the barycenter. A Moon-relative-to-Earth
query uses the geocentric series directly.

## Upgrading from 0.1

Version 0.2 removes the C API, raw interpolation lists, and six-element
state arrays. Port callers to the [C++23 header](../include/jpl_eph/jpl_eph.hpp)
and rebuild downstream libraries and applications. The CMake target is
`jpl::eph`. Use `Ephemeris::open` to obtain a shared immutable model.
Replace `PlephSi` with `state_si` and `Pleph` with `state_au` or the
corresponding auxiliary method. Use [`jpl_eph_state`](TOOLS.md) for
command-line Cartesian queries.
