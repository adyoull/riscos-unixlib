/* Context switching/scheduling.
   Written by Martin Piper and Alex Waugh.
   Copyright (c) 2002-2010 UnixLib Developers.  */

/* 2026 (P17): this file sets __pthread_running_thread.  */
#define __UL_RAW_RUNNING_THREAD 1

#include <stdlib.h>
#include <errno.h>
#include <time.h>
#include <pthread.h>
#include <malloc.h>
#include <swis.h>

#include <internal/os.h>
#include <internal/unix.h>
#include <internal/swiparams.h>
#include <internal/mwc.h>

/* #define PTHREAD_DEBUG
#define PTHREAD_DEBUG_CONTEXT

#define DEBUG
#include <sys/debug.h> */

pthread_t __pthread_thread_list = NULL; /* Linked list of all threads */
pthread_t __pthread_running_thread = NULL; /* Currently running thread */

/* De-allocates an idle node from the list.  */
static void
__pthread_cleanup_idle (pthread_t node)
{
  struct ul_global *gbl = &__ul_global;
  if (node == NULL)
    return;

  if (node->state != STATE_IDLE)
    __pthread_fatal_error ("-- __pthread_cleanup_idle: Not an idle thread!");

#ifdef PTHREAD_DEBUG
  debug_printf ("-- __pthread_cleanup_idle: Marking as STATE_UNALLOCED idle thread node %08x from linked list\n", node);
#endif
  node->state = STATE_UNALLOCED;

  if (node->saved_context)
    {
#if !defined(__SOFTFP__) && defined(__VFP_FP__)
      int context = node->saved_context->vfpcontext;
      /* Paranoia - just in case the context is active */
      _swix(VFPSupport_DestroyContext, _INR(0, 1), context & ~1, 0);
      /* 2026 (P17): the main thread's (it called pthread_exit): exit,
	 from the thread that ends the program, mustn't switch back to it
	 (it used to, and failed over and over: found with MWC, where the
	 idle thread ends such a program).  */
      if ((context & ~1) == __pthread_main_vfpcontext ())
	__pthread_main_vfp_gone ();
      /* Free the memory if it wasn't stack allocated */
      if (!(context & 1))
        free_unlocked (gbl->malloc_state, (void *)context);
#endif
      free_unlocked (gbl->malloc_state, node->saved_context);
      node->saved_context = NULL;
    }

  if (node->stack)
    {
#if __UNIXLIB_CHUNKED_STACK
      __free_stack_chain (node->stack);
#else
      _swix(ARMEABISupport_StackOp, _INR(0,1), ARMEABISUPPORT_STACKOP_FREE, node->stack);
#endif
      node->stack = NULL;
    }
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P16): a thread for another core's mmap stack (only a SWI, so
     safe here in the scheduler).  */
  __ul_mwc_free_stack (node);
#endif

  /* Free the node if it is detached.  If it is not detached, then we
     cannot do anything until another thread joins with it.  */
  if (node->detachstate == PTHREAD_CREATE_DETACHED)
    {
      node->magic = 0; /* Invalidate magic number */
      free_unlocked (gbl->malloc_state, node);
    }
#ifdef PTHREAD_DEBUG
  debug_printf ("-- __pthread_cleanup_idle: complete\n");
#endif
}

/* Round robin scheduler.
   Occurs under a callback from the call_every interrupt.  */
void
__pthread_context_switch (void)
{
#ifdef PTHREAD_DEBUG_CONTEXT
  debug_printf ("-- __pthread_context_switch: __pthread_running_thread=%08x\n",
		__pthread_running_thread);
#endif

#if ! __UNIXLIB_ERRNO_THREADED
  /* For a thread-based 'errno' we don't need this.  */
  __pthread_running_thread->thread_errno = errno;
#endif

  /* 2026: every 64 switches (about 1.3 s), check that the Wimp filters
     are registered for the task we are now (pthread/ticker.c).  */
  {
    static unsigned int switches;

    if ((++switches & 63) == 0)
      __pthread_ticker_recheck ();
  }

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P41): not away from a thread running exit () that can go on
     (unix/unix.c); a wait still lets the others run.  */
  {
    pthread_t x = __ul_exit_thread;
    if (x != NULL && x == __pthread_running_thread
	&& x->state == STATE_RUNNING && !x->suspended)
      return;
  }
#endif

  pthread_t next = __pthread_running_thread->next;

  /* 2026 (P17): with threads on other cores, freeing idle threads and
     timing out condition waits change what they share (the heap,
     condition lists), so they need the big lock: taken only if it's free,
     and otherwise left for a later switch.  */
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  int locked = __ul_bkl_try_core0 ();
#else
  const int locked = 1;
