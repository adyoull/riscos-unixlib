/* Determine processor time.
   Copyright (c) 2011 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <errno.h>
#include <time.h>

#include <internal/os.h>
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
#  include <internal/mwc.h>
#endif

static __inline__ const _kernel_oserror * __attribute__ ((always_inline))
SWI_OS_ReadMonotonicTime (clock_t *resultp)
{
  register const _kernel_oserror *err __asm ("r0");
  register clock_t result __asm ("r1");
  __asm__ volatile ("SWI\t%[SWI_OS_ReadMonotonicTime]\n\t"
		    "MOV\tr1, r0\n\t"
		    "MOVVC\tr0, #0\n\t"
		    : "=r" (err), "=r" (result)
		    : [SWI_OS_ReadMonotonicTime] "i" (OS_ReadMonotonicTime | (1<<17))
		    : "r14", "cc");
  *resultp = result;
  return err;
}

/* 2026 (P69): RISC OS's monotonic centiseconds, counted from the
   machine's start: what clock () gave before.  The library's own timing
   uses this (the switcher's condtimeout, MWC's centisecond anchor, timed
   waits, sleep, select), so its base never changes.  */
clock_t
__ul_clock_os (void)
{
  clock_t result;
  const _kernel_oserror *err;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P17): on another core, from the counter (no SWI).  */
  if (__ul_mwc_on && __ul_mwc_clock (&result))
    return result;
#endif
  if ((err = SWI_OS_ReadMonotonicTime (&result)) != NULL)
    return __ul_seterr (err, ENOSYS);
  return result;
}

/* __ul_clock_os () when the program started (unix/unix.c), or 0.  */
clock_t __ul_clock_base;

/* Return the elapsed processor time.  2026 (P69): counted from the
   program's start, as C means it (the processor time the program has
   used; RISC OS can't tell that apart from the time it has been running,
   so it is that).  It counted from the machine's start: the GNU Octave
   port's cputime (getrusage, below) gave 72,113 s at start-up, the Pi's
   uptime.  Differences between two calls are as before.  */
clock_t
clock (void)
{
  clock_t now = __ul_clock_os ();
  if (now == (clock_t) -1)
    return now;
  return (clock_t) ((unsigned long) now - (unsigned long) __ul_clock_base);
}
