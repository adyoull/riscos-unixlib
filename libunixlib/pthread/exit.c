/* Terminate the calling thread.
   Written by Martin Piper and Alex Waugh.
   Copyright (c) 2002, 2003, 2004, 2005, 2006, 2007, 2008 UnixLib Developers.  */

#include <stdlib.h>
#include <errno.h>
#include <pthread.h>

#include <internal/os.h>
#include <internal/unix.h>
#include <internal/mwc.h>

#ifdef PTHREAD_DEBUG
#  define DEBUG
#  include <sys/debug.h>
#endif

/* Exit from the current thread, or exit the entire program if there
   is only a single thread.  */
void
pthread_exit (void *status)
{
  pthread_t thread;
  struct ul_global *gbl = &__ul_global;

  /* If we aren't running the thread system then just exit */
  if (! gbl->pthread_system_running)
    exit ((int)status);

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P17): a thread on another core ends there (MWC_ThreadExit).  */
  if (__pthread_running_thread->mwc_aux)
    __ul_mwc_pthread_exit (__pthread_running_thread, status);
#endif

  __pthread_disable_ints ();

#ifdef PTHREAD_DEBUG
  debug_printf ("-- pthread_exit(%d): called from thread %08x\n",
		status, __pthread_running_thread);
#endif

  __pthread_running_thread->state = STATE_CLEANUP;
  __pthread_enable_ints ();

  /* Call thread specific destructors/cleanup handlers.
     Context switching may take place whilst these are running.  */
  __pthread_cleanup_callhandlers ();
  __pthread_key_calldestructors ();

  __pthread_disable_ints ();

  /* Save return value */
  __pthread_running_thread->ret = status;

  /* Sort out the joined thread */
  if (__pthread_running_thread->joined)
    {
      thread = __pthread_running_thread->joined;
      thread->ret = status;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
      __pthread_wake (thread);	/* (P17: it may be on another core) */
#else
      thread->state = STATE_RUNNING;
#endif
      __pthread_running_thread->joined = NULL;

      /* We have joined, so treat the thread as detached.  */
      __pthread_running_thread->detachstate = PTHREAD_CREATE_DETACHED;
    }

  thread = __pthread_running_thread;

  /* We have to re-enable interrupts because during pthread_exit we
     potentially can call 'free' to tear-down any memory chunks allocated
     with 'alloca'.  */
  __pthread_enable_ints ();
  __pthread_exit ();
  __pthread_disable_ints ();

#ifdef PTHREAD_DEBUG
  debug_printf ("-- pthread_exit: thread %08x now exit idle\n", thread);
#endif

  gbl->pthread_num_running_threads--;

  if (gbl->pthread_num_running_threads <= 1
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
      /* (P17: the idle thread must keep running while MWC is in use.)  */
      && !__ul_mwc_on
#endif
      )
    {
#ifdef PTHREAD_DEBUG
      debug_printf ("-- pthread_exit: Last or penultimate thread exited, stopping interrupts\n");
#endif
      /* There is no need for the ticker if there is only one thread left.  */
      __pthread_stop_ticker ();
    }
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P132): UnixLib$TickerSolo: nor while one core-0 thread is left
     with threads on other cores.  */
  else if (__ul_mwc_on)
    {
      extern void __pthread_ticker_solo_check (pthread_t);
      __pthread_ticker_solo_check (__pthread_running_thread);
    }
#endif

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P17): the main thread leaving while threads on other cores run
     on: it waits (still on its own stack) and ends the program once they
     have all ended.  The program has to end on the main thread's stack:
     on another thread's, SharedUnixLibrary's exit frees that stack under
     it (found on the Pi with the idle thread ending the program).  */
  if (gbl->pthread_num_running_threads > 0 && __ul_mwc_on
      && __pthread_is_main_thread (thread))
    {
      __pthread_enable_ints ();
      __ul_mwc_main_waits ();	/* doesn't return */
    }
#endif

  if (gbl->pthread_num_running_threads > 0)
    {
      /* Not the last thread */
      thread->state = STATE_IDLE;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
      /* A pthread_join that came after the 'joined' check above, while
	 __pthread_exit ran with interrupts on (state still STATE_CLEANUP),
	 set 'joined' and blocked, and nothing would wake it: it hung for
	 ever (with MWC, as re-taking the hold can wait for another core
	 and let core 0 switch to the joiner in that window).  STATE_IDLE
	 is set in the same held section as this check, so a later join
	 sees it and returns at once.  */
      if (thread->joined)
	{
	  pthread_t joiner = thread->joined;
	  joiner->ret = thread->ret;
	  thread->joined = NULL;
	  thread->detachstate = PTHREAD_CREATE_DETACHED;
	  __pthread_wake (joiner);
	}
#endif
      __pthread_enable_ints ();

      while (1)
        {
          /* The context switcher will deallocate all storage for
	     this thread when it notices it is idle.  */
          thread->state = STATE_IDLE;
          pthread_yield ();
        }
    }

#ifdef PTHREAD_DEBUG
  debug_printf ("-- pthread_exit: Last thread exited, calling exit()\n");
#endif

  exit ((int)status);
}
