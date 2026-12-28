/* Condition variables
   Written by Alex Waugh.
   Copyright (c) 2002, 2003, 2004, 2005, 2006, 2020 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <errno.h>
#include <time.h>
#include <sys/time.h>

#include <internal/os.h>
#include <internal/unix.h>
#include <internal/mwc.h>
#include <pthread.h>

#ifdef PTHREAD_DEBUG
#  include <sys/debug.h>
#endif

/* Initialise a condition variable with the given attributes */
int
pthread_cond_init (pthread_cond_t *cond, const pthread_condattr_t *attr)
{
  if (cond == NULL)
    return EINVAL;

  cond->waiting = NULL;
  cond->clock_id = attr ? attr->clock_id : CLOCK_REALTIME;

  return 0;
}

/* Destroy a condition variable */
int
pthread_cond_destroy (pthread_cond_t *cond)
{
  if (cond == NULL)
    return EINVAL;

  return 0;
}

/* Wait for a condition variable to be signalled */
int
pthread_cond_wait (pthread_cond_t *cond, pthread_mutex_t *mutex)
{
  return pthread_cond_timedwait (cond, mutex, NULL);
}

/* 2026: turn ABSTIME, an absolute time on the condition variable's clock
   CLOCK_ID, into a deadline on __ul_clock_os () (clock () before P69),
   which the scheduler compares (pthread/context.c).  The old code took ABSTIME minus time (), which has
   a resolution of one second, so every wait overran by up to a second; for
   a CLOCK_MONOTONIC condition variable it added clock () to a time that was
   already absolute.  Both clocks have centisecond resolution or better, so
   the difference is exact; it's rounded up (a wait may be a little late,
   never early).  Returns 0 and the deadline in *DEADLINE, ETIMEDOUT if
   ABSTIME has passed, or EINVAL.  Found and fixed by Rob Heaton
   (riscos-gcc16, his report 11); his code.  */
static int
cond_deadline (clockid_t clock_id, const struct timespec *abstime,
               clock_t *deadline)
{
  struct timespec now;
  long long secs;
  long nsecs, cs;

  if (abstime->tv_nsec < 0 || abstime->tv_nsec >= 1000000000L)
    return EINVAL;

  if (clock_gettime (clock_id, &now) != 0)
    return EINVAL;

  /* Time remaining: secs + nsecs / 10^9, with 0 <= nsecs < 10^9.  */
  secs = (long long) abstime->tv_sec - now.tv_sec;
  nsecs = abstime->tv_nsec - now.tv_nsec;
  if (nsecs < 0)
    {
      secs--;
      nsecs += 1000000000L;
    }
  if (secs < 0 || (secs == 0 && nsecs == 0))
    return ETIMEDOUT;

  /* Whole centiseconds, rounded up.  A wait of more than 10^7 seconds (115
     days) is cut to that, which keeps the deadline within the 2^31 cs that
     the scheduler's signed comparison allows.  */
  if (secs > 10000000)
    cs = 1000000000L;
  else
    cs = (long) secs * 100 + (nsecs + 9999999) / 10000000;

  *deadline = (clock_t) ((unsigned long) __ul_clock_os () + (unsigned long) cs);
  return 0;
}

