# C++20 Port / Full Rewrite Plan: `Bill-Gray/jpl_eph` → Modern Flight-Software-Grade C++ Library

**Target:** a production-quality, cross-platform (macOS/Linux/Windows) C++20 reimplementation of https://github.com/Bill-Gray/jpl_eph with:
- CMake + **CMakePresets** (Debug/Release/Sanitize/Profile)
- **GTest** for unit/integration tests
- **CPM.cmake** for third-party deps (keep deps minimal)
- No Docker/devcontainers
- Small, focused Git commits with concise messages (never mention any agent/tool names in commit messages)
- Put **`waston` as author in all source files** (file headers) and set Git commit author to `waston`

This repo is **GPL-3.0**; treat licensing as a first-class constraint.

---

## 0) Non‑negotiables / Constraints

### Licensing gate (do this first)
`jpl_eph` is distributed under the **GNU GPL** (repo contains GPLv3 LICENSE; many files mention GPLv2-or-later in headers). This is **incompatible with many proprietary “flight software” distribution models**.

**Before any rewrite begins:**
- Confirm the intended downstream distribution model (open-source vs. proprietary).
- If proprietary/closed: you must **obtain an alternate license** from the original rightsholder(s) or choose a different implementation/approach (e.g., NAIF SPICE Toolkit under its terms).
- If open-source: keep the project GPL-compliant (retain license file, mark modifications, preserve notices as required).

> The plan below assumes GPL compliance is acceptable.

### Functional parity requirements
- Reimplement **all user-visible behavior** of the repo (library + CLI utilities) unless explicitly excluded.
- Preserve numerical semantics of the core ephemeris interpolation as closely as practicable (see determinism rules below).
- Unit/integration tests must cover and match existing behavior. New tests are allowed and encouraged.

### Tooling & build requirements
- **C++20** only (no compiler-specific language extensions; keep portability).
- **CMake** build with **CMakePresets.json** providing:
  - macOS: Debug / Release / Sanitize / Profile
  - Linux: Debug / Release / Sanitize / Profile
  - Windows (MSVC): Debug / Release / Sanitize (ASan if available) / Profile
- No Docker/devcontainers.
- External dependencies only via **CPM.cmake**.

### Git hygiene requirements
- Work is performed inside a git repo; make **small, reviewable commits**.
- Each commit must be scoped (one concern), buildable, and tested when applicable.
- Commit messages must be concise and descriptive, e.g.:
  - `Add CMake scaffolding`
  - `Implement JPL header parser`
  - `Add Chebyshev interpolation tests`
- Do **not** mention any agent/tool names in commits.
- Configure Git author for commits as `waston` (see “Repo bootstrap”).

---

## 1) Baseline: what this repository does today (must be preserved)

The original repo provides:
1. A core **C API** for reading **JPL DE** (and INPOP) *machine-dependent* binary ephemeris files and computing:
   - `jpl_init_ephemeris`, `jpl_close_ephemeris`
   - `jpl_state` (bulk interpolation)
   - `jpl_pleph` (target-center state vector)
   - `jpl_get_double`, `jpl_get_long` (metadata)
   - `jpl_get_constant` (random constant fetch)
   - `make_sub_ephem` (extract sub-ephemeris)
   - `jpl_get_ephem_name`
2. CLI utilities (typical set; verify exact list in repo):
   - `testeph` (verification vs `testpo.xxx`)
   - `dump_eph`
   - `asc2eph`, `eph2asc`
   - `merge_de`, `sub_eph`
   - `masses`, `make_mu`
   - various small test helpers (`hex_comp`, `ftest`, etc.)

Important implementation notes from the original code (must be understood and mirrored):
- Endianness support: handles “wrong byte order” kernels by swapping on the fly.
- File format quirks: header constant count may be capped at 400 even when more exist; code scans for extra constant names.
- Kernel sizing: computed from `ipt` tables and dimensions; supports newer ephemerides (DE4xx, including TT‑TDB entries).
- Performance: uses record caching and Chebyshev polynomial recurrence caching (`interpolation_info`).

---

## 2) Reimplementation strategy

### Guiding principles
- **Correctness first**, then performance.
- Make the *hot path* allocation-free after initialization.
- Maintain **deterministic floating-point behavior** in tests across platforms/compilers as much as possible.
- Use **strong types** and RAII everywhere; no raw `FILE*` in new core code.
- Eliminate layout-dependent hacks (e.g., `jpl_get_pvsun` macro using a struct offset) by providing a proper API while keeping source compatibility where needed.

### Compatibility layers
Provide **two APIs**:

