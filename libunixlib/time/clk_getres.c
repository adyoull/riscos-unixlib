/* clock_getres()
 * Copyright (c) 2005-2013 UnixLib Developers
 * Copyright (c) 2026 Andrew Youll.
 */

#include <errno.h>
#include <time.h>

/* time/clk_gettime.c */
extern long int __ul_monotonic_res_ns (void);

int
clock_getres (clockid_t clk_id, struct timespec *res)
{
  switch (clk_id)
    {
      case CLOCK_MONOTONIC:
      case CLOCK_PROCESS_CPUTIME_ID:	/* (P82): from the same clock */
	/* 2026 (T9): what clock_gettime really gives (T6): one tick of
	   the HAL counter natively (1 us on a Pi), 1 ns under RISC OS on
	   Linux, a centisecond only if neither is there.  It said a
	   centisecond, and 0 A.D. used the answer as the size of a unit
	   of tv_nsec.  */
	if (res != NULL)
	  {
	    res->tv_sec = 0;
	    res->tv_nsec = __ul_monotonic_res_ns ();
	  }
	break;

      case CLOCK_REALTIME:
	/* The time of day has centisecond resolution (OS_Word 14).  */
	if (res != NULL)
	  {
	    res->tv_sec = 0;
	    res->tv_nsec = 10000000;
	  }
	break;

      default:
	return __set_errno (EINVAL);
    }

  return 0;
}