/* Wait for a condition variable to be signalled, with a timeout */
int
pthread_cond_timedwait (pthread_cond_t *cond, pthread_mutex_t *mutex,
                        const struct timespec *abstime)
{
  pthread_t thread;
  clock_t timeout = 0;

  if (cond == NULL || mutex == NULL)
    return EINVAL;

  if (mutex->owner != __pthread_running_thread)
    return EINVAL;

  if (abstime != NULL)
    {
      /* An invalid deadline fails with nothing changed.  A deadline that
         has already passed still lets go of the mutex for a moment, as
         the old code and glibc do (2026, peer review): a caller polling
         with a deadline of "now" (SDL_CondWaitTimeout (c, m, 0), say)
         holds the mutex otherwise, and the thread that would change its
         condition never gets it.  */
      int err = cond_deadline (cond->clock_id, abstime, &timeout);
      if (err == ETIMEDOUT)
        {
          pthread_mutex_unlock (mutex);
          if (__ul_global.pthread_system_running)
            pthread_yield ();
          pthread_mutex_lock (mutex);
          return ETIMEDOUT;
        }
      if (err)
        return err;
    }
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* (Worked out before the hold is taken: it may make a SWI.)  */
  uint64_t mwc_deadline
    = abstime != NULL ? __ul_mwc_deadline_ticks (cond->clock_id, abstime) : 0;
#endif

  /* 2026 (peer review): with no other thread started, there is no one to
     signal and the scheduler doesn't run: return at once (a spurious
     wakeup, which POSIX allows; a caller's loop, or the deadline check
     above on its next call, ends the wait).  This used to put the thread
     on the wait list and return, leaving it there: the next wait linked
     it to itself.  A single-threaded program using semaphores (P5) does
     this.  */
  if (!__ul_global.pthread_system_running)
    {
      pthread_mutex_unlock (mutex);
      return pthread_mutex_lock (mutex);
    }

  __pthread_disable_ints ();

  /* This call will not return an error unless mutex is NULL, which we've
     already checked for */
  __pthread_lock_unlock (mutex,0);

  __pthread_running_thread->cond = cond;
  __pthread_running_thread->nextwait = NULL;

  if (abstime == NULL)
    {
      /* No timeout */
      __pthread_running_thread->state = STATE_COND_WAIT;
      __pthread_running_thread->condtimeout = 0;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
      __pthread_running_thread->mwc_deadline = 0;
#endif
    }
  else
    {
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
      /* P20: to the microsecond with MWC (the switcher, an aux thread's
	 FutexWait and core 0's sleep use it); condtimeout stays as the
	 backstop, a centisecond or so later.  */
      __pthread_running_thread->mwc_deadline = mwc_deadline;
#endif
      __pthread_running_thread->state = STATE_COND_TIMED_WAIT;
      __pthread_running_thread->condtimeout = timeout;
    }

  /* Add this thread to the linked list of threads that are waiting on
     this condition var */
  thread = cond->waiting;
  if (thread == NULL)
    {
      cond->waiting = __pthread_running_thread;
    }
  else
    {
      while (thread->nextwait != NULL)
        thread = thread->nextwait;

      thread->nextwait = __pthread_running_thread;
    }

  __pthread_enable_ints ();

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  __pthread_block ();	/* (P17: this thread may be on another core) */
#else
  pthread_yield ();
#endif
  /* pthread_yield won't return until either the condition var has been signalled, or a timeout occured */

  /* 2026: timed out only if the scheduler took this thread off the list
     for its deadline (it clears 'cond'); a thread signalled just before
     the deadline used to report ETIMEDOUT as well, losing the signal.  */
  if (abstime != NULL && __pthread_running_thread->cond == NULL)
    {
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
      /* 2026 (P51): never ETIMEDOUT before ABSTIME on the condition's own
	 clock.  With MWC the deadline is kept in the counter's ticks (P20),
	 and core 0's CLOCK_MONOTONIC (the HAL timer) and the counter can
	 differ by some parts per million: with MWC 0.38's quicker wakes a
	 50 ms wait on core 0 ended a microsecond early by the caller's
	 clock (mwcruntest timedms, 6 Dec).  A few microseconds short:
	 wait them out here.  More than 2 ms short (a clock change): report
	 a spurious wakeup (0), which POSIX allows, so the caller waits
	 again for the rest.  CLOCK_MONOTONIC only: core 0 reads
	 CLOCK_REALTIME to the centisecond, so a check against it would
	 hold a short wait back by up to 10 ms.  */
      for (int i = 0; cond->clock_id == CLOCK_MONOTONIC && i < 100000; i++)
	{
	  struct timespec n;
	  if (clock_gettime (cond->clock_id, &n) != 0)
	    break;
	  long long left = ((long long) abstime->tv_sec - n.tv_sec) * 1000000000LL
			   + (abstime->tv_nsec - n.tv_nsec);
	  if (left <= 0)
	    break;
	  if (left > 2000000)
	    return pthread_mutex_lock (mutex);
	}
#endif
      pthread_mutex_lock (mutex);
      return ETIMEDOUT;
    }

  return pthread_mutex_lock (mutex);
}

/* Signal the specified condition var */
int
pthread_cond_signal (pthread_cond_t *cond)
{
  pthread_t thread;

  if (cond == NULL)
    return EINVAL;

  __pthread_disable_ints ();

  /* Set the first thread waiting on the condition var to a runnable state */
  thread = cond->waiting;
  if (thread != NULL)
    {
#ifdef PTHREAD_DEBUG
      debug_printf ("-- pthread_cond_signal: Signalling thread %p, next waiting = %p\n", thread, thread->nextwait);
#endif
      cond->waiting = thread->nextwait;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
      __pthread_wake (thread);
#else
      thread->state = STATE_RUNNING;
#endif
    }
#ifdef PTHREAD_DEBUG
  else
    debug_printf ("No thread to signal\n");
#endif

  __pthread_enable_ints ();
  return 0;
}

/* Broadcast a signal to all threads waiting on this conition var */
int pthread_cond_broadcast(pthread_cond_t *cond)
{
  pthread_t thread;

  if (cond == NULL)
    return EINVAL;

  __pthread_disable_ints ();

  thread = cond->waiting;

  /* Set all threads waiting on the condition var to a runnable state */
  while (thread != NULL)
    {
      /* (P17: read the next first: once woken, a thread on another core
	 can't change its nextwait until it has the hold, which this
	 thread has; kept in this order anyway.)  */
      pthread_t next = thread->nextwait;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
      __pthread_wake (thread);
#else
      thread->state = STATE_RUNNING;
#endif
      thread = next;
    }

  cond->waiting = NULL;

  __pthread_enable_ints ();
  return 0;
}

