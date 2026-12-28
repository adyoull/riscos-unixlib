/* pthread_testcancel
   Separate from cancel.c to avoid pulling in other cancel functions for a non
   threaded program.
   Written by Alex Waugh.
   Copyright (c) 2002-2008 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <pthread.h>

#include <internal/os.h>
#include <internal/unix.h>
#include <internal/mwc.h>

/* Introduce a cancellation point into the current thread.  */
void
pthread_testcancel (void)
{
#if !defined(__ARM_EABI__) || defined(__TARGET_SCL__)
  struct ul_global *gbl = &__ul_global;
#endif

  if (__pthread_running_thread->cancelpending
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
      && __pthread_held () == 0)	/* (P17: per thread) */
#else
      && gbl->pthread_callevery_rma->pthread_worksemaphore == 0)
#endif
    {
      if (__pthread_running_thread->cancelstate == PTHREAD_CANCEL_ENABLE
          && __pthread_running_thread->state == STATE_RUNNING)
        {
#ifdef PTHREAD_DEBUG
          __os_print("-- pthread_testcancel: thread cancelled\r\n");
#endif
          pthread_exit(PTHREAD_CANCELED);
        }
    }

#ifdef PTHREAD_DEBUG
  __os_print("-- pthread_testcancel: thread not cancelled\r\n");
#endif
}
