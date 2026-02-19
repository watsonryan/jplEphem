# jpl_eph C++20 Port

Modern C++20 implementation of methods to utilize the JPL DE ephemeris data:
- RAII C++ API (`include/jpl_eph/jpl_eph.hpp`)
- Legacy-compatible C API (`include/jpl_eph/jpl_eph_c.h`)
- CMake + presets
- Optional GTest via CPM

## Architecture

```mermaid
flowchart TD
  A[CLI Apps] --> B[C API Wrapper\njpl_eph_c.cpp]
  A --> C[Modern C++ API\njpl_eph.cpp]
  B --> C
  C --> D[File Parser\nfile_format.cpp]
  C --> E[Chebyshev Engine\nchebyshev.cpp]
  C --> F[Binary Reader\nbinary_reader.cpp]
  D --> F
  E --> C
  G[Integration Tests] --> B
  G --> C
```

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
- `merge_de <output-eph> <input1> <input2> [inputN...]`
- `eph2asc <ephemeris-file> <start-year> <end-year> [output-file]`
- `asc2eph <template-eph> <ascii-file> <output-eph>`
- `masses <ephemeris-file>`
- `make_mu <ephemeris-file> [numbered-mps-file] [mu-template]`

## API docs

See `docs/API.md` for quick usage examples.

## Integration tests with real data

Two integration tests are included and env-gated:
- `IntegrationRealData.OpenAndEvaluateMidpoint`
- `IntegrationRealData.TestpoParitySample`

Set env vars before running `ctest`:

```bash
export JPL_EPH_TEST_EPH=/path/to/jpleph.430
export JPL_EPH_TESTPO=/path/to/testpo.430
export JPL_EPH_TESTPO_MAX_CASES=200
```

If `JPL_EPH_TEST_EPH` / `JPL_EPH_TESTPO` are unset, these tests are skipped.

## Implemented parity core

- Binary header parsing and constants loading
- Endian swap support
- DE430+ extended `ipt` pointer handling
- Core Chebyshev interpolation engine
- `jpl_state` and `jpl_pleph` behavior through modern and C APIs
- `make_sub_ephem` extraction support
