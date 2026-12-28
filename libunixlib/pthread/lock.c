/* Common routines shared by the mutex, rwlock and cond functions.
   Written by Alex Waugh.
   Copyright (c) 2002, 2003, 2004, 2005, 2006, 2008 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

/* #define PTHREAD_DEBUG */

#include <pthread.h>
#include <errno.h>
#include <limits.h>

#include <internal/os.h>
#include <internal/unix.h>
#include <internal/mwc.h>
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
#  include <internal/identity.h>
#endif

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
/* 2026 (P74): a mutex's owner is taken only by an atomic compare-and-
   swap (__pthread_mutex_try_take), here as in pthread/mutex.c's fast
   path, which takes a free mutex without the hold; and given up by an
   atomic store.  Read and write locks are unchanged: all of their work
   is done with the hold taken.  */
#  define MUTEX_FREE_TAKE(m, type) \
  ((type) == LOCK_MUTEX ? __pthread_mutex_try_take (m) : (m)->owner == NULL)
#else
#  define MUTEX_FREE_TAKE(m, type) ((m)->owner == NULL)
#endif

/* (P177) How many times this thread holds switching off.  */
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
#  define SWITCHING_HELD() __pthread_held ()
#else
#  define SWITCHING_HELD() \
  (__ul_global.pthread_callevery_rma->pthread_worksemaphore)
#endif

/* Mark a mutex/rwlock as owned by the current thread */
static void
__pthread_lock_acquire (pthread_mutex_t *mutex, const enum __pthread_locktype type)
{
  mutex->owner = __pthread_running_thread; /* There might be more than one owner for a read lock, but it doesn't matter */
  mutex->count++;
  mutex->type = type;
#ifdef PTHREAD_DEBUG
  debug_printf ("-- __pthread_lock_acquire: Incrementing %p to %u for %p\n", mutex, mutex->count, __pthread_running_thread);
#endif
}

/* Block till a mutex is available, for CALLER (its address, for
   __pthread_lock_fatal's message) */
/* Ints should already be disabled on entry to this function */
static void
__pthread_lock_block (pthread_mutex_t *mutex, const enum __pthread_locktype type,
		      const void *caller)
{
  pthread_t list = mutex->waiting;
  int wait;

  __pthread_running_thread->mutex = mutex;
  __pthread_running_thread->mutextype = type;
  __pthread_running_thread->nextwait = NULL;

  /* Add this thread to the end of the list of threads waiting on the mutex */
  if (list == NULL)
    mutex->waiting = __pthread_running_thread;
  else
    {
      while (list->nextwait != NULL)
        list = list->nextwait;

      list->nextwait = __pthread_running_thread;
    }

  do
    {
      __pthread_running_thread->state = STATE_MUTEX_WAIT;

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
      /* (P74) This thread is on the list: read the owner once more
	 before sleeping, after a full barrier.  The fast unlock clears
	 the owner and then reads the list, also after one, so either it
	 sees this thread and wakes it, or this thread sees the mutex
	 free and takes it here.  */
      if (type == LOCK_MUTEX)
	{
	  __atomic_thread_fence (__ATOMIC_SEQ_CST);
	  if (__pthread_mutex_try_take (mutex))
	    {
	      __pthread_running_thread->state = STATE_RUNNING;
	      break;
	    }
	}
#endif

#ifdef PTHREAD_DEBUG
      debug_printf ("-- __pthread_lock_block: Unavailable, yielding %p from %p\n", mutex, __pthread_running_thread);
#endif
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
      /* (P177) The caller holds switching off as well (one level is this
	 function's caller's), on core 0: the owner can never run to let go,
	 and the yield below is fatal.  Say what it is.  */
      if (__ul_global.pthread_system_running && __pthread_held () > 1
	  && __ul_mwc_thread () == NULL)
	__pthread_lock_fatal (mutex, caller);
#endif
      __pthread_enable_ints ();
      /* Yield until the mutex becomes available */
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
      __pthread_block ();	/* (P17: this thread may be on another core) */
#else
      pthread_yield ();
#endif
      __pthread_disable_ints ();

      if (MUTEX_FREE_TAKE (mutex, type))
        wait = 0; /* Lock is now available for us */
      else
        {
          if (type == LOCK_READ && mutex->type == LOCK_READ)
            wait = 0; /* Many read locks can be held at once, by different threads */
          else
            wait = 1; /* Lock is still not available */
        }
    }
  while (wait);

#ifdef PTHREAD_DEBUG
  debug_printf ("-- __pthread_lock_block: Acquired %p for %p\n",mutex,__pthread_running_thread);
#endif

  /* Remove the current thread from the list of threads waiting on the mutex */
  if (mutex->waiting == __pthread_running_thread)
    mutex->waiting = mutex->waiting->nextwait;
  else
    {
      for (list = mutex->waiting;
	   list != NULL && list->nextwait != __pthread_running_thread;
	   list = list->nextwait)
	/* */;

      if (list == NULL)
        __pthread_fatal_error ("-- __pthread_lock_block: Mutex does not have a thread waiting on it, but it should have");

      list->nextwait = __pthread_running_thread->nextwait;
    }

  __pthread_lock_acquire (mutex, type);

  __pthread_running_thread->mutex = NULL;
  __pthread_running_thread->nextwait = NULL;
}

