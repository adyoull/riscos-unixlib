/* 2026 (P13): which thread is running, for threads that may run on
   another core (MWC).  Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#ifndef __INTERNAL_IDENTITY_H
#define __INTERNAL_IDENTITY_H

#include <pthread.h>

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
/* stdlib/errno.c */
extern int __ul_mwc_tpreg;
extern pthread_t __ul_self (void);

/* The thread pointer MWC set for a thread on another core, or NULL for
   a thread on the program's own core (the register reads 0 there) or
   when there's no MWC (the register isn't read at all).  */
static inline pthread_t
__ul_mwc_thread (void)
{
  int reg = __ul_mwc_tpreg;
  pthread_t t;

  if (reg < 0)
    return NULL;
  if (reg == 0)
    __asm__ volatile ("mrc p15, 0, %0, c13, c0, 3" : "=r" (t));	/* TPIDRURO */
  else
    __asm__ volatile ("mrc p15, 0, %0, c13, c0, 2" : "=r" (t));	/* TPIDRURW */
  return t;
}
#  define __ul_self_or_running() __ul_self ()
#else
#  define __ul_self() __pthread_running_thread
#  define __ul_self_or_running() __pthread_running_thread
#endif

#endif
