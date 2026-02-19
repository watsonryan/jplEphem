# jpl_eph C++20 Port

Modern C++20 rewrite of Bill Gray's `jpl_eph` with:
- RAII C++ API (`include/jpl_eph/jpl_eph.hpp`)
- Legacy-compatible C API (`include/jpl_eph/jpl_eph_c.h`)
- CMake + presets
- Optional GTest via CPM

## Build

```bash
cmake --preset macos-debug -DJPL_EPH_FETCH_DEPS=ON
cmake --build --preset macos-debug -j
ctest --preset macos-debug --output-on-failure
```

If you need offline builds, disable tests:

```bash
cmake --preset macos-debug -DJPL_EPH_BUILD_TESTS=OFF
cmake --build --preset macos-debug -j
```

## CLI tools

Current binaries:
- `jpl_eph_info <eph-file>`
- `dump_eph <eph-file>`
- `testeph <eph-file> <jed_tdb> <target> <center> <vel:0|1>`
- `sub_eph <input-eph> <output-eph> <start-year> <end-year>`
- `merge_de` (stub)
- `asc2eph` (stub)
- `eph2asc` (stub)
- `masses` (stub)
- `make_mu` (stub)

## API docs

See `docs/API.md` for quick usage examples.

## Implemented parity core

- Binary header parsing and constants loading
- Endian swap support
- DE430+ extended `ipt` pointer handling
- Core Chebyshev interpolation engine
- `jpl_state` and `jpl_pleph` behavior through modern and C APIs
- `make_sub_ephem` extraction support

## Remaining parity work

- Full behavior-compatible ports of `merge_de`, `asc2eph`, `eph2asc`, `masses`, `make_mu`
- Rich integration tests against real ephemerides (`testpo.xxx` workflows)