1) **Modern C++ API** (primary; for flight software):
- Namespace: `jpl::eph`
- RAII ephemeris object + explicit per-thread evaluation context (`Workspace`/`Session`)
- Typed enums for bodies and frames
- Clear units and time scale semantics

2) **Legacy C API** (for drop-in replacement of current public header):
- Recreate the C symbols from `jpleph.h` (same names & signatures)
- Internally forward to the C++ implementation
- Replace offset-based macro(s) with macro→function indirection:
  - `#define jpl_get_pvsun(ephem) jpl_get_pvsun_ptr(ephem)`
  - Provide `extern "C" double* jpl_get_pvsun_ptr(void*);`

---

## 3) Target repository layout

Proposed structure:

```
/CMakeLists.txt
/CMakePresets.json
/cmake/CPM.cmake
/cmake/CompilerWarnings.cmake
/cmake/Sanitizers.cmake
/include/jpl_eph/
  jpl_eph.hpp              # modern C++ API
  jpl_eph_c.h              # C API (public, stable)
  jpl_eph_version.h
/src/
  jpl_eph.cpp              # implementation (C++)
  jpl_eph_c.cpp            # C wrapper entry points
  binary_reader.hpp/.cpp   # endian-safe reading helpers
  chebyshev.hpp/.cpp       # interpolation engine
  file_format.hpp/.cpp     # header parsing & layout logic
/apps/
  dump_eph_main.cpp
  testeph_main.cpp
  asc2eph_main.cpp
  eph2asc_main.cpp
  merge_de_main.cpp
  sub_eph_main.cpp
  masses_main.cpp
  make_mu_main.cpp
/tests/
  test_chebyshev.cpp
  test_header_parse.cpp
  test_synthetic_kernel.cpp
  test_integration_testeph.cpp (optional; requires external data)
  test_cli_smoke.cpp
/bench/
  bench_interp.cpp (optional)
```

---

## 4) Coding standards (flight-software oriented)

### Language & library subset
- C++20, `-fno-exceptions` option supported (default OFF for CLI, ON selectable for library if needed).
- Avoid RTTI in core (optional), avoid dynamic polymorphism in hot path.
- Use `std::span`, `std::array`, `std::string_view`, `std::bit_cast`, `std::endian`.
- No UB: no type-punning through pointer casts; use `std::memcpy`/`std::bit_cast`.

### Error handling
Provide both modes (compile-time option):
- **Status/Expected** (default for library): no exceptions.
- Exceptions allowed in CLI tools only (optional).

Recommended pattern:
- `enum class ErrorCode { ... }`
- `struct Status { ErrorCode code; std::string message; }`
- `template<class T> using Expected = tl::expected<T, Status>` (via CPM) *or* a small local `expected` implementation.

### Deterministic floating point policy
For tests and flight determinism:
- Default test builds should enforce *strict FP*:
  - GCC/Clang: `-fno-fast-math -ffp-contract=off -fexcess-precision=standard`
  - MSVC: `/fp:precise` and disable contractions if possible
- Production builds may optionally enable `-ffp-contract=fast` or similar **only if** tests demonstrate tolerances remain acceptable.

Document that bit-for-bit identity across compilers is not guaranteed; enforce tolerances consistent with the original `testeph` behavior (baseline uses ~1e-13, with user-adjustable scaling).

### File headers (author requirement)
Every `.hpp/.cpp/.c/.cmake` file created must start with a short header:

```cpp
// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// (Brief description)
```

Also ensure the repo root includes `LICENSE` (GPLv3 text) and `NOTICE` documenting provenance.

---

## 5) Build system plan (CMake + Presets + CPM)

### CMake targets
- `jpl_eph` (library): build as `STATIC` and `SHARED` options (default static).
- `jpl_eph_c` (library): optional C ABI library or same target with exported symbols.
- `jpl_eph_tools` (executables): each CLI tool as separate target.
- `jpl_eph_tests` (ctest): GTest-based suite.
- Optional: `jpl_eph_bench` (benchmarks).

### CPM dependencies (minimal)
- `googletest` (required for tests)
- Optional:
  - `tl::expected` (if you choose expected-based error handling)
  - `fmt` (CLI formatting only; avoid in core)
  - `fast_float` (only if ASCII parsing performance matters for `asc2eph`)

### Presets
Create `CMakePresets.json` with `configurePresets` and `buildPresets` such as:

- `macos-debug`, `macos-release`, `macos-sanitize`, `macos-profile`
- `linux-debug`, `linux-release`, `linux-sanitize`, `linux-profile`
- `windows-debug`, `windows-release`, `windows-sanitize`, `windows-profile`