/* 2026 (P176, from riscos-mesa): a mutex or rwlock in calloced or static
   memory that nobody initialised.  POSIX doesn't allow it, but with glibc
   it works, so programs have such locks without knowing; EINVAL, which
   hardly any of them looks at, left them with no lock at all.  All zeros
   is made what the static initialiser gives.  Only looked at when the type
   is wrong, so good locks pay nothing.

   Two threads may get here at once: the hold lets one of them change the
   lock, and the other then finds the type right.  The type is written
   last, as the fast paths read it without the hold.

   A destroyed lock isn't all zeros (its attr.type is set), so using one
   is still EINVAL.  */
int
__pthread_lock_from_zeros (pthread_mutex_t *lock,
			   const enum __pthread_locktype type)
{
  int ok;

  __pthread_disable_ints ();
  if (lock->type == LOCK_INVALID && lock->count == 0 && lock->owner == NULL
      && lock->waiting == NULL && lock->attr.pshared == 0
      && lock->attr.type == 0 && lock->attr.clock_id == 0)
    {
      lock->attr.type = PTHREAD_MUTEX_DEFAULT;
      __atomic_store_n (&lock->type, type, __ATOMIC_RELEASE);
    }
  ok = lock->type == type || (type == LOCK_READ && lock->type == LOCK_WRITE);
  __pthread_enable_ints ();
  return ok;
}

/* Main routine for locking a mutex/rwlock */
int
__pthread_lock_lock (pthread_mutex_t *mutex, const enum __pthread_locktype type, const int trylock)
{
  /* (pthread_mutex_lock and the rest jump here last, so this is the
     program's own call.)  */
  const void *const caller = __builtin_return_address (0);

  __pthread_disable_ints ();

#ifdef PTHREAD_DEBUG
  debug_printf ("-- __pthread_lock_lock: %p type %d for %p\n", mutex, type, __pthread_running_thread);
#endif

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P25): held by a thread on another core that MWC_TaskExit has
     killed (the program is exiting): it never lets go, so take it over
     rather than wait for ever (a stdio stream's lock, say, during the
     last steps of the exit).  */
  if (mutex->owner != NULL && mutex->owner != __pthread_running_thread
      && __ul_mwc_owner_gone (mutex->owner))
    {
      mutex->owner = NULL;
      mutex->count = 0;
    }
#endif

  if (MUTEX_FREE_TAKE (mutex, type)
      || (mutex->type == LOCK_READ && type == LOCK_READ))
    {
      /* Mutex is currently available */
      if (type == LOCK_READ)
        {
          /* Check there aren't any writers waiting on the lock */
          pthread_t list;
          int block = 0;

          for (list = mutex->waiting; list != NULL; list = list->nextwait)
            {
              if (list->mutextype == LOCK_WRITE)
                {
                  block = 1;
                  break;
                }
            }
          if (block)
            {
              /* There is at least one writer waiting for this lock, so block to prevent writer starvation */
              if (trylock)
                {
                  __pthread_enable_ints ();
                  return EBUSY;
                }
              __pthread_lock_block (mutex, type, caller);
            }
          else
            {
              /* No writers waiting, so get the lock */
              __pthread_lock_acquire (mutex, type);
            }
        }
      else
        {
          /* We are a writer and the mutex is free, so get the lock */
          __pthread_lock_acquire (mutex, type);
        }
    }
  else if (mutex->owner == __pthread_running_thread && mutex->attr.type != PTHREAD_MUTEX_NORMAL)
    {
      /* Mutex is already held by the current thread */
      if (mutex->attr.type == PTHREAD_MUTEX_ERRORCHECK)
        {
          __pthread_enable_ints ();
          return trylock ? EBUSY : EDEADLK;
        }
      else
        {
          if (mutex->count == UINT_MAX)
            {
              __pthread_enable_ints ();
              return EAGAIN;
            }
          __pthread_lock_acquire (mutex, type);
        }
    }
  else
    {
      /* Mutex is held by a different thread */
      if (trylock)
        {
          __pthread_enable_ints ();
          return EBUSY;
        }

     /* Block till it becomes available */
      __pthread_lock_block (mutex, type, caller);
    }

  __pthread_enable_ints ();
  return 0;
}

