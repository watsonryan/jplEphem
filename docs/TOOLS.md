# Command-line tools

The `release` preset builds the tools in `build/release`. Use a binary DE
file from [JPL](https://ssd.jpl.nasa.gov/planets/eph_export.html) or convert
the ASCII distribution with `asc2eph`.

| Command | Purpose |
|---|---|
| `jpl_eph_info kernel` | Show coverage, step size, and constant count. |
| `dump_eph kernel` | List metadata, record layout, and sample constants. |
| `jpl_eph_state kernel 2451545.0 moon earth` | Print the Moon's geocentric position and velocity at J2000 TDB. |
| `sub_eph input output 2000 2010` | Copy whole records intersecting those Julian years. |
| `merge_de output input1 input2 ...` | Merge compatible kernels with adjacent or overlapping coverage. |
| `asc2eph directory -d440 -ooutput.440` | Read the DE440 header and ASCII records in a directory. |
| `eph2asc kernel 2000 2010` | Write ASCII coefficients to standard output. |
| `masses kernel` | Print mass ratios and gravitational parameters. |
| `make_mu kernel [numbered-mps-file] [mu-template]` | Generate an asteroid mass table. |

## Cartesian states

```sh
jpl_eph_state kernel 2451545.0 moon earth acceleration
```

The arguments are a binary kernel, a TDB Julian date, the target, the
center, and an optional derivative order. The state is target minus center.
Use `position` for meters, `velocity` (the default) to include m/s, or
`acceleration` to also include m/s².

Body names in order of JPL ID (1–13) are `mercury`, `venus`, `earth`, `mars`,
`jupiter`, `saturn`, `uranus`, `neptune`, `pluto`, `moon`, `sun`, `ssb` (solar
system barycenter), and `emb` (Earth–Moon barycenter). Numeric IDs work too.
For auxiliary series, use the [C++ API](API.md).

## Kernel conversion

The year arguments use 365.25 days per year from JD 2451545.0 at year 2000.
For `asc2eph`, use `-r2050,2051` to restrict the interval, `-hfilename` to
select a header, and `-v` to list files. The ASCII header and coefficient
files must describe the same release. `eph2asc` writes the coefficients
only. Retain the matching header for conversion back to binary.

The converters write a temporary `.partial` file beside the destination.
They check its record layout, dates, and coefficients before replacing
the destination. ASCII output uses 16 significant digits and can round
arbitrary binary coefficients.
