/* Read clock information.
   Copyright (c) 2005-2013 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <errno.h>
#include <kernel.h>
#include <time.h>

#include <internal/os.h>
#include <internal/local.h>

/* 2026: high resolution monotonic time.  RISC OS's monotonic timer only
   ticks every centisecond, which makes frame pacing in games (via
   std::chrono::steady_clock / SDL) jitter by up to 10ms.  Interpolate
   within the current centisecond using the HAL counter (timer 0, which
   generates the centisecond tick).  HAL entries: 19 = HAL_CounterRate,
   20 = HAL_CounterPeriod, 21 = HAL_CounterRead (all read-only).
   Falls back to centisecond resolution if the HAL values look wrong.
   (T6, below: Linux's clock under RISC OS on Linux, and no divisions.)  */
#include <stdint.h>
#include <swis.h>
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
#  include <internal/mwc.h>
#endif

#ifndef __TARGET_SCL__
#  include <pthread.h>
#  include <internal/unix.h>
/* 2026: the last time given (hr_last_sec, hr_last_nsec) is two words,
   so reading or updating it takes two instructions; hold off thread
   switches so a thread can't see half an update (which could make the
   clock jump ahead and stick there).  */
#  define HR_LOCK() \
  do { if (__ul_global.pthread_system_running) __pthread_disable_ints (); } while (0)
#  define HR_UNLOCK() \
  do { if (__ul_global.pthread_system_running) __pthread_enable_ints (); } while (0)
#else
#  define HR_LOCK() do { } while (0)
#  define HR_UNLOCK() do { } while (0)
#endif

#define HAL_CounterRate   19
#define HAL_CounterPeriod 20
#define HAL_CounterRead   21

/* 2026 (T6, from riscos-unixlib-web W32): cheaper.  A browser's main
   loops read the monotonic clock thousands of times a second (GLib asks
   before and after every poll); profiled on a Pi 4 under RISC OS on Linux, reading it
   was 13% of a busy task's time.  Each read was three SWIs (a SWI costs
   about 4.5 us there) and three 64-bit divisions.  Now:

   - On RISC OS on Linux, one call to Linux's own clock_gettime
     (CLOCK_MONOTONIC, through IXSupport_LinuxSyscall), which has
     nanosecond resolution: no interpolation needed.  Tried once; on
     native RISC OS IXSupport isn't there and the HAL way is used.
   - The HAL way: the same three SWIs, but no division: the fraction of
     the centisecond is a multiply by a factor worked out once, and
     seconds and nanoseconds come from the centisecond count, which fits
     in 32 bits.

   Whichever is chosen is kept for the program's life (they count from
   different starting points).  */
#define IXSupport_LinuxSyscall 0x59EC0
#define LINUX_clock_gettime 263		/* ARM EABI, 32-bit time_t */
#define LINUX_clock_gettime64 403	/* the same with 64-bit time (kernels without 32-bit time calls) */
#define LINUX_CLOCK_MONOTONIC 1

static int hr_state;			/* 0 = unknown, 1 = HAL, 2 = Linux, -1 = centiseconds */
static unsigned int hr_period;
static unsigned int hr_margin;		/* T8: hr_period / 16 */
static uint64_t hr_scale;		/* ns per counter tick, << 16 */
static unsigned int hr_last_sec, hr_last_nsec;

static int linux_call = LINUX_clock_gettime;

static int
linux_now (unsigned int *sec, unsigned int *nsec)
{
  union { struct { int32_t tv_sec, tv_nsec; } t32;
	  struct { int64_t tv_sec, tv_nsec; } t64; } ts;
  int result;
  /* IXSupport_LinuxSyscall: r7 the call's number, r0-r6 its arguments,
     r0 its result (negative: -errno).  */
  if (_swix (IXSupport_LinuxSyscall, _INR(0,1)|_IN(7)|_OUT(0),
	     LINUX_CLOCK_MONOTONIC, &ts, linux_call, &result) != NULL)
    return 0;
  if (result == -38 /* ENOSYS */ && linux_call == LINUX_clock_gettime)
    {
      linux_call = LINUX_clock_gettime64;
      return linux_now (sec, nsec);
    }
  if (result != 0)
    return 0;
  if (linux_call == LINUX_clock_gettime64)
    {
      if (ts.t64.tv_sec < 0 || ts.t64.tv_sec > 0xFFFFFFFFll
	  || (uint64_t) ts.t64.tv_nsec >= 1000000000u)
	return 0;
      *sec = (unsigned int) ts.t64.tv_sec;
      *nsec = (unsigned int) ts.t64.tv_nsec;
      return 1;
    }
  if (ts.t32.tv_sec < 0 || (uint32_t) ts.t32.tv_nsec >= 1000000000u)
    return 0;
  *sec = (unsigned int) ts.t32.tv_sec;
  *nsec = (unsigned int) ts.t32.tv_nsec;
  return 1;
}

