// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// C compatibility API surface.

#pragma once

#include <stddef.h>

#ifdef _WIN32
#define DLL_FUNC __stdcall
#else
#define DLL_FUNC
#endif

#ifdef __cplusplus
extern "C" {
#endif

/** Opens ephemeris and optionally fills constant names and values. */
void* DLL_FUNC jpl_init_ephemeris(const char* ephemeris_filename,
                                  char nam[][6], double* val);
/** Releases resources associated with ephemeris handle. */
void DLL_FUNC jpl_close_ephemeris(void* ephem);
/** Evaluates list-based states compatible with legacy jpl_state behavior. */
int DLL_FUNC jpl_state(void* ephem, double et, const int list[14],
                       double pv[][6], double nut[4], int bary);
/** Evaluates target-center state vector compatible with legacy jpl_pleph. */
int DLL_FUNC jpl_pleph(void* ephem, double et, int ntarg,
                       int ncent, double rrd[6], int calc_velocity);
/** Evaluates target-center state vector in SI units (m, m/s). */
int DLL_FUNC jpl_pleph_si(void* ephem, double et, int ntarg,
                          int ncent, double rrd_si[6], int calc_velocity);
/** Gets legacy double metadata field by tag. */
double DLL_FUNC jpl_get_double(const void* ephem, int value);
/** Gets legacy integer metadata field by tag. */
long DLL_FUNC jpl_get_long(const void* ephem, int value);
/** Writes a sub-ephemeris file over the requested JD interval. */
int DLL_FUNC make_sub_ephem(void* ephem, const char* sub_filename,
                            double start_jd, double end_jd);
/** Returns constant by index and writes associated 6-char constant name. */
double DLL_FUNC jpl_get_constant(int idx, void* ephem, char* constant_name);
/** Returns ephemeris short name token. */
const char* DLL_FUNC jpl_get_ephem_name(const void* ephem);
/** Returns status from last jpl_init_ephemeris call. */
int DLL_FUNC jpl_init_error_code(void);
/** Returns pointer to cached pvsun array. */
double* DLL_FUNC jpl_get_pvsun_ptr(void* ephem);
/** Returns pointer to last-loaded raw coefficient cache record. */
const double* DLL_FUNC jpl_get_cache_ptr(void* ephem);

#define jpl_get_pvsun(ephem) jpl_get_pvsun_ptr(ephem)

#define JPL_EPHEM_START_JD               0
#define JPL_EPHEM_END_JD                 8
#define JPL_EPHEM_STEP                  16
#define JPL_EPHEM_N_CONSTANTS           24
#define JPL_EPHEM_AU_IN_KM              28
#define JPL_EPHEM_EARTH_MOON_RATIO      36
#define JPL_EPHEM_IPT_ARRAY             44
#define JPL_EPHEM_EPHEMERIS_VERSION    224
#define JPL_EPHEM_KERNEL_SIZE          228
#define JPL_EPHEM_KERNEL_RECORD_SIZE   232
#define JPL_EPHEM_KERNEL_NCOEFF        236
#define JPL_EPHEM_KERNEL_SWAP_BYTES    240

#define JPL_EPH_OUTSIDE_RANGE                (-1)
#define JPL_EPH_READ_ERROR                   (-2)
#define JPL_EPH_QUANTITY_NOT_IN_EPHEMERIS    (-3)
#define JPL_EPH_INVALID_INDEX                (-5)
#define JPL_EPH_FSEEK_ERROR                  (-6)

#define JPL_INIT_NO_ERROR                 0
#define JPL_INIT_FILE_NOT_FOUND          -1
#define JPL_INIT_FSEEK_FAILED            -2
#define JPL_INIT_FREAD_FAILED            -3
#define JPL_INIT_FREAD2_FAILED           -4
#define JPL_INIT_FILE_CORRUPT            -5
#define JPL_INIT_MEMORY_FAILURE          -6
#define JPL_INIT_FREAD3_FAILED           -7
#define JPL_INIT_FREAD4_FAILED           -8
#define JPL_INIT_NOT_CALLED              -9
#define JPL_INIT_FREAD5_FAILED          -10

#ifdef __cplusplus
}
#endif
