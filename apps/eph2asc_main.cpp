// Author: waston
// SPDX-License-Identifier: GPL-3.0-or-later
// Legacy-compatible binary-to-ASCII converter.

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "jpl_eph/jpl_eph_c.h"

/* The format of doubles in JPL ASCII ephemeris files is a little strange. */
static void put_in_buff(char* buff, const double val) {
  int exponent;

  snprintf(buff, 26, "%25.15E", val);
  exponent = atoi(buff + 21) + 1;
  assert(exponent > -90 && exponent < 90);
  snprintf(buff + 20, 13, "D%+03d", exponent);
  buff[1] = buff[2];
  buff[4] = buff[3];
  buff[2] = '0';
  buff[3] = '.';
}

static void error_exit(const int exit_code) {
  printf("'eph2asc' requires as command line arguments the name of a\n");
  printf("JPL DE binary ephemeris and a starting and ending year.  For\n");
  printf("example:\n\neph2asc unix.405 1950 1975\n\n");
  printf("would result in an ASCII ephemeris covering the years 1950 to 1975\n");
  printf("being written to the standard output.\n");
  exit(exit_code);
}

/** Entry point for this CLI utility. */
int main(const int argc, const char** argv) {
  void* eph;
  int rval = -1;

  if (argc < 4) {
    error_exit(-1);
  }
  eph = jpl_init_ephemeris(argv[1], NULL, NULL);
  if (!eph) {
    printf("Ephemeris '%s' not opened; error %d\n", argv[1], jpl_init_error_code());
    error_exit(-2);
  } else {
    const double ephem_step = jpl_get_double(eph, JPL_EPHEM_STEP);
    const double start_jd = jpl_get_double(eph, JPL_EPHEM_START_JD);
    const double J2000 = 2451545.0;
    const int n_coeffs = (int)jpl_get_long(eph, JPL_EPHEM_KERNEL_NCOEFF);
    const int n_to_write = ((n_coeffs + 2) / 3) * 3;
    double jd = (atof(argv[2]) - 2000.) * 365.25 + J2000, vect[6];
    const double jd_end = (atof(argv[3]) - 2000.) * 365.25 + J2000;
    const double* coeffs = jpl_get_cache_ptr(eph);
    int zval, i, rec_num = 1;

    jd = floor((jd - start_jd) / ephem_step) * ephem_step + start_jd;
    while (jd <= jd_end) {
      zval = jpl_pleph(eph, jd + ephem_step / 2., 5, 6, vect, 0);
      coeffs = jpl_get_cache_ptr(eph);
      if (!zval && coeffs) {
        printf("%6d%6d\n", rec_num, n_coeffs);
        rec_num++;
        for (i = 0; i < n_to_write; i++) {
          char buff[40];

          put_in_buff(buff, (i < n_coeffs) ? coeffs[i] : 0.);
          printf("  %s%s", buff, (i % 3 == 2) ? "\n" : "");
        }
      }
      jd += ephem_step;
    }
    jpl_close_ephemeris(eph);
    rval = 0;
  }
  return (rval);
}