#endif

  /* Loop around the list looking for a thread that is running.  */
  int iter = 0;
  do
    {
#ifdef PTHREAD_DEBUG_CONTEXT
      /* debug_printf ("__pthread_context_switch: Looking for non idle thread\n");*/
#endif
      if (next != NULL)
        {
          __pthread_running_thread = next;
        }
      else
        {
          if (iter++ > 1)
            __pthread_fatal_error ("-- __pthread_context_switch: Deadlocked (no runnable threads to schedule)");

          __pthread_running_thread = __pthread_thread_list;
        }

      next = __pthread_running_thread->next;

      /* Free up any idle threads that are found */
      if (!locked)
	;
      else if (next == NULL)
        {
          if (__pthread_thread_list->state == STATE_IDLE)
            {
              next = __pthread_thread_list;
              __pthread_thread_list = __pthread_thread_list->next;
              __pthread_cleanup_idle (next);
              next = __pthread_running_thread->next;
            }
        }
      else if (next->state == STATE_IDLE)
        {
          __pthread_running_thread->next = next->next;
          __pthread_cleanup_idle (next);
          next = __pthread_running_thread->next;
        }

      /* 2026 (P9, from riscos-unixlib-web W3): a suspended thread is
	 skipped.  This 'continue' goes to the loop's test, which used to look only
	 at the state, so a suspended thread (still STATE_RUNNING) was
	 scheduled anyway; the test now checks 'suspended' too.  */
      if (__pthread_running_thread->suspended)
	continue;
      /* 2026 (P21): a thread left out for a GPU wait (UpCall 6) runs again
	 by itself: like a timed wait, it's no deadlock.  */
      if (__pthread_running_thread->upcall_word != NULL)
	iter = 0;

      if (__pthread_running_thread->state == STATE_COND_TIMED_WAIT)
        {
          /* Check that the condition variable wait has not timed out */
          iter = 0; /* Prevent deadlock error ocurring if we are waiting */
          /* 2026: compared as a signed difference, so it still works
             when the centisecond clock wraps (it used to be clock () >
             condtimeout, wrong across the wrap and for deadlines past
             2^31 cs).  */
          if (locked
	      && ((int) ((unsigned long) clock ()
			 - (unsigned long) __pthread_running_thread->condtimeout) > 0
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
		  /* P20: a deadline to the microsecond, with MWC.  */
		  || __ul_mwc_timed_out (__pthread_running_thread)
#endif
		  ))
            {
              __pthread_running_thread->state = STATE_RUNNING;

              /* Remove this thread from the list of threads waiting on the
                 condition variable.  */
              if (__pthread_running_thread->cond->waiting == __pthread_running_thread)
		__pthread_running_thread->cond->waiting = __pthread_running_thread->nextwait;
              else
                {
                  pthread_t thread = __pthread_running_thread->cond->waiting;

                  while (thread->nextwait
			 && thread->nextwait != __pthread_running_thread)
                    thread = thread->nextwait;

                  if (thread->nextwait)
                    thread->nextwait = thread->nextwait->nextwait;
                }
              /* 2026: tells pthread_cond_timedwait it timed out (a signal
                 leaves cond set).  */
              __pthread_running_thread->cond = NULL;
            }
        }
#ifdef PTHREAD_DEBUG_CONTEXT
      debug_printf ("-- __pthread_context_switch: thread=%08x, state=%d\n",
		    __pthread_running_thread, __pthread_running_thread->state);
#endif

    }
  while (__pthread_running_thread->state < STATE_RUNNING
	 || __pthread_running_thread->suspended
	 || __ul_upcall6_waiting (__pthread_running_thread));

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  if (locked)
    __ul_bkl_untry_core0 ();
#endif

#if ! __UNIXLIB_ERRNO_THREADED
  /* For a thread-based 'errno' we don't need this.  */
  errno = __pthread_running_thread->thread_errno;
#endif

  if (__pthread_running_thread->cancelpending
      && __pthread_running_thread->cancelstate == PTHREAD_CANCEL_ENABLE
      && __pthread_running_thread->canceltype == PTHREAD_CANCEL_ASYNCHRONOUS)
    {
      /* Asynchronously cancel the thread.  */
      __pthread_running_thread->saved_context->r[15] = (int)pthread_testcancel;
    }

#ifdef PTHREAD_DEBUG_CONTEXT
  debug_printf ("-- __pthread_context_switch: New __pthread_running_thread=%08x\n",
		__pthread_running_thread);
#endif
}

