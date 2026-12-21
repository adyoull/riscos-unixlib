/* Control thread scheduling parameters.
   Copyright (c) 2005, 2006 UnixLib Developers.  */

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
  int prio;
  if (__ul_mwc_priority (thread, 0, &prio) == 0)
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
	p = self->__param.sched_priority;
    }
  return p < -16 ? -16 : p > 15 ? 15 : p;
}
#endif
