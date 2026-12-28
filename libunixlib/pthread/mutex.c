/* Mutex routines. Most of the functionality is implemented in lock.c.
   Written by Alex Waugh.
   Copyright (c) 2002, 2003, 2004, 2005, 2006 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <errno.h>
#include <limits.h>
#include <pthread.h>

#include <internal/unix.h>
#include <internal/mwc.h>

/* 2026 (P10): __pthread_disable_ints and __pthread_enable_ints
   (pthread/_ints.s) in line, for the fast paths below: the same
   operations on the same word (an exclusive increment, a plain
   decrement), with compiler barriers so that nothing between them is
   moved outside.  */
static inline void
hold_switching (void)
{
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P17): with threads on other cores, the hold is the big lock.  */
  if (__ul_mwc_on)
    {
      __pthread_disable_ints ();
      return;
    }
#endif
  __atomic_fetch_add (&__ul_global.pthread_callevery_rma->pthread_worksemaphore,
		      1, __ATOMIC_RELAXED);
  __asm__ volatile ("" ::: "memory");
}

static inline void
release_switching (void)
{
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  if (__ul_mwc_on)
    {
      __pthread_enable_ints ();
      return;
    }
#endif
  __asm__ volatile ("" ::: "memory");
  __ul_global.pthread_callevery_rma->pthread_worksemaphore--;
}

/* Initialise a mutex object with the specified attributes */
int
pthread_mutex_init (pthread_mutex_t *mutex, const pthread_mutexattr_t *attr)
{
  if (mutex == NULL)
    return EINVAL;

  mutex->count = 0;
  mutex->owner = NULL;
  mutex->type = LOCK_MUTEX;
  mutex->waiting = NULL;

  if (attr != NULL)
    {
      /* Use supplied attributes */
      mutex->attr = *attr;
    }
  else
    {
      /* Use default attributes */
      mutex->attr.pshared = PTHREAD_PROCESS_PRIVATE;
      mutex->attr.type = PTHREAD_MUTEX_DEFAULT;
    }

  return 0;
}

/* Destroy a mutex that is finished with */
int
pthread_mutex_destroy (pthread_mutex_t *mutex)
{
  if (mutex == NULL)
    return EINVAL;

  if (mutex->type != LOCK_MUTEX
      && !__pthread_lock_from_zeros (mutex, LOCK_MUTEX))	/* (P176) */
    return EINVAL;

  if (mutex->count != 0 || mutex->waiting != NULL)
    return EBUSY;

  /* (P176) So that it's never all zeros: see __pthread_lock_from_zeros.  */
  mutex->attr.type = PTHREAD_MUTEX_DEFAULT;
  mutex->type = LOCK_INVALID;

  return 0;
}

/* Try to lock a mutex, but don't block if it is unavailable */
int
pthread_mutex_trylock (pthread_mutex_t *mutex)
{
  if (mutex == NULL
      || (mutex->type != LOCK_MUTEX
	  && !__pthread_lock_from_zeros (mutex, LOCK_MUTEX)))	/* (P176) */
    return EINVAL;

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  if (__pthread_mutex_try_take (mutex))	/* (P74) */
    {
      mutex->count = 1;
      return 0;
    }
#endif
  return __pthread_lock_lock (mutex, LOCK_MUTEX, 1);
}

/* Lock a mutex, blocking if it is not available */
int
pthread_mutex_lock (pthread_mutex_t *mutex)
{
  if (mutex == NULL
      || (mutex->type != LOCK_MUTEX
	  && !__pthread_lock_from_zeros (mutex, LOCK_MUTEX)))	/* (P176) */
    return EINVAL;

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P74): the common case, a free mutex, with one atomic
     compare-and-swap of the owner and nothing held: no big lock, which
     with threads on other cores (MWC) is a program-wide lock (Multicore,
     9 Dec: an uncontended lock and unlock took 56 ns on core 0 before
     MWC and 213 ns after; 324-460 ns on a worker under RISC OS on
     Linux).  lock.c takes the owner the same way, so the two can't both
     have it.  The count is the owner's alone.  */
  if (__pthread_mutex_try_take (mutex))
    {
      mutex->count = 1;
      return 0;
    }
  /* 2026 (P139): a recursive mutex this thread holds already: one more
     count, again with nothing held.  Only the owner changes the count,
     and nobody else changes the owner while it holds the mutex, so this
     is what lock.c does under the hold.  */
  if (mutex->attr.type == PTHREAD_MUTEX_RECURSIVE
      && __atomic_load_n (&mutex->owner, __ATOMIC_RELAXED)
	 == __pthread_running_thread
      && mutex->count != 0 && mutex->count != UINT_MAX)
    {
      mutex->count++;
      return 0;
    }
  return __pthread_lock_lock (mutex, LOCK_MUTEX, 0);
#else
  /* 2026 (P10): the common case, a free mutex, without the general code
     (lock.c): with switching held off, take it as __pthread_lock_acquire
     does.  Anything else (held by this thread or another) goes the old
     way, which looks at the mutex again.  */
  hold_switching ();
  if (mutex->owner == NULL)
    {
      mutex->owner = __pthread_running_thread;
      mutex->count++;
      release_switching ();
      return 0;
    }
  release_switching ();

  return __pthread_lock_lock (mutex, LOCK_MUTEX, 0);
#endif
}

/* Unlock a previously locked mutex */
int
pthread_mutex_unlock (pthread_mutex_t *mutex)
{
  /* 2026 (P10): the common case, a mutex this thread holds once with
     nobody waiting for it, without the general code: with switching held
     off, give it up as __pthread_lock_unlock does (there is nobody to
     wake, and so no yield).  Anything else goes the old way.  */
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P74): held once by this thread with nobody waiting: give it up
     with an atomic store and nothing held.  A thread that starts to wait
     meanwhile adds itself to the list (holding the big lock), then
     reads the owner again before it sleeps; this side clears the owner,
     then reads the list.  A full barrier between each side's write and
     read means at least one sees the other: the waiter takes the mutex
     itself, or it is woken here (with the general code's wake).  */
  if (mutex != NULL && mutex->type == LOCK_MUTEX
      && mutex->owner == __pthread_running_thread && mutex->count == 1
      && __atomic_load_n (&mutex->waiting, __ATOMIC_RELAXED) == NULL)
    {
      mutex->count = 0;
      __atomic_store_n (&mutex->owner, NULL, __ATOMIC_RELEASE);
      __atomic_thread_fence (__ATOMIC_SEQ_CST);
      if (__atomic_load_n (&mutex->waiting, __ATOMIC_RELAXED) != NULL)
	__pthread_lock_wake (mutex);
      return 0;
    }
  /* (P139) A recursive mutex held more than once by this thread: one
     count fewer; it is still held, so there's nobody to wake.  */
  if (mutex != NULL && mutex->type == LOCK_MUTEX
      && mutex->attr.type == PTHREAD_MUTEX_RECURSIVE
      && __atomic_load_n (&mutex->owner, __ATOMIC_RELAXED)
	 == __pthread_running_thread
      && mutex->count > 1)
    {
      mutex->count--;
      return 0;
    }
  return __pthread_lock_unlock (mutex, 1);
#else
  if (mutex != NULL)
    {
      hold_switching ();
      if (mutex->type == LOCK_MUTEX
	  && mutex->owner == __pthread_running_thread
	  && mutex->count == 1 && mutex->waiting == NULL)
	{
	  mutex->count = 0;
	  mutex->owner = NULL;
	  release_switching ();
	  return 0;
	}
      release_switching ();
    }

  return __pthread_lock_unlock (mutex,1);
#endif
}