/* Main routine for unlocking a mutex/rwlock
   If yield is non zero, and there is another thread waiting
   on the mutex then yield once the lock has been given up,
   to prevent possible starvation */
int
__pthread_lock_unlock (pthread_mutex_t *mutex, int yield)
{
  pthread_t write = NULL;

  if (mutex == NULL)
    return EINVAL;

  __pthread_disable_ints ();

#ifdef PTHREAD_DEBUG
  debug_printf ("-- __pthread_lock_unlock: %p for %p\n", mutex, __pthread_running_thread);
#endif

  if ((mutex->type != LOCK_READ && mutex->owner != __pthread_running_thread) || mutex->count == 0)
    {
      __pthread_enable_ints ();
      return EPERM;
    }

  mutex->count--;
  if (mutex->count == 0)
    {
      pthread_t thread;

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
      __atomic_store_n (&mutex->owner, NULL, __ATOMIC_RELEASE);	/* (P74) */
#else
      mutex->owner = NULL;
#endif

      thread = mutex->waiting;

      /* Look to see if there are any writers blocked on this mutex */
      while (thread)
        {
          if (thread == __pthread_running_thread)
            __pthread_fatal_error ("-- __pthread_lock_unlock: Unlocking mutex that current thread is already blocked on");

          if (thread->mutex != mutex)
            __pthread_fatal_error ("-- __pthread_lock_unlock: Blocking thread in wrong mutex list");

          if (thread->mutextype == LOCK_WRITE || thread->mutextype == LOCK_MUTEX)
            {
              write = thread;
              break;
            }
          thread = thread->nextwait;
        }

      if (write != NULL)
        {
          /* A writer was found, so give it a chance to run */
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
          __pthread_wake (write);
#else
          write->state = STATE_RUNNING;
#endif
        }
      else
        {
          /* No writers are waiting for this lock, so all must be readers, so let them all run */
          thread = mutex->waiting;

          while (thread)
            {
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
              __pthread_wake (thread);
#else
              thread->state = STATE_RUNNING;
#endif
              thread = thread->nextwait;
            }
        }
    }

  /* 2026 (P171): read before the hold is let go of: another thread may
     then lock, unlock and free the lock.  */
  int waiters = mutex->waiting != NULL;
  __pthread_enable_ints ();

  /* 2026 (P177, the OpenJDK port): not while the caller holds switching off
     itself, as a signal handler does: the yield, which is only for
     fairness, was then the fatal "pthread_yield called with context
     switching disabled".  The waiter runs once the hold is let go of.  */
  if (waiters && yield && SWITCHING_HELD () == 0)
    pthread_yield ();

  return 0;
}

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
/* 2026 (P74): after pthread_mutex_unlock's fast path (pthread/mutex.c)
   cleared the owner and then found a thread waiting: wake the first, as
   __pthread_lock_unlock does.  Woken, a waiter tries for the mutex again
   (in __pthread_lock_block), and if another thread got there first it
   waits again: that thread's unlock will find it on the list.  */
void
__pthread_lock_wake (pthread_mutex_t *mutex)
{
  __pthread_disable_ints ();
  for (pthread_t thread = mutex->waiting; thread; thread = thread->nextwait)
    if (thread->mutextype == LOCK_WRITE || thread->mutextype == LOCK_MUTEX)
      {
	__pthread_wake (thread);
	break;
      }
  __pthread_enable_ints ();
}
#endif
