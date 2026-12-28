/* __errno_location () and the identity helper (2026, P13).
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <errno.h>
#include <pthread.h>

#include <internal/identity.h>

#undef errno

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
/* Which register MWC puts a thread's __pthread_thread pointer in
   (MWC_Info r6: 0 TPIDRURO, 1 TPIDRURW), or -1 when no thread runs on
   another core.  Until MWC is found it stays -1, and nothing reads either
   register: under RISC OS on Linux, Linux keeps its own pointer in
   TPIDRURO.  Must be set (with a barrier) before any thread runs on
   another core.  */
int __ul_mwc_tpreg = -1;

/* The calling thread's pthread_t: from MWC's register on another core,
   or __pthread_running_thread on the program's own core (where the
   register reads 0).  */
pthread_t
__ul_self (void)
{
  pthread_t t = __ul_mwc_thread ();
  return t ? t : __pthread_running_thread;
}
#endif

/* Where errno is for the calling thread: the global errno on the
   program's own core (the switcher saves and restores it per thread), a
   thread's own thread_errno on another core.  */
int *
__errno_location (void)
{
#if __UNIXLIB_ERRNO_THREADED
  return &__ul_self_or_running ()->thread_errno;
#else
#  if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  pthread_t t = __ul_mwc_thread ();
  if (t)
    return &t->thread_errno;
#  endif
  return &errno;
#endif
}
