/* Thread creation.
   Written by Martin Piper and Alex Waugh.
   Copyright (c) 2002-2019 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

/*#define PTHREAD_DEBUG*/

#include <stdlib.h>
#include <internal/riscos-address.h>
#include <errno.h>
#include <pthread.h>
#include <malloc.h>

#include <internal/os.h>
#include <internal/unix.h>
#include <internal/swiparams.h>
#include <internal/mwc.h>
#include <internal/identity.h>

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

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
/* 2026 (P17): an aux thread (on another core under MWC).  0 made,
   EAGAIN, or -1: make an ordinary thread instead.  */
static int
create_aux (pthread_t *threadin, const pthread_attr_t *attr,
	    void * (*start_routine) (void *), void *arg)
{
  __ul_mwc_reap ();

  __pthread_disable_ints ();
  pthread_t thread = __pthread_new_node (NULL);
  if (thread != NULL)
    {
      /* MWC keeps an aux thread's registers (VFP included).  */
      free_unlocked (__ul_global.malloc_state, thread->saved_context);
      thread->saved_context = NULL;
    }
  __pthread_enable_ints ();
  if (thread == NULL)
    return EAGAIN;

  thread->stack_size = attr ? attr->stacksize : PTHREAD_DEFAULT_MAX_STACK_SIZE;
  thread->own_stack_guard = attr ? attr->guardsize : 0x1000;	/* (P100) */
  if (attr != NULL)
    thread->detachstate = attr->detachstate & PTHREAD_CREATE_DETACHED;
  thread->start_routine = start_routine;
  thread->arg = arg;
  thread->magic = PTHREAD_MAGIC;
  /* (P162) Set in MWC as it starts.  */
  thread->__param.sched_priority = __ul_sched_initial_priority (attr);

  int r = __ul_mwc_start_thread (thread);
  if (r != 0)
    {
      __pthread_disable_ints ();
      thread->magic = 0;
      free_unlocked (__ul_global.malloc_state, thread);
      __pthread_enable_ints ();
      return r;
    }
  *threadin = thread;
  return 0;
}
#endif

static int create_core0 (pthread_t *threadin, const pthread_attr_t *attr,
			 void * (*start_routine) (void *), void *arg,
			 int mwc);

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
  /* 2026 (P14, P17): a thread asked for MWC runs on another core.  One
     made from an aux thread always does (this core's set-up can't be done
     from there).  If MWC can't take it, from this core an ordinary thread
     is made instead.  */
  int mwc;
  if (__ul_mwc_on && __ul_mwc_thread () != NULL)
    {
      /* 2026 (P118, from OpenJDK, 12 Dec): an attribute asking for core 0
	 (pthread_attr_setmwc_np (attr, 0)) can't be honoured from here:
	 say so in UnixLib$MWCTrace (OpenJDK's Wimp thread, made from a
	 worker, ran as one and stalled in a forwarded Wimp_PollIdle).
	 What happens is unchanged.  */
      if (attr != NULL && __PTHREAD_ATTR_NO_MWC (attr->detachstate))
	{
	  extern volatile unsigned int __ul_mwc_core0_from_aux;
	  extern unsigned int __ul_mwc_core0_from_aux_fn;
	  __ul_mwc_core0_from_aux_fn = (unsigned int) start_routine;
	  __atomic_fetch_add (&__ul_mwc_core0_from_aux, 1, __ATOMIC_RELEASE);
	}
      return create_aux (threadin, attr, start_routine, arg);
    }
  mwc = __pthread_mwc_wanted (attr) && !__ul_mwc_parked ();
  if (mwc && __ul_mwc_activate ())
    {
      int r = create_aux (threadin, attr, start_routine, arg);
      if (r >= 0)
	return r;
    }
  /* Not on another core after all: no commit needed (P15).  */
  mwc = 0;
#else
  int mwc = 0;
