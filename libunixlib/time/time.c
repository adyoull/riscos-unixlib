/* Get time in seconds.
   Copyright (c) 2005-2014 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <kernel.h>
#include <time.h>

#include <internal/local.h>
#include <internal/os.h>
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
#  include <stdint.h>
#  include <internal/mwc.h>
#endif

/* #define DEBUG */
#ifdef DEBUG
#  include <sys/debug.h>
#endif

time_t
time (time_t *timep)
{
  time_t time1;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  int64_t rns;
  if (__ul_mwc_on && __ul_mwc_realtime_ns (&rns))	/* (P47) */
    {
      time1 = (time_t) (rns >= 0 ? rns / 1000000000
				 : -((-rns + 999999999) / 1000000000));
      if (timep != NULL)
	*timep = time1;
      return time1;
    }
#endif
  unsigned int buf[2];
  buf[0] = 3;
  if (_kernel_osword (14, (int *)buf) < 0)
    time1 = (time_t) -1;
  else
    {
      time1 = __cvt_riscos_time (buf[1], buf[0]);
#ifdef DEBUG
      debug_printf ("time():  t1 = %x, b[1] = %x, b[0] = %x\n",
		    time1, buf[1], buf[0]);
#endif
    }

  if (timep != NULL)
    *timep = time1;

  return time1;
}