static int
hr_init (void)
{
  unsigned int rate, period, sec, nsec;

  if (hr_state != 0)
    return hr_state;

  if (linux_now (&sec, &nsec))
    return hr_state = 2;

  /* (T9 review: hr_state is only set once the answer is known, so another
     thread can't see a provisional -1.)  */
  if (_swix (OS_Hardware, _INR(8,9)|_OUT(0), 0, HAL_CounterRate, &rate) != NULL
      || _swix (OS_Hardware, _INR(8,9)|_OUT(0), 0, HAL_CounterPeriod, &period) != NULL)
    return hr_state = -1;

  /* The counter must reload once per centisecond.  */
  if (rate < 10000 || period == 0
      || period < rate / 100 - rate / 10000 - 1
      || period > rate / 100 + rate / 10000 + 1)
    return hr_state = -1;

  hr_period = period;
  hr_margin = period / 16;
  /* ticks * hr_scale >> 16 = ns: 10^7 ns in a period of ticks (the
     counter's own period, so a whole period is exactly 1 cs). ticks is at
     most the period, so the product is at most 10^7 << 16, < 2^40.  */
  hr_scale = (10000000ull << 16) / period;
  __asm__ volatile ("" ::: "memory");	/* the values before the state */
  return hr_state = 1;
}

/* 2026 (T9): CLOCK_MONOTONIC's resolution in nanoseconds, for
   clock_getres: 1 under RISC OS on Linux, one HAL counter tick natively
   (rounded up: 1000 for a 1 MHz counter), 10 ms in the centisecond
   fallback.  */
long int
__ul_monotonic_res_ns (void)
{
  switch (hr_init ())
    {
    case 2:
      return 1;
    case 1:
      return (long int) ((10000000u + hr_period - 1) / hr_period);
    default:
      return 10000000;
    }
}

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
/* 2026 (P72): core 0's anchor when it reads MWC's counter (MWC 0.41,
   interface level 12): the counter value at the first read, and the
   time the HAL way gave then.  Later reads are that time plus the
   counter's movement: no SWI.  Multicore (8 Dec): sysbench's memory test
   on a core-0 thread spent most of its time in clock_gettime, two SWIs a
   read.  Aux threads take this same anchor (pthread/mwcrun.c), so both
   cores give the same time for the same counter value.  Set once, on
   core 0, with the switcher held off.  */
static int c0_anchored;
/* (P120) Within this of a centisecond (ns) core 0's counter read is
   checked against OS_ReadMonotonicTime; if they ever disagree by more
   than C0_LIMIT, core 0 stops using the counter.  */
#define C0_BAND 250000u
#define C0_LIMIT 2000000u
static int c0_fast_off;
static uint64_t c0_anchor_cnt, c0_anchor_ns;
uint64_t __ul_monotonic_ns (void);

int
__ul_monotonic_anchor (uint64_t *ticks, uint64_t *ns)
{
  uint64_t c;
  if (!__ul_mwc_core0_counter (&c))
    return 0;
  if (!c0_anchored)
    (void) __ul_monotonic_ns ();	/* makes the anchor */
  if (!c0_anchored)
    return 0;
  *ticks = c0_anchor_cnt;
  *ns = c0_anchor_ns;
  return 1;
}
#endif

