/* Detach a thread.
   Written by Alex Waugh.
   Copyright (c) 2002, 2003, 2004, 2005, 2006, 2008 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <pthread.h>
#include <errno.h>
#include <stdlib.h>
#include <malloc.h>

#include <internal/unix.h>
#include <internal/mwc.h>

/* Detach a thread.  No thread should subsequently try to join with
   this thread.  */
int
pthread_detach (pthread_t thread)
{
  if (__pthread_invalid (thread))
    return EINVAL;

  __pthread_disable_ints ();

  thread->detachstate = PTHREAD_CREATE_DETACHED;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P17): an ended thread on another core is freed by the reaper.  */
  if (thread->mwc_aux)
    {
      __ul_mwc_detach (thread);
      __pthread_enable_ints ();
      return 0;
    }
#endif
  /* If the thread has already terminated then free any remaining storage */
  /* It will have already have been removed from the list of running threads */
  if (thread->state == STATE_UNALLOCED)
    {
      thread->magic = 0;
      free_unlocked (__ul_global.malloc_state, thread);
    }

  __pthread_enable_ints ();
  return 0;
}
