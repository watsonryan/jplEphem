# jplEphem

jplEphem computes relative positions, velocities, and accelerations from
[JPL Development Ephemerides](https://ssd.jpl.nasa.gov/planets/eph_export.html)
in C++23. Query a body pair in SI or astronomical units, or get the
geocentric Sun and Moon together for orbit propagation. Scalar and batch
queries accept two-part TDB Julian dates.

The reader accepts direct-access binary DE files. SPICE SPK (`.bsp`) files
use a different format. The library also reads nutations, lunar librations,
lunar mantle angular velocities, and TT minus TDB when the file includes them.

## Build and test

Use CMake 3.25 or newer, Ninja, and a C++23 toolchain with `std::expected`.
The default tests generate their own kernels and run offline.

```sh
cmake --preset release
cmake --build --preset release --parallel
ctest --preset release
```

The [example](examples/earth_moon.cpp) prints the geocentric Moon state at
the midpoint of a binary file’s coverage.

```sh
build/release/jpl_eph_example /path/to/linux_p1550p2650.440
```

## Use from CMake

```sh
cmake --install build/release --prefix "$PWD/build/install"
```

Point your application’s `CMAKE_PREFIX_PATH` at that installation.

```cmake
find_package(jpl_eph 0.2 CONFIG REQUIRED)
target_link_libraries(my_propagator PRIVATE jpl::eph)
```

The same target works with `add_subdirectory`. Embedded builds leave tests,
tools, examples, and installation off by default. Astroforces can discover
the installed package through `CMAKE_PREFIX_PATH`.

[API and migration](docs/API.md) · [Tools](docs/TOOLS.md) ·
[Validation](docs/VALIDATION.md) · [Changelog](CHANGELOG.md)

[GPL-3.0-or-later](LICENSE) · [Attribution and data](NOTICE)
