/* Control thread scheduling parameters.
   Copyright (c) 2005, 2006 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
#include <internal/mwc.h>
#endif

/* Set scheduling parameter.
   2026: the policy test used || and so rejected every policy with EINVAL.
   UnixLib's scheduler is a round robin without priorities: SCHED_OTHER
   with priority 0 is accepted (and recorded), the real-time policies are
   refused with ENOTSUP as POSIX allows, and anything else is EINVAL.  */
int pthread_setschedparam (pthread_t thread, int policy,
			   const struct sched_param *param)
{
  if (thread == NULL || param == NULL)
    return EINVAL;

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P163, from Multicore, 21 Dec): with MWC priorities, Linux
     ports' real-time requests (audio, media clocks) are accepted rather
     than refused: SCHED_FIFO/SCHED_RR 1..99 is folded into MWC's bands,
     1..49 to +4 and 50..99 to +8, and the thread stays an ordinary MWC
     thread.  pthread_getschedparam gives back what was asked.  On core 0
     it's recorded, with no effect.  Without MWC priorities, ENOTSUP as
     before.  */
  if ((policy == SCHED_FIFO || policy == SCHED_RR)
      && __ul_mwc_prio_known ())
    {
      if (param->sched_priority < 1 || param->sched_priority > 99)
	return EINVAL;
      int lvl = __ul_sched_band (param->sched_priority);
      int r = __ul_mwc_priority (thread, 1, &lvl);
      if (r > 0)
	return r;
      thread->__policy = policy;
      thread->__param = *param;
      return 0;
    }
#endif
  if (policy == SCHED_FIFO || policy == SCHED_RR || policy == SCHED_SPORADIC)
    return ENOTSUP;
  if (policy != SCHED_OTHER
      || param->sched_priority < sched_get_priority_min (policy)
      || param->sched_priority > sched_get_priority_max (policy))
    return EINVAL;

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P162): a thread on a worker core gets the priority in MWC
     (level 16); on core 0 it's only recorded (the range above is 0 to 0
     unless MWC has priorities).  */
  int prio = param->sched_priority;
  int r = __ul_mwc_priority (thread, 1, &prio);
  if (r > 0)
    return r;
#endif

  thread->__policy = policy;
  thread->__param = *param;
  return 0;
}

/* Get scheduling parameter. */
int pthread_getschedparam (pthread_t thread,
			   int *policy,
			   struct sched_param *param)
{
  if (thread == NULL || policy == NULL || param == NULL)
    return EINVAL;

  *policy = thread->__policy;
  *param = thread->__param;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P162): a worker thread's priority as MWC has it now (!Cores can
     change it).  */
  /* (P163) A real-time request gives back what was asked.  */
  int prio;
  if (thread->__policy == SCHED_OTHER
      && __ul_mwc_priority (thread, 0, &prio) == 0)
    param->sched_priority = prio;
#endif
  return 0;
}

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
/* 2026 (P162): a new thread's priority.  pthread_attr_t has no room for
   the inherit-scheduling choice (its layout is public), so a non-zero
   priority in ATTR counts as asked for (PTHREAD_EXPLICIT_SCHED), and
   otherwise the creator's recorded one is inherited (the default,
   PTHREAD_INHERIT_SCHED; MWC doesn't inherit).  0 when there are no
   priorities, or the program doesn't use MWC yet (a thread on core 0
   would get no effect from one anyway).  */
int
__ul_sched_initial_priority (const pthread_attr_t *attr)
{
  if (!__ul_mwc_prio_known ())
    return 0;
  int p = attr != NULL ? attr->param.sched_priority : 0;
  if (p == 0)
    {
      pthread_t self = pthread_self ();
      if (self != NULL)
	{
	  p = self->__param.sched_priority;
	  /* (P163) A real-time creator's band, not its 1..99.  */
	  if (p != 0 && (self->__policy == SCHED_FIFO
			 || self->__policy == SCHED_RR))
	    return __ul_sched_band (p);
	}
    }
  /* (P163) Above 15 can only be a real-time value (an attribute has no
     room for the policy): folded as SCHED_FIFO/SCHED_RR are.  */
  return p < -16 ? -16 : p > 15 ? __ul_sched_band (p) : p;
}

/* (P163) MWC's level for a SCHED_FIFO/SCHED_RR priority (1..99): 1..49
   interactive, +4; 50..99 real time, +8 (Multicore's bands, as !Cores
   0.6's menu).  Wide bands, because MWC's priority is strict.  */
int
__ul_sched_band (int rt)
{
  return rt >= 50 ? 8 : 4;
}

/* (P163) MWC's level for a nice value (-20..19), for setpriority and
   nice on a thread on a worker core: -20 +8; -19..-10 +4; -9..-1 +2; 0
   0; 1..10 -4; 11..19 -8.  */
int
__ul_sched_nice_band (int n)
{
  return n <= -20 ? 8 : n <= -10 ? 4 : n < 0 ? 2 : n == 0 ? 0
	 : n <= 10 ? -4 : -8;
}
#endif
