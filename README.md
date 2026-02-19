# jpl_eph C++20 Port

Modern C++20 port of `Bill-Gray/jpl_eph` with a modern API and legacy C wrapper.

## Build

```bash
cmake --preset macos-debug
cmake --build --preset macos-debug -j
ctest --preset macos-debug --output-on-failure
```

## Status

Scaffolding is in place; parser/interpolation/state parity work is in progress.
