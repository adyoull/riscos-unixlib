/* __sigsetjmp_helper (), __siglongjmp_helper ()
 * Copyright (c) 2000-2008 UnixLib Developers
 * Copyright (c) 2026 Andrew Youll.
 */

#include <setjmp.h>

#include <internal/sigstate.h>
#include <internal/unix.h>
#include <pthread.h>
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
#  include <internal/mwc.h>
#endif

/* 2026 (P92, review): on a thread on another core (MWC), the mask saved
   and restored is the thread's own (pthread_sigmask), and the process's
   signal state (core 0's: its mask, whether a handler is running there)
   is left alone; a siglongjmp out of a fault handler there (P92) mustn't
   put back core 0's state as it was some time ago.  */
static int
on_aux (void)
{
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  return __ul_mwc_on && __ul_mwc_aux_self ();
#else
  return 0;
#endif
}

void __sigsetjmp_helper (sigjmp_buf state, int savesigs)
{
  PTHREAD_UNSAFE

  if (savesigs && on_aux ())
    {
      state->__mask_was_saved = 2;
      state->saved_mask = __pthread_running_thread->blocked;
    }
  else if (savesigs)
    {
      state->__mask_was_saved = 1;
      state->saved_mask = __u->sigstate.blocked;
      state->saved_currently_handling = __u->sigstate.currently_handling;
    }
  else
    state->__mask_was_saved = 0;
}

void __siglongjmp_helper (const sigjmp_buf state, int value)
{
  PTHREAD_UNSAFE

  value = value;

  if (state->__mask_was_saved == 2)
    __pthread_running_thread->blocked = state->saved_mask;
  else if (state->__mask_was_saved)
    {
      __u->sigstate.blocked = state->saved_mask;
      __u->sigstate.currently_handling = state->saved_currently_handling;
      /* Cause delivery of some pending signals.  */
      __unixlib_raise_signal (0, 0);
    }
}
