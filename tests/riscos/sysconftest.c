/* Copyright (c) 2026 Andrew Youll.  */
/* sysconftest: sysconf's answer can change while a program runs (P61).
   _SC_NPROCESSORS_ONLN is 1 until the program opts in to MWC with
   pthread_mwc_default_np (1), then the workers + 1.  With sysconf
   declared __attribute__ ((__const__)), as it was, GCC reused the first
   answer (or called it before the opt-in): the Octave port's OpenBLAS
   saw 1 processor on a Pi 4 with MWC.  Built with -O2, as the tests
   are.  PASS: with MWC loaded, the second answer is above 1; without,
   both are 1.  */
#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <unistd.h>

extern int __ul_mwc_detect (const char *);

int
main (void)
{
  long before = sysconf (_SC_NPROCESSORS_ONLN);
  pthread_mwc_default_np (1);
  long after = sysconf (_SC_NPROCESSORS_ONLN);
  int mwc = __ul_mwc_detect ("MWC_Info");
  printf ("sysconftest: processors %ld before opting in, %ld after (MWC %s)\n",
	  before, after, mwc ? "present" : "not present");
  int ok = before == 1 && (mwc ? after > 1 : after == 1);
  printf ("%s\n", ok ? "PASS" : "FAIL");
  return !ok;
}
