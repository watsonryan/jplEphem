# API Quickstart

## Modern C++ API

```cpp
#include "jpl_eph/jpl_eph.hpp"

jpl::eph::Workspace ws;
auto eph = jpl::eph::Ephemeris::Open("/path/to/unix.430");
auto state = eph.value()->Pleph(2451545.0,
                                jpl::eph::Body::Earth,
                                jpl::eph::Body::Sun,
                                true,
                                ws);
```

## Legacy C API

```c
#include "jpl_eph/jpl_eph_c.h"

double pv[6];
void* eph = jpl_init_ephemeris("/path/to/unix.430", NULL, NULL);
int rc = jpl_pleph(eph, 2451545.0, 3, 11, pv, 1);
jpl_close_ephemeris(eph);
```
