/* Get time.
   Copyright (c) 2003-2013 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <errno.h>
#include <kernel.h>
#include <time.h>
#include <sys/time.h>

#include <internal/os.h>
#include <internal/local.h>
#include <stdint.h>

/* time/clk_gettime.c (P84).  */
extern int __ul_realtime_ns_fine (int64_t *__ns);
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
#  include <stdint.h>
#  include <internal/mwc.h>
#endif

/* The `gettimeofday' function returns the current date and time in
   the `struct timeval' structure indicated by TP.  Information about
   the time zone is returned in the structure pointed at TZP.  If the
   TZP argument is a NULL pointer, time zone information is ignored.

   The return value is `0' on success and `-1' on failure.  The
   following `errno' error condition is defined for this function:

   `ENOSYS'
   The operating system does not support getting time zone
   information, and TZP is not a null pointer.  The GNU
   operating system does not support using `struct timezone' to
   represent time zone information; that is an obsolete feature
   of 4.3 BSD.  */


/* Get the current time of day and timezone information,
   putting it into *TV and *TZ.  If TZ is NULL, *TZ is not filled.
   Returns 0 on success, -1 on errors.  */
int
gettimeofday (struct timeval *tv, struct timezone *tz)
{
  if (tv == NULL)
    return __set_errno (EINVAL);

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  int64_t rns;
  if (__ul_mwc_on && __ul_mwc_realtime_ns (&rns))	/* (P47) */
    {
      tv->tv_sec = (time_t) (rns / 1000000000);
      tv->tv_usec = (suseconds_t) ((rns % 1000000000) / 1000);
      if (tv->tv_usec < 0)
	{
	  tv->tv_usec += 1000000;
	  tv->tv_sec -= 1;
	}
      goto tz;
    }
#endif
  /* 2026 (P84): to the microsecond (time/clk_gettime.c); it gave
     centiseconds.  */
  int64_t ns;
  if (__ul_realtime_ns_fine (&ns) < 0)
    return -1;
  tv->tv_sec = (time_t) (ns / 1000000000);
  tv->tv_usec = (suseconds_t) ((ns % 1000000000) / 1000);
  if (tv->tv_usec < 0)
    {
      tv->tv_usec += 1000000;
      tv->tv_sec -= 1;
    }

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
tz:
#endif
  if (tz != NULL)
    {
      tzset (); /* Initialises timezone & daylight.  */

      tz->tz_minuteswest = timezone / 60;
      tz->tz_dsttime = 0;
    }

  return 0;
}
