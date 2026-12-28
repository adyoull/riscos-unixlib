/* Spin locks (POSIX).
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P68): pthread_spin_init, _destroy, _lock, _trylock, _unlock.
   Requested by the GNU Octave port (gnulib substituted them).

   A lock is an int: 0 free, 1 held, taken with an atomic exchange, so it
   works between threads on other cores (MWC) as well as on this one.  A
   thread that finds it held tries a little longer and then yields: on
   this core the holder can't run again until the spinner gives way (the
   switcher runs one thread at a time here), and on another core
   pthread_yield gives way through MWC.  */

#include <errno.h>
#include <pthread.h>

#include <internal/unix.h>

int
pthread_spin_init (pthread_spinlock_t *lock, int pshared)
{
  (void) pshared;		/* one process: shared or private, the same */
  __atomic_store_n (lock, 0, __ATOMIC_RELEASE);
  return 0;
}

int
pthread_spin_destroy (pthread_spinlock_t *lock)
{
  (void) lock;
  return 0;
}

int
pthread_spin_trylock (pthread_spinlock_t *lock)
{
  return __atomic_exchange_n (lock, 1, __ATOMIC_ACQUIRE) == 0 ? 0 : EBUSY;
}

int
pthread_spin_lock (pthread_spinlock_t *lock)
{
  for (;;)
    {
      if (__atomic_exchange_n (lock, 1, __ATOMIC_ACQUIRE) == 0)
	return 0;
      /* 2026 (P95): with a yield hint while waiting (a hint to the core
	 and to a hypervisor; a no-op otherwise), as in the big lock.  */
      for (int i = 0; i < 64; i++)
	{
	  if (__atomic_load_n (lock, __ATOMIC_RELAXED) == 0)
	    break;
	  __asm__ volatile ("yield" ::: "memory");
	}
      if (__atomic_load_n (lock, __ATOMIC_RELAXED) != 0)
	pthread_yield ();
    }
}

int
pthread_spin_unlock (pthread_spinlock_t *lock)
{
  __atomic_store_n (lock, 0, __ATOMIC_RELEASE);
  return 0;
}
