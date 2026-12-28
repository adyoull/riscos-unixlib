/* sched_get_priority_min (), sched_get_priority_max ()
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <errno.h>
#include <sched.h>

/* 2026: UnixLib's thread scheduler is a plain round robin that ignores
   priorities, so every policy has the single priority 0.  Programs that
   ask (OpenAL Soft, SDL-style thread code) get a valid, empty range
   instead of a link error.  */

static int
known_policy (int policy)
{
  return policy == SCHED_OTHER || policy == SCHED_FIFO
	 || policy == SCHED_RR || policy == SCHED_SPORADIC;
}

/* 2026 (P162): with MWC 1.17 (level 16), once the program has made a
   thread on a worker core, SCHED_OTHER has priorities -16 to 15 (0
   normal); threads on core 0 accept one but keep the round robin
   (pthread/schedparam.c).  Otherwise (no MWC, no worker cores, an older
   MWC, or a program that uses one core) the range is still 0 to 0.  */
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
#include <pthread.h>
#include <internal/mwc.h>
#define PRIO_ON(policy) ((policy) == SCHED_OTHER && __ul_mwc_prio_known ())
#else
#define PRIO_ON(policy) 0
#endif

/* (P163) SCHED_FIFO and SCHED_RR give Linux's 1..99 then, folded into
   MWC's bands by pthread_setschedparam.  */
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
#define RT_ON(policy) (((policy) == SCHED_FIFO || (policy) == SCHED_RR) \
		       && __ul_mwc_prio_known ())
#else
#define RT_ON(policy) 0
#endif

int
sched_get_priority_min (int policy)
{
  if (!known_policy (policy))
    return __set_errno (EINVAL);
  return PRIO_ON (policy) ? -16 : RT_ON (policy) ? 1 : 0;
}

int
sched_get_priority_max (int policy)
{
  if (!known_policy (policy))
    return __set_errno (EINVAL);
  return PRIO_ON (policy) ? 15 : RT_ON (policy) ? 99 : 0;
}
