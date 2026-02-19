// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// C compatibility API surface.

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void* jpl_init_ephemeris(const char* ephemeris_filename, char nam[6], double* val);
void jpl_close_ephemeris(void* ephem);
int jpl_pleph(void* ephem, const double et[2], int ntarg, int ncent, double rrd[6], int calc_velocity);

#ifdef __cplusplus
}
#endif