Each preset should:
- Set generator appropriate for platform (Ninja preferred; VS on Windows).
- Set `CMAKE_CXX_STANDARD=20`, `CMAKE_CXX_EXTENSIONS=OFF`.
- Set sanitizer flags where supported.
- Turn on warnings (`-Wall -Wextra -Wpedantic`) and treat warnings as errors in CI (option `JPL_EPH_WERROR`).

### Build options (CMake cache)
- `JPL_EPH_BUILD_TESTS` (default ON)
- `JPL_EPH_BUILD_TOOLS` (default ON)
- `JPL_EPH_STRICT_FP` (default ON for tests, ON by default in Debug)
- `JPL_EPH_ENABLE_SANITIZERS` (auto via preset)
- `JPL_EPH_ENABLE_LTO` (default OFF)
- `JPL_EPH_ENABLE_EXCEPTIONS` (default OFF for library)

---

## 6) Core technical design

### 6.1 Ephemeris file model
Create immutable metadata + mutable evaluation context:

- `class Ephemeris` (immutable after open):
  - File path
  - Parsed header:
    - `double start_jd, end_jd, step_days`
    - `uint32_t n_constants`
    - `double au_km, emrat`
    - `uint32_t ipt[15][3]` (offset/count/intervals)
    - `int ephemeris_version`
    - flags: `swap_bytes`, `has_tdb_tt`, etc.
  - Computed kernel properties:
    - `uint32_t kernel_size_words`
    - `uint32_t record_size_bytes`
    - `uint32_t n_coeff_doubles`
  - Constant-name layout logic (400+ constants)

- `class Workspace` (one per thread or per caller):
  - Record cache buffer (`std::vector<double>` sized `n_coeff_doubles`)
  - Cached record index
  - Cached `pvsun` (pos/vel/acc) for last epoch
  - Chebyshev recurrence cache (`InterpolationCache`)

Design goal: `Ephemeris` is shareable (`std::shared_ptr<const Ephemeris>`), `Workspace` is not.

### 6.2 Binary reading & endianness
Implement a `BinaryReader`:
- Wrap `std::ifstream` (or memory-mapped file optionally).
- Provide:
  - `read_exact(offset, span<byte>)`
  - `read_u32(offset, endian)`
  - `read_f64(offset, endian)`
  - `read_string(offset, len)`
- Provide `byteswap_u32`, `byteswap_u64` in-house (C++20 portable).

**Endianness detection** must replicate original behavior but be more robust:
- Primary check: `ncon` out of sane range (e.g., > 10000) ⇒ swap.
- Secondary checks: `start_jd < end_jd`, `0 < step_days <= 128`, `emrat within [81.0, 82.0]` (with tolerance).
- If inconsistent, fail with `FileCorrupt`.

### 6.3 Kernel sizing logic
Mirror original computed sizing:

- `kernel_size_words = 4 + Σ_{i=0..14} 2 * ipt[i][1] * ipt[i][2] * dimension(i)`
- `record_size_bytes = kernel_size_words * 4`
- `n_coeff_doubles = kernel_size_words / 2`

With `dimension(i)`:
- `i == 11` → 2 (nutations)
- `i == 14` → 1 (TT–TDB)
- else → 3

Include strict bounds checks on the computed sizes:
- record size must be multiple of 8
- `n_coeff_doubles` must be within reasonable bounds (e.g., < 5000) unless explicitly overridden.

### 6.4 Chebyshev interpolation engine
Reimplement `interp` as a standalone unit-testable function:
- Input: coefficient pointer, fractional time `t[0]` in [0,1], interval length `t[1]` in days, `ncf`, `ncm`, `na`, output flags (pos/vel/acc)
- Output: arrays for pos/vel(/acc)
- Preserve summation order and recurrence sequence to minimize numerical drift vs baseline.

Add coverage for:
- boundary cases: `t==0`, `t==1`
- `na` selection and index rounding
- `ncf` up to `MAX_CHEBY` (baseline 18)

### 6.5 State computation & frames
Expose a modern API such as:

```cpp
enum class Body : int { Mercury=1, Venus=2, Earth=3, Mars=4, Jupiter=5, Saturn=6,
                        Uranus=7, Neptune=8, Pluto=9, Moon=10, Sun=11,
                        SSB=12, EMB=13, Nutations=14, Librations=15, TT_TDB=17 };

enum class Center : int { /* reuse Body values where valid */ };

struct State6 { std::array<double,6> pv; };         // AU, AU/day
struct Nutation4 { std::array<double,4> nut; };     // rad, rad/day
struct Scalar2 { double value; double rate; };      // TT-TDB and derivative (if applicable)

Expected<State6> pleph(double jed_tdb, Body target, Body center,
                       bool want_velocity, Workspace&);
```