#endif
  return create_core0 (threadin, attr, start_routine, arg, mwc);
}

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
int
__pthread_create_core0 (pthread_t *threadin, const pthread_attr_t *attr,
			void * (*start_routine) (void *), void *arg)
{
  if (! __ul_global.pthread_system_running)
    __ul_global.pthread_system_running = 1;
  return create_core0 (threadin, attr, start_routine, arg, 0);
}
#endif

static int
create_core0 (pthread_t *threadin, const pthread_attr_t *attr,
	      void * (*start_routine) (void *), void *arg, int mwc)
{
  struct ul_global *gbl = &__ul_global;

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
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* (P162) Recorded only: core 0 keeps the round robin.  */
  thread->__param.sched_priority = __ul_sched_initial_priority (attr);
#endif

#if __UNIXLIB_CHUNKED_STACK
  thread->stack_size = PTHREAD_STACK_MIN;
#else
  thread->stack_size = attr ? attr->stacksize : PTHREAD_DEFAULT_MAX_STACK_SIZE;
#endif

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P16): a thread for another core gets a stack that is mapped
     when it's made (mmap), so running out of memory gives EAGAIN here.
     If its guard page can't be made, an ordinary stack, committed below
     (P15).  */
  /* (P100) Or one in UnixLib's mmap area, if the program asks.  */
  int mmap_ok = __ul_own_stack (thread, attr ? attr->guardsize : 0x1000);
  if (mmap_ok < 0 && mwc)
    mmap_ok = __ul_mwc_new_stack (thread);
  if (mmap_ok < 0)
    thread->stack = __pthread_new_stack (thread);
#else
  thread->stack = __pthread_new_stack (thread);
#endif

  if (thread->saved_context == NULL
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
      || (thread->stack == NULL && thread->mmap_stack == NULL)
#else
      || thread->stack == NULL
#endif
      )
    {
#if __UNIXLIB_CHUNKED_STACK
      if (thread->stack != NULL)
        __free_stack_chain (thread->stack);
#else
      if (thread->stack != 0)
	_swix(ARMEABISupport_StackOp, _INR(0,1), ARMEABISUPPORT_STACKOP_FREE, thread->stack);
#  if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
      __ul_mwc_free_stack (thread);
#  endif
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
  thread->saved_context->ul_sumset = 0;	/* (P126) nothing saved yet */

  /* Initialise stack frame registers, ready for the first context switch.  */

  /* Set stack-pointer register.  */
  thread->saved_context->r[13] = __RA ((char *) thread->stack
				       + thread->stack_size);

#if __UNIXLIB_CHUNKED_STACK
  /* Set stack-limit register.  */
  thread->saved_context->r[10] = __RA ((char *) thread->stack
				       + 512
				       + sizeof (struct __stack_chunk));
  /* Set stack-pointer register.  */
  thread->saved_context->r[13] = __RA ((char *) thread->stack
				       + thread->stack_size);
#else
#  if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  if (thread->mmap_stack != NULL)
    /* 2026 (P16): the top of the mmap stack; it's all mapped already.  */
    thread->saved_context->r[13] = __RA ((char *) thread->mmap_stack
					  + thread->mmap_len);
  else
#  endif
  _swix(ARMEABISupport_StackOp, _INR(0,1)|_OUT(2),
				ARMEABISUPPORT_STACKOP_GET_BOUNDS,
				thread->stack,
				&thread->saved_context->r[13]);
#  if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P15): a thread for another core whose stack came from the
     ordinary allocator (P16's guard page couldn't be made) gets its whole
     stack mapped now, before anything can run it (MWC's rule: every page
     an aux thread touches must already be mapped).  */
  if (mwc && thread->mmap_stack == NULL)
    (void) __ul_commit_stack (thread->stack);
#  endif
#endif

  /* Set the frame pointer to zero.  During stack backtraces, a frame
     pointer of zero means that this is the top-level stack frame.  */
  thread->saved_context->r[11] = 0;

  thread->saved_context->r[0] = __RA (thread); /* set R0 */

  /* Set the program counter to point to the __pthread_create routine.
     The first context switch to the new thread will then automatically
     call the real startup function of the thread.  */
  thread->saved_context->r[15] = __RA (__pthread_create);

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
