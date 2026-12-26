# Changelog

## 0.3.0 (unreleased)

- Match JPL's record selection at shared boundaries and check DE440 results
  [bit for bit against the Fortran reader](docs/VALIDATION.md#de440-record-boundaries).
- Return the completed sample count and the original error from batch queries.
  [Rebuild callers](docs/API.md#upgrading-from-02) for the new return type.
- Replace the raw coefficient table with named series descriptors.
- Transfer cached readers with move-only workspaces and preserve native file paths.

## 0.2.0 (development snapshot)

- Require C++23 and CMake 3.25. Install the `jpl::eph` package and C++ header.
  The C API and raw state buffers are gone. [Port and rebuild callers](docs/API.md#upgrading-from-01).
- Add two-part TDB dates, Cartesian accelerations, and separate angular and
  time queries. Share an immutable model across worker-owned workspaces.
- Evaluate only the requested series and derivatives. Reuse lunar data in
  combined Sun and Moon queries and support caller-provided batch output.
- Check record dates, coefficients, header layout, and converter output.
  Replace `testeph` with [`jpl_eph_state`](docs/TOOLS.md).
- Add offline regression tests, installed and embedded consumers, a
  benchmark, and [DE440 reference checks](docs/VALIDATION.md).
