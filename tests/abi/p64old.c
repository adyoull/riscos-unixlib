/* Copyright (c) 2026 Andrew Youll.  */
/* P64: what <stdio.h> brought through the part-way <pthread.h> before:
   size_t, clock_t, clockid_t, pthread_t and <sched.h>.  */
#include <stdio.h>
int main (void) { clock_t c = 0; clockid_t id = 0; size_t n = 0; pthread_t t = 0;
  (void) c; (void) id; (void) n; (void) t; return sched_yield (); }
