/* Thread creation.
   Written by Martin Piper and Alex Waugh.
   Copyright (c) 2002-2019 UnixLib Developers.  */

/*#define PTHREAD_DEBUG*/

#include <stdlib.h>
#include <errno.h>
#include <pthread.h>
#include <malloc.h>

#include <internal/os.h>
#include <internal/unix.h>
#include <internal/swiparams.h>
#include <internal/mwc.h>

#ifdef PTHREAD_DEBUG
#define DEBUG
#include <sys/debug.h>
#endif

/* 2026 (P12): GCC's emulated TLS (libgcc emutls.o, behind every __thread
   and C++ thread_local variable) treats a program as threaded when
   pthread_cancel is linked into it (a weak reference).  In a static
   link, a program that never called pthread_cancel didn't get it, so
   emutls kept one copy of each such variable for all threads.  A program
   that creates threads now always has pthread_cancel, and with it the
   other functions emutls needs (see pthread/cancel.c).  */
void *const __pthread_cancel_for_emutls __attribute__ ((used))
  = (void *) pthread_cancel;

/* __pthread_create is the first thing called when a new thread
   is switched to.  */
static void
__pthread_create (pthread_t thread)
{
#ifdef PTHREAD_DEBUG
  debug_printf ("-- __pthread_create: About to start thread %d\n", thread);
#endif

  /* Go into the thread properly.  */
  void *ret = (*thread->start_routine) (thread->arg);

#ifdef PTHREAD_DEBUG
  debug_printf ("-- __pthread_create: Thread %d has returned\n", thread);
#endif

  /* A thread returning from its main function is an implicit call
     to pthread_exit().  */
  pthread_exit (ret);  /* This never returns */
}

int
pthread_create (pthread_t *threadin, const pthread_attr_t *attr,
		void * (*start_routine) (void *), void *arg)
{
  if (threadin == NULL || start_routine == NULL)
    return EINVAL;

  /* If the pthread subsystem wasn't running before, set the flag to
     indicate that it should be now.  */
  struct ul_global *gbl = &__ul_global;
  if (! gbl->pthread_system_running)
    gbl->pthread_system_running = 1;

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P14): whether this thread would run on another core (MWC).
     So far only its stack is prepared for that (P15, below): every
     thread still runs on this core.  Gate 5 hands such threads to MWC.  */
  int mwc = __pthread_mwc_wanted (attr);
#endif

  __pthread_disable_ints ();

#ifdef PTHREAD_DEBUG
  debug_printf ("-- pthread_create: Starting new thread\n");
#endif

  /* Allocate memory for a new thread, without adding the thread to
     any lists.  */
  pthread_t thread = __pthread_new_node (NULL);
  if (thread == NULL)
    {
      __pthread_enable_ints ();
      return EAGAIN;
    }

#if __UNIXLIB_CHUNKED_STACK
  thread->stack_size = PTHREAD_STACK_MIN;
#else
  thread->stack_size = attr ? attr->stacksize : PTHREAD_DEFAULT_MAX_STACK_SIZE;
#endif

  thread->stack = __pthread_new_stack (thread);

  if (thread->saved_context == NULL || thread->stack == NULL)
    {
#if __UNIXLIB_CHUNKED_STACK
      if (thread->stack != NULL)
        __free_stack_chain (thread->stack);
#else
      if (thread->stack != 0)
	_swix(ARMEABISupport_StackOp, _INR(0,1), ARMEABISUPPORT_STACKOP_FREE, thread->stack);
#endif

      if (thread->saved_context != NULL)
	free_unlocked (gbl->malloc_state, thread->saved_context);

      free_unlocked (gbl->malloc_state, thread);

#ifdef PTHREAD_DEBUG
      debug_printf ("-- pthread_create: Cannot start any more threads at the moment (no memory)\n");
#endif
      __pthread_enable_ints ();
      return EAGAIN;
    }

  if (attr != NULL)
    thread->detachstate = attr->detachstate & PTHREAD_CREATE_DETACHED;

  __pthread_init_save_area (thread->saved_context);

  /* Initialise stack frame registers, ready for the first context switch.  */

  /* Set stack-pointer register.  */
  thread->saved_context->r[13] = (int)((char *)thread->stack
				       + thread->stack_size);

#if __UNIXLIB_CHUNKED_STACK
  /* Set stack-limit register.  */
  thread->saved_context->r[10] = (int)((char *)thread->stack
				       + 512
				       + sizeof (struct __stack_chunk));
  /* Set stack-pointer register.  */
  thread->saved_context->r[13] = (int)((char *)thread->stack
				       + thread->stack_size);
#else
  _swix(ARMEABISupport_StackOp, _INR(0,1)|_OUT(2),
				ARMEABISUPPORT_STACKOP_GET_BOUNDS,
				thread->stack,
				&thread->saved_context->r[13]);
#  if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P15): a thread for another core gets its whole stack mapped
     now, before anything can run it (MWC's rule: every page an aux
     thread touches must already be mapped).  */
  if (mwc)
    (void) __ul_commit_stack (thread->stack);
#  endif
#endif

  /* Set the frame pointer to zero.  During stack backtraces, a frame
     pointer of zero means that this is the top-level stack frame.  */
  thread->saved_context->r[11] = 0;

  thread->saved_context->r[0] = (int)thread; /* set R0 */

  /* Set the program counter to point to the __pthread_create routine.
     The first context switch to the new thread will then automatically
     call the real startup function of the thread.  */
  thread->saved_context->r[15] = (int)__pthread_create;

  /* Set the program status register to USR32 mode and interrupts enabled.  */
  thread->saved_context->spsr = 0x00000010;

  thread->start_routine = start_routine;
  thread->arg = arg;

  thread->magic = PTHREAD_MAGIC;

  /* Thread structure is now initialised, insert it at the start of the
     process queue.  */
  thread->next = __pthread_thread_list;
  __pthread_thread_list = thread;

  *threadin = thread;

  gbl->pthread_num_running_threads ++;
#ifdef PTHREAD_DEBUG
  debug_printf ("-- pthread_create: running threads=%d (at %08x)\n",
		gbl->pthread_num_running_threads,
		&gbl->pthread_num_running_threads);
#endif
  __pthread_start_ticker ();
  __pthread_enable_ints ();

  return 0;
}
