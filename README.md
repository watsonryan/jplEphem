# jpl_eph C++20 Port

Modern C++20 rewrite of Bill Gray's `jpl_eph` with:
- RAII C++ API (`include/jpl_eph/jpl_eph.hpp`)
- Legacy-compatible C API (`include/jpl_eph/jpl_eph_c.h`)
- CMake + presets
- Optional GTest via CPM

## Build

```bash
cmake --preset macos-debug -DJPL_EPH_BUILD_TESTS=OFF
cmake --build --preset macos-debug -j
```

To run tests with dependency fetching:

```bash
cmake --preset macos-debug -DJPL_EPH_FETCH_DEPS=ON
cmake --build --preset macos-debug -j
ctest --preset macos-debug --output-on-failure
```

## CLI tools

Built by default (`JPL_EPH_BUILD_TOOLS=ON`):
- `jpl_eph_info <eph-file>`
- `dump_eph <eph-file>`
- `testeph <eph-file> <jed_tdb> <target> <center> <vel:0|1>`

## API docs

See `docs/API.md` for quick usage examples.

## Status

Implemented:
- Binary header parsing and constants loading
- Endian swap support
- Core Chebyshev interpolation engine
- `jpl_state`/`jpl_pleph` behavior through modern and C APIs

In progress:
- Full parity utilities (`sub_eph`, `merge_de`, `asc2eph`, `eph2asc`, `masses`, `make_mu`)
- Full `make_sub_ephem` implementation