/* The monotonic time as seconds and nanoseconds, never going backwards.  */
static void
monotonic_now (unsigned int *sec_out, unsigned int *nsec_out)
{
  unsigned int cs1, cs2, cnt = 0, sec, nsec;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  uint64_t c0_cnt;
  int c0_anchor_now = 0;
#endif

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P17): on another core, the counter mapped to this clock when
     the first such thread was made (no SWI, and none of the shared
     state below).  */
  uint64_t ns;
  if (__ul_mwc_on && __ul_mwc_monotonic_ns (&ns))
    {
      *sec_out = (unsigned int) (ns / 1000000000u);
      *nsec_out = (unsigned int) (ns % 1000000000u);
      return;
    }
  /* (P72) Core 0, with MWC 0.41: from the anchor.  The first read makes
     the anchor from the time the usual way, below.  */
  if (__ul_mwc_core0_counter (&c0_cnt))
    {
      if (c0_anchored && !c0_fast_off)
	{
	  ns = c0_anchor_ns + __ul_mwc_ticks_ns (c0_cnt > c0_anchor_cnt
						 ? c0_cnt - c0_anchor_cnt : 0);
	  unsigned int ns_lo = (unsigned int) (ns % 1000000000u);
	  unsigned int p = ns_lo % 10000000u;
	  if (p >= C0_BAND && p < 10000000u - C0_BAND)
	    {
	      *sec_out = (unsigned int) (ns / 1000000000u);
	      *nsec_out = ns_lo;
	      return;
	    }
	  /* (P120) Near a centisecond: the counter's time is clamped into
	     the centisecond OS_ReadMonotonicTime gives now, read after the
	     counter (a SWI: any pending tick interrupt is taken first, the
	     ROOL forum's "HAL timer issues", Dec 2026).  Without this a read
	     could be a few us into the next centisecond before the OS had
	     taken the tick (the anchor is a moment late, and the tick
	     interrupt is taken some us after the timer reloads): clocktest
	     check 5, about 30 reads in 100000 with MWC 0.47b.  Clamping a
	     time that only goes up into a centisecond that only goes up
	     still only goes up.  Away from a centisecond (more than
	     C0_BAND from one) the counter's centisecond is the OS's, so no
	     SWI is needed there (95% of reads).  */
	  unsigned int cs;
	  uint64_t lo, hi, adj = 0;
	  _swix (OS_ReadMonotonicTime, _OUT(0), &cs);
	  lo = (uint64_t) cs * 10000000u;
	  hi = lo + 9999999u;
	  if (ns < lo)
	    adj = lo - ns, ns = lo;
	  else if (ns > hi)
	    adj = ns - hi, ns = hi;
	  /* 2026 (P175, found with Multicore's report of 23 Dec): the OS's
	     time may be ahead only because time passed between the two
	     reads: a callback that ran a worker thread's file read, or
	     another task.  Any 2 ms there turned the fast clock off for
	     good, and each later read took the big lock and three SWIs.
	     The counter now says how long it was.  */
	  uint64_t c0_after;
	  if (adj > C0_LIMIT && ns == lo && __ul_mwc_core0_counter (&c0_after)
	      && c0_after > c0_anchor_cnt
	      && c0_anchor_ns + __ul_mwc_ticks_ns (c0_after - c0_anchor_cnt)
		 + C0_LIMIT >= lo)
	    adj = 0;
	  if (adj > C0_LIMIT)
	    {
	      /* The counter and the OS's tick disagree by more than the
		 band: the counter's centisecond can't be trusted away from
		 one either.  From now on core 0 uses the HAL way (it can't
		 go back past anything given: the last time given is made
		 at least the counter's time).  */
	      uint64_t c = c0_anchor_ns + __ul_mwc_ticks_ns (c0_cnt > c0_anchor_cnt
								 ? c0_cnt - c0_anchor_cnt : 0);
	      HR_LOCK ();
	      if (!c0_fast_off)
		{
		  if (c / 1000000000u > hr_last_sec
		      || (c / 1000000000u == hr_last_sec
			  && (unsigned int) (c % 1000000000u) > hr_last_nsec))
		    {
		      hr_last_sec = (unsigned int) (c / 1000000000u);
		      hr_last_nsec = (unsigned int) (c % 1000000000u);
		    }
		  c0_fast_off = 1;
		}
	      HR_UNLOCK ();
	      goto hal_way;
	    }
	  *sec_out = (unsigned int) (ns / 1000000000u);
	  *nsec_out = (unsigned int) (ns % 1000000000u);
	  return;
	}
      if (!c0_anchored)
	c0_anchor_now = 1;
    }
