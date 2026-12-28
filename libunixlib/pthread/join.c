/* Wait for the termination of another thread.
   Written by Martin Piper and Alex Waugh.
   Copyright (c) 2002, 2003, 2004, 2005, 2006, 2008 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <pthread.h>
#include <stdlib.h>
#include <errno.h>
#include <malloc.h>

#include <internal/os.h>
#include <internal/unix.h>
#include <internal/mwc.h>

/* Wait for the specified thread to finish, and read its exit value.  */
int
pthread_join (pthread_t tojoin, void **status)
{
  pthread_t thread;

  if (tojoin == __pthread_running_thread)
    {
#ifdef PTHREAD_DEBUG
      __os_print ("-- pthread_join: Target thread is the same as calling thread\r\n");
#endif
      return EDEADLK;
    }

  __pthread_disable_ints ();

  /* 2026: in a fork child the parent's other threads don't exist
     (sys/vfork.c); one that had already finished can still be joined, as
     before (that only reads its result).  */
  if (__pthread_invalid (tojoin)
      || (tojoin->fork_gone && tojoin->state != STATE_IDLE
	  && tojoin->state != STATE_UNALLOCED))
    {
#ifdef PTHREAD_DEBUG
      __os_print ("-- pthread_join: Target thread does not exist\r\n");
#endif
      __pthread_enable_ints ();
      return ESRCH;
    }


  thread = __pthread_running_thread;

  if (tojoin->joined != NULL || tojoin->detachstate == PTHREAD_CREATE_DETACHED)
    {
#ifdef PTHREAD_DEBUG
      __os_print ("-- pthread_join: Target thread is already joined or detached\r\n");
#endif
      __pthread_enable_ints ();
      return EINVAL;
    }

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P17): a thread on another core: wait for MWC's state word.  */
  if (tojoin->mwc_aux)
    {
      tojoin->joined = thread;
      __pthread_enable_ints ();
      return __ul_mwc_join (tojoin, status);
    }

  /* 2026 (P178): the main thread, which called pthread_exit and now waits
     for the threads on other cores to end the program (exit.c): it is
     over, but its state never says so, and a join waited for ever.  */
  if (tojoin->mwc_exited)
    {
      if (status != NULL)
	*status = tojoin->ret;
      tojoin->detachstate = PTHREAD_CREATE_DETACHED;
      __pthread_enable_ints ();
      return 0;
    }
#endif

  switch (tojoin->state)
    {
      case STATE_UNALLOCED:
#ifdef PTHREAD_DEBUG
        __os_print ("-- pthread_join: Joining with unalloced thread\r\n");
#endif
        if (status != NULL)
          *status = tojoin->ret;

        tojoin->magic = 0;
	free_unlocked (__ul_global.malloc_state, tojoin);
        __pthread_enable_ints ();
        break;

      case STATE_IDLE:
#ifdef PTHREAD_DEBUG
        __os_print ("-- pthread_join: Joining with idle thread\r\n");
#endif
        if (status != NULL)
          *status = tojoin->ret;

	/* 2026 (P178): joined, so the switcher can free its node when it
	   takes it off the list; it kept it for a join, for ever.  */
	tojoin->detachstate = PTHREAD_CREATE_DETACHED;
        __pthread_enable_ints ();
        break;

      default:
#ifdef PTHREAD_DEBUG
        __os_print ("-- pthread_join: Suspending thread\r\n");
#endif
        /* Suspend the running thread and mark it as joined to another */
        thread->state = STATE_JOIN;
        /* Join the thread */
        tojoin->joined = thread;

        __pthread_enable_ints ();

	/* Will not return until the other thread has exited.  */
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
        __pthread_block ();	/* (P17: this thread may be on another core) */
#else
        pthread_yield ();
#endif

        if (status != NULL)
          *status = __pthread_running_thread->ret;
    }

  return 0;
}