Ensure the legacy mapping is correct:
- `jpl_pleph` uses numeric `ntarg` and `ncent` matching baseline.
- `jpl_state` exposes list-based bulk evaluation; keep behavior.

### 6.6 Constants
Support:
- bulk load of constant names/values (optional)
- random access by index (legacy API)
- direct lookup by name (new API)

Implement the 400+ constant name layout:
- If `ncon` read as 400, scan names after the `START_400TH_CONSTANT_NAME` offset until name length != 6 as baseline did.
- Provide robust stop conditions to avoid scanning into non-name regions.

---

## 7) CLI tools port plan

Reimplement CLI tools in `/apps` using the new library.

**Goal:** preserve behavior and outputs *where sensible*, but also modernize:
- consistent `--help`
- explicit error codes
- avoid platform-specific hard-coded paths

Port list (confirm against repo):
- `dump_eph`: header dump + optionally constants dump + optionally ephemeris sample prints
- `testeph`: implement test driver that reads `testpo.xxx` and compares computed PV values using the same tolerance logic as baseline
- `sub_eph`: extract range; must correctly patch header and copy blocks
- `merge_de`: merge multiple files, check overlap, patch output header end date
- `asc2eph`/`eph2asc`: ASCII conversion tools (performance may matter; consider `fast_float`)
- `masses`, `make_mu`: constant parsing utilities (ok to modernize I/O)
- deprioritize `hex_comp`, `ftest` unless required; if kept, port as simple tools and mark as “developer utilities”.

---

## 8) Test strategy (GTest)

### 8.1 Unit tests (must be self-contained)
1. **Chebyshev interpolation correctness**
   - Construct synthetic coefficients for a known polynomial and verify:
     - position matches analytic evaluation
     - velocity matches derivative scaling in days
     - acceleration optional if supported

2. **Binary reader endianness**
   - Create small in-memory buffers representing u32/f64 values and verify swap logic.

3. **Synthetic ephemeris file tests**
   - Generate a minimal valid JPL-like binary file in the test (write to temp dir):
     - minimal header with known `ipt` layout
     - a constants block (record 1)
     - a tiny number of ephemeris records (record 2+)
   - Choose coefficients so `jpl_pleph` returns predictable values.
   - Generate both little-endian and big-endian variants and ensure both read identically.

### 8.2 Integration tests (optional, but must exist)
Implement tests equivalent to `testeph`:
- Parse `testpo.xxx` files and compare with computed values.
- These tests require:
  - a JPL binary ephemeris file (e.g., `unix.405`, `jpleph.430`, etc.)
  - corresponding `testpo.xxx` file(s)

Do **not** commit huge ephemeris files. Instead:
- Allow an env var or CMake cache var:
  - `JPL_EPH_TEST_DATA_DIR=/path/to/data`
- If not set, skip integration tests with a clear message.

### 8.3 CLI smoke tests
- Run each CLI with `--help` and check exit code 0.
- For tools requiring files, run against the synthetic ephemeris file.

---

## 9) Performance / robustness checkpoints

- Benchmark interpolation throughput:
  - single-thread: repeated calls for same record (cache hit)
  - cache miss (different record)
- Ensure no dynamic allocations in hot path once `Workspace` is constructed.
- Ensure all I/O offsets are bounds-checked; never trust header values blindly.
- Make `Ephemeris` + `Workspace` safe for concurrent use (one workspace per thread).
- Add sanitizer presets and run tests under ASan/UBSan.

---

## 10) Step-by-step implementation plan with small commits

> Each bullet below is a **separate commit** unless noted. Keep diffs small and targeted.

### Phase A — Repo bootstrap (no functionality yet)
1. **Commit:** `Add project scaffolding`
   - Add `CMakeLists.txt`, `CMakePresets.json`, `/cmake/CPM.cmake`
   - Add `.gitignore`, `LICENSE` (GPLv3), `NOTICE`
   - Add basic README with build instructions
   - Configure Git author locally:
     - `git config user.name "waston"`
     - `git config user.email "waston@users.noreply.github.com"` (or project-specific)

2. **Commit:** `Add formatting and warnings configuration`
   - Add `clang-format` config (if desired)
   - Add CMake warnings module; option `JPL_EPH_WERROR`

3. **Commit:** `Add GTest via CPM`
   - Add `tests/` skeleton and a trivial test.

### Phase B — Core library skeleton
4. **Commit:** `Add public headers for C++ and C APIs`
   - `include/jpl_eph/jpl_eph.hpp`
   - `include/jpl_eph/jpl_eph_c.h` with legacy function signatures