hal_way:
#endif

  switch (hr_init ())
    {
    case 2:
      if (linux_now (&sec, &nsec))
	break;
      /* It worked before, so this shouldn't happen.  Don't fall back to
	 clock (), which counts from RISC OS's start, not Linux's: the
	 clock would then stop until clock () caught up (review,
	 2026-11-25).  Give the last time again and try Linux next time.  */
      HR_LOCK ();
      sec = hr_last_sec;
      nsec = hr_last_nsec;
      HR_UNLOCK ();
      break;
    case -1:
      cs1 = (unsigned int) __ul_clock_os ();
      sec = cs1 / 100;
      nsec = (cs1 % 100) * 10000000u;
      break;
    default:
      /* 2026 (T8, suggested by the web browser): two SWIs instead of
	 three for most reads.  The counter counts down from hr_period and
	 reloads as the centisecond tick happens.  If, when read, it has
	 counted down more than hr_margin (1/16 of a centisecond, 625 us)
	 since it last reloaded, then it reloaded before the centisecond
	 count was read just before it, unless more than hr_margin passed
	 between the two SWIs: the pair is consistent and is used.
	 Otherwise (about 1 read in 16) the centisecond count is read again
	 after it, and the reads are repeated until it hasn't changed, as
	 before.
	 What can make the gap longer: UnixLib's own thread switcher is
	 held off here (HR_LOCK); in a TaskWindow another task can run
	 between the SWIs, so there all three are always read; an interrupt
	 or a callback that takes over 625 us, or a long time with
	 interrupts off, could still give one read up to a centisecond
	 early, which the never-backwards clamp below turns into the last
	 time given (it never goes backwards).  A tick interrupt taken late
	 is covered by the clamp as before.  */
      HR_LOCK ();
      do
	{
	  _swix (OS_ReadMonotonicTime, _OUT(0), &cs1);
	  if (_swix (OS_Hardware, _INR(8,9)|_OUT(0), 0, HAL_CounterRead, &cnt) != NULL)
	    {
	      hr_state = -1;
	      cs2 = cs1;
	      cnt = hr_period;
	      break;
	    }
	  if (cnt < hr_period - hr_margin
#ifndef __TARGET_SCL__
	      && !__ul_global.taskwindow
#endif
	      )
	    break;
	  _swix (OS_ReadMonotonicTime, _OUT(0), &cs2);
	}
      while (cs1 != cs2);
      HR_UNLOCK ();
      if (cnt > hr_period)
	cnt = hr_period;
      sec = cs1 / 100;
      nsec = (cs1 % 100) * 10000000u
	     + (unsigned int) (((uint64_t) (hr_period - cnt) * hr_scale) >> 16);
      if (nsec >= 1000000000u)		/* (a whole period: 1 cs) */
	{
	  nsec -= 1000000000u;
	  sec++;
	}
      break;
    }

  /* The counter can reload a moment before the centisecond count is
     incremented; never let the clock go backwards.  */
  HR_LOCK ();
  if (sec < hr_last_sec || (sec == hr_last_sec && nsec < hr_last_nsec))
    {
      sec = hr_last_sec;
      nsec = hr_last_nsec;
    }
  hr_last_sec = sec;
  hr_last_nsec = nsec;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* (P72) The counter was read before the time: the anchor's time is a
     moment late, never early, so the clock still never goes back.  */
  if (c0_anchor_now && !c0_anchored)
    {
      c0_anchor_cnt = c0_cnt;
      c0_anchor_ns = (uint64_t) sec * 1000000000u + nsec;
      __asm__ volatile ("" ::: "memory");
      c0_anchored = 1;
    }
#endif
  HR_UNLOCK ();
  *sec_out = sec;
  *nsec_out = nsec;
}

uint64_t
__ul_monotonic_ns (void)
{
  unsigned int sec, nsec;
  monotonic_now (&sec, &nsec);
  return (uint64_t) sec * 1000000000u + nsec;
}

/* 2026 (P84, the GNU Octave port's gap 20, second half): the time of day
   in ns since 1970 where the clock is read with OS_Word 14 (core 0, and
   without MWC), to the monotonic clock's resolution instead of a
   centisecond.  RISC OS's clock still decides the centisecond; within it,
   the time since this centisecond was first seen is added (the monotonic
   clock's movement), at most 9.999999 ms.  So it never goes back (a new
   centisecond starts at or after anything the last one gave) and is never
   more than a centisecond from RISC OS's own time.  When calls are far
   apart the first one in a centisecond reads its start: no worse than
   before.  Octave (10 Dec): 20,000 time () calls gave 28 values; tic/toc
   of nothing read 0 a quarter of the time; rng ("shuffle") twice within
   10 ms gave the same seed.  -1 if the clock can't be read.  */
