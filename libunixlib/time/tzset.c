/* tzset ()
 * Written by Nick Burrett on 12 July 1997.
 * Copyright (c) 1997-2010 UnixLib Developers
 * Copyright (c) 2026 Andrew Youll.
 */

#include <ctype.h>
#include <locale.h>
#ifndef __TARGET_SCL__
#  include <pthread.h>
#endif
#include <string.h>
#include <swis.h>
#include <time.h>

#ifndef __TARGET_SCL__
#  include <internal/unix.h>
#endif
#include <internal/os.h>

#ifndef __TARGET_SCL__
/* The default timezones.  */
static char __tzname[2][8] = { "GMT", "BST" };
char *tzname[2] = { __tzname[0], __tzname[1] };
#endif

/* System V compatibility variables.  */
int timezone = 0, daylight = 0;

#ifndef __TARGET_SCL__
/* 2026 (P75, from Multicore's review, 9 Dec): the answer is kept for a
   second (for the same LC_TIME territory).  localtime, mktime, strftime,
   ctime_r and gettimeofday call tzset each time, and each call was two
   Territory SWIs, forwarded to core 0 from a thread on another core,
   with the big lock held across them.  A time zone or daylight-saving
   change is seen within a second.  */
static int tz_valid, tz_territory;
static clock_t tz_when;
#endif

void
tzset (void)
{
#ifndef __TARGET_SCL__
  int territory = __locale_global.locale_territory[LC_TIME];
  if (__atomic_load_n (&tz_valid, __ATOMIC_ACQUIRE)
      && territory == tz_territory
      && (unsigned long) __ul_clock_os () - (unsigned long) tz_when < 100)
    return;

  PTHREAD_UNSAFE
#endif

  /* Get timezone information for current territory.  */
  _kernel_swi_regs regs;
#ifndef __TARGET_SCL__
  regs.r[0] = __locale_global.locale_territory[LC_TIME];
#else
  regs.r[0] = -1; /* Current territory.  */
#endif
  int nondstoffset;
  if (_kernel_swi (Territory_ReadTimeZones, &regs, &regs) == NULL)
    {
      /* regs[0] contains a pointer to the name of the standard time zone.
	 regs[1] contains a pointer to the name of the daylight saving time.
	 We copy these strings to be safe if their location should change. */
#ifndef __TARGET_SCL__
      strncpy (__tzname[0], (const char *) (__UINTPTR_TYPE__) (unsigned int) regs.r[0], 7);
      __tzname[0][7] = '\0';
      strncpy (__tzname[1], (const char *) (__UINTPTR_TYPE__) (unsigned int) regs.r[1], 7);
      __tzname[1][7] = '\0';
#endif
      nondstoffset = regs.r[2];
    }
  else
    {
#ifndef __TARGET_SCL__
      strcpy (__tzname[0], "GMT");
      strcpy (__tzname[1], "BST");
#endif
      nondstoffset = 0;
    }
#ifndef __TARGET_SCL__
  tzname[0] = __tzname[0];
  tzname[1] = __tzname[1];
#endif

  /* To determine if we are in DST, we need to read the offset of the
     current time zone and compare against the non-DST version.  */
  if (_kernel_swi (Territory_ReadCurrentTimeZone, &regs, &regs) == NULL)
    daylight = (nondstoffset == regs.r[1]) ? 0 : 1;
  else
    daylight = 0;

  timezone = -(regs.r[1] / 100);
  /* Add 1 hour if we're in daylight saving time.  */
  if (daylight)
    timezone += 3600 * daylight;

#ifndef __TARGET_SCL__
  tz_territory = territory;
  tz_when = __ul_clock_os ();
  __atomic_store_n (&tz_valid, 1, __ATOMIC_RELEASE);
#endif
}