5. **Commit:** `Add basic error/status types`
   - Implement `Status`, `ErrorCode`, and `Expected<T>` strategy.

6. **Commit:** `Add endian and binary reader utilities`
   - `binary_reader.*`
   - Unit tests for swap & read.

### Phase C — File format parsing
7. **Commit:** `Implement JPL header parser`
   - Parse title lines, `start/end/step`, `ncon`, `au`, `emrat`, `ipt`
   - Detect DE vs INPOP naming conventions
   - Endianness detection + swaps
   - Compute `kernel_size_words`, `record_size_bytes`, `n_coeff_doubles`
   - Unit tests with synthetic header buffers.

8. **Commit:** `Implement constant name/value access`
   - Bulk constants read (optional)
   - Random access by index (legacy `jpl_get_constant` parity)
   - Tests using synthetic file.

### Phase D — Interpolation engine
9. **Commit:** `Implement Chebyshev interpolation core`
   - Standalone `chebyshev::interp(...)`
   - Thorough unit tests (analytic polynomials, boundaries).

10. **Commit:** `Add Workspace caching`
   - record cache
   - Chebyshev recurrence cache per-workspace
   - tests verifying cache hit/miss behavior doesn’t change outputs

### Phase E — State evaluation (core functionality)
11. **Commit:** `Implement record loading and caching`
   - Seek to `(record_index + 2) * record_size_bytes` for data records
   - Read and swap doubles if needed

12. **Commit:** `Implement pvsun evaluation`
   - Compute sun pos/vel/acc as needed and store in workspace
   - tests for barycentric ↔ heliocentric transforms

13. **Commit:** `Implement jpl_state equivalent`
   - list-based evaluation logic
   - bounds checks on `ipt` offsets
   - parity tests on synthetic file

14. **Commit:** `Implement jpl_pleph equivalent`
   - target/center mapping
   - velocity optional flag
   - parity tests on synthetic file

### Phase F — Legacy C API wrapper
15. **Commit:** `Implement legacy C API wrappers`
   - `extern "C"` functions matching original names/signatures
   - `jpl_get_pvsun` macro indirection to a new function
   - tests that compile a small C TU against `jpl_eph_c.h`

### Phase G — Port CLI tools
16. **Commit:** `Port dump_eph tool`
17. **Commit:** `Port sub_eph tool`
18. **Commit:** `Port merge_de tool`
19. **Commit:** `Port testeph tool`
   - Implement parsing of `testpo.xxx`
   - Implement tolerance scaling flags (`-s` behavior if present)

20. **Commit:** `Port asc2eph tool`
   - Decide ASCII parsing approach (keep custom parser or use `fast_float`)
21. **Commit:** `Port eph2asc tool`
22. **Commit:** `Port masses and make_mu tools`

(Optionally)
23. **Commit:** `Port developer utilities (hex_comp, ftest)`

### Phase H — Integration tests + documentation
24. **Commit:** `Add optional integration tests for real ephemerides`
   - gated on `JPL_EPH_TEST_DATA_DIR`
   - outputs consistent with baseline tolerances

25. **Commit:** `Add benchmarks and profile preset support`
   - optional Google Benchmark via CPM
   - document perf numbers and methodology

26. **Commit:** `Finalize docs and examples`
   - README usage examples for modern API and C API
   - document file format assumptions & supported DE versions

---

## 11) Acceptance checklist

### Build & packaging
- [ ] `cmake --preset <platform>-debug` builds library, tools, tests
- [ ] `cmake --preset <platform>-release` builds
- [ ] `cmake --preset <platform>-sanitize` builds + passes tests (where supported)
- [ ] `cmake --preset <platform>-profile` builds
- [ ] `ctest` passes on all platforms (unit tests always; integration tests when data is provided)

### Functional parity
- [ ] Legacy C symbols exist and behave as baseline for:
  - init/close
  - state/pleph
  - constant access
  - metadata getters
  - sub-ephem extraction
- [ ] CLI tools run and produce sane output; `testeph` matches baseline tolerance behavior.

### Quality
- [ ] No UB / sanitizer clean (ASan/UBSan where available)
- [ ] Hot path allocation-free after workspace init
- [ ] Thread-safe for concurrent reads using one workspace per thread
- [ ] All source files contain `Author: waston` header

---

## 12) Notes / references for implementers
- Project Pluto “jpl_eph” description: https://www.projectpluto.com/jpl_eph.htm
- JPL DE ephemerides export & format pointers: https://ssd.jpl.nasa.gov/planets/eph_export.html