static int64_t rt_cs_seen = INT64_MIN;
static uint64_t rt_cs_mono;

int
__ul_realtime_ns_fine (int64_t *out)
{
  unsigned int buf[2];
  buf[0] = 3;
  if (_kernel_osword (14, (int *) buf) < 0)
    return -1;
  int64_t cs = __cvt_riscos_time_csec (((int64_t) (buf[1] & 0xFF) << 32)
				      + buf[0]);
  int64_t ns = cs * 10000000;
  if (__ul_monotonic_res_ns () < 10000000)
    {
      uint64_t mono = __ul_monotonic_ns ();
      uint64_t sub = 0;
      HR_LOCK ();
      if (cs > rt_cs_seen)
	{
	  rt_cs_seen = cs;
	  rt_cs_mono = mono;
	}
      else if (cs == rt_cs_seen && mono > rt_cs_mono)
	sub = mono - rt_cs_mono;
      /* (cs < rt_cs_seen: the clock was set back, or another thread saw
	 the next centisecond between our reads: its start.)  */
      HR_UNLOCK ();
      if (sub > 9999999)
	sub = 9999999;
      ns += (int64_t) sub;
    }
  *out = ns;
  return 0;
}

/* 2026 (P82, the GNU Octave port's gap 20): the time the program has
   been running, in ns, with the monotonic clock's resolution (a
   microsecond on a Pi) instead of clock ()'s centisecond, which
   CLOCKS_PER_SEC (100) fixes in programs already built.  RISC OS can't
   tell processor time from running time, so, as for clock (), it is the
   latter.  The base is set on the first call, from clock () (which
   counts from the program's start), so the two agree to a centisecond;
   differences between calls have the full resolution.  Octave's
   cputime and speed saw 0 for anything under a centisecond.  */
static uint64_t process_base_ns;
static int process_base_set;

uint64_t
__ul_process_ns (void)
{
  uint64_t now = __ul_monotonic_ns ();
  if (!__atomic_load_n (&process_base_set, __ATOMIC_ACQUIRE))
    {
      clock_t c = clock ();
      uint64_t ran = c == (clock_t) -1 ? 0
		     : (uint64_t) (unsigned long) c * (1000000000u / CLOCKS_PER_SEC);
      process_base_ns = now > ran ? now - ran : 0;
      __atomic_store_n (&process_base_set, 1, __ATOMIC_RELEASE);
    }
  return now > process_base_ns ? now - process_base_ns : 0;
}

int
clock_gettime (clockid_t clk_id, struct timespec *tp)
{
  if (tp == NULL)
    return __set_errno (EFAULT);

  switch (clk_id)
    {
      case CLOCK_REALTIME:
        {
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
	  int64_t rns;
	  if (__ul_mwc_on && __ul_mwc_realtime_ns (&rns))	/* (P47) */
	    {
	      tp->tv_sec = (time_t) (rns / 1000000000);
	      tp->tv_nsec = (long) (rns % 1000000000);
	      if (tp->tv_nsec < 0)
		{
		  tp->tv_nsec += 1000000000;
		  tp->tv_sec -= 1;
		}
	      break;
	    }
#endif
	  /* (P84) To the monotonic clock's resolution.  */
	  int64_t ns;
	  if (__ul_realtime_ns_fine (&ns) < 0)
	    return -1;
	  tp->tv_sec = (time_t) (ns / 1000000000);
	  tp->tv_nsec = (long) (ns % 1000000000);
	  if (tp->tv_nsec < 0)
	    {
	      tp->tv_nsec += 1000000000;
	      tp->tv_sec -= 1;
	    }
          break;
        }

      case CLOCK_MONOTONIC:
	{
	  unsigned int sec, nsec;
	  monotonic_now (&sec, &nsec);
	  tp->tv_sec = (time_t) sec;
	  tp->tv_nsec = (long) nsec;
	  break;
	}

      case CLOCK_PROCESS_CPUTIME_ID:	/* (P82) */
	{
	  uint64_t ns = __ul_process_ns ();
	  tp->tv_sec = (time_t) (ns / 1000000000u);
	  tp->tv_nsec = (long) (ns % 1000000000u);
	  break;
	}

      default:
        return __set_errno (EINVAL);
    }

  return 0;
}
