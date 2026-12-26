# Validation

Run the [release build](../README.md#build-and-test) for offline tests.
The suite generates native and byte-swapped kernels. It exercises
scalar and batch queries, partial failures, workspace moves, non-ASCII
file paths, Chebyshev derivatives, record boundaries, Earth-Moon geometry,
malformed files, concurrent queries, and the nine command-line tools.
Separate clients compile against the relocated install and an embedded
source build.

## JPL reference comparison

Supply a [direct-access DE file and its matching testpo file](https://ssd.jpl.nasa.gov/planets/eph_export.html).
The reference preset requires both paths at configure time.

```sh
export JPL_EPH_TEST_EPH=/path/to/linux_p1550p2650.440
export JPL_EPH_TESTPO=/path/to/testpo.440
cmake --preset reference -DJPL_EPH_VERIFY_DE440=ON
cmake --build --preset reference --parallel
ctest --preset reference
ctest --preset reference -L reference -V
```

The strict DE440 check verifies both SHA-256 digests and requires all
13,201 rows. For other releases, configure a separate build without
`JPL_EPH_VERIFY_DE440`. The general check validates the rows supplied.

The [reference driver](../tests/integration_real_data_test.cpp) reads every
row after `EOT`. It checks the release number, target, center, component,
and fixed-decimal reference value. The allowed absolute difference is the
sum of half a unit in the last printed decimal place, `1e-14 × |reference|`,
and the following allowance in native units.

| Component | Additional allowance |
|---|---:|
| Cartesian position | 1e-14 AU |
| Cartesian velocity | 2e-17 AU/day |
| Lunar libration rate | 1e-19 rad/day |
| Other auxiliary values | 0 |

At each reference epoch, the suite compares the combined geocentric
states with separate Sun and Moon queries at all three derivative orders.
DE440 has no testpo accelerations. A five-point derivative of velocity
with a 120-second step checks each acceleration component at 128 epochs
inside the interpolation intervals. The absolute limit is 5e-13 m/s².

The DE440 run on macOS arm64 with Apple Clang 17 passed all 13,201 rows.
The largest error was 0.955 times its tolerance. These checks measure
agreement with the supplied ephemeris. They do not estimate orbit prediction
error.

| Input | SHA-256 |
|---|---|
| `linux_p1550p2650.440` | `29915576d0a6555766b99485ac3056ee415e86df4fce282611c31afb329ad062` |
| `testpo.440` | `45084a7f406b8e41032e7d99dd8042d4df97a9f752a68c06d1a27af16693429f` |

## Other presets

Use the same preset for configure, build, and test. Enable the optional
reference tests on these builds by setting both variables before the
first configure.

| Preset | Checks |
|---|---|
| `shared` | Build and consume the shared library. |
| `asan-ubsan` | Check memory access and undefined behavior. |
| `tsan` | Run the concurrent caller tests under ThreadSanitizer. |
| `docs` | Generate the C++ reference with Doxygen 1.9.4 or newer. Warnings fail the build. |
| `benchmark` | Time interpolation and record reads. |

The optional GitHub Actions reference job uses a provisioned runner.
Set the repository variable `JPL_EPH_REFERENCE_RUNNER` to its label and
define both input paths in the runner environment. Select the reference
input on the default branch.

## Benchmarks and source checks

```sh
cmake --preset benchmark -DJPL_EPH_BUILD_CHECKS=ON
cmake --build --preset benchmark --parallel
build/benchmark/jpl_eph_benchmark "$JPL_EPH_TEST_EPH" 11
cmake --build --preset benchmark --target jpl_eph_format jpl_eph_tidy
```

The [benchmark](../benchmarks/ephemeris.cpp) reports median nanoseconds per
epoch after warm-up. It samples a day at 10-second intervals and 40 dates
across the kernel. Compare `separate` (solar velocity and lunar position)
with `paired` (both velocities) and `paired_batch` (including output writes).
All three checksums use the same components. The optional source checks use
clang-format 23 and clang-tidy on `PATH`.
