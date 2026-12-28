/* Copyright (c) 2026 Andrew Youll.  */
/* Host test shim (P74): UnixLib's mutex type and the thread fields that
   pthread/lock.c and pthread/mutex.c use.  */
#ifndef FAKE_PTHREAD_H
#define FAKE_PTHREAD_H
#include <time.h>
struct __pthread_lock_attr { int pshared; int type; clockid_t clock_id; };
enum __pthread_locktype { LOCK_INVALID = 0, LOCK_READ = 'R', LOCK_WRITE = 'W',
			  LOCK_MUTEX = 'M' };
struct __pthread_thread;
struct __pthread_lock
{
  unsigned int count;
  enum __pthread_locktype type;
  struct __pthread_thread *owner;
  struct __pthread_thread *waiting;
  struct __pthread_lock_attr attr;
};
typedef struct __pthread_lock pthread_mutex_t;
typedef struct __pthread_lock_attr pthread_mutexattr_t;
typedef struct __pthread_thread *pthread_t;
enum __pthread_state { STATE_IDLE, STATE_MUTEX_WAIT, STATE_COND_WAIT,
		       STATE_COND_TIMED_WAIT, STATE_JOIN, STATE_UNALLOCED,
		       STATE_BLOCKED, STATE_RUNNING, STATE_CLEANUP };
struct __pthread_thread
{
  volatile enum __pthread_state state;
  pthread_mutex_t *mutex;
  enum __pthread_locktype mutextype;
  struct __pthread_thread *nextwait;
};
#define PTHREAD_MUTEX_NORMAL 0
#define PTHREAD_MUTEX_ERRORCHECK 1
#define PTHREAD_MUTEX_RECURSIVE 2
#define PTHREAD_MUTEX_DEFAULT PTHREAD_MUTEX_ERRORCHECK	/* as UnixLib */
#define PTHREAD_PROCESS_PRIVATE 0
extern _Thread_local pthread_t fake_self;
#define __pthread_running_thread fake_self
extern void pthread_yield (void);
extern void __pthread_fatal_error (const char *);
extern void __pthread_lock_fatal (const pthread_mutex_t *, const void *)
     __attribute__ ((__noreturn__));
extern void __pthread_disable_ints (void);
extern void __pthread_enable_ints (void);
extern int __pthread_lock_lock (pthread_mutex_t *, const enum __pthread_locktype, const int);
extern int __pthread_lock_unlock (pthread_mutex_t *, const int);
extern int __pthread_lock_from_zeros (pthread_mutex_t *, const enum __pthread_locktype);
typedef pthread_mutex_t pthread_rwlock_t;
typedef pthread_mutexattr_t pthread_rwlockattr_t;
int pthread_rwlock_init (pthread_rwlock_t *, const pthread_rwlockattr_t *);
int pthread_rwlock_destroy (pthread_rwlock_t *);
int pthread_rwlock_rdlock (pthread_rwlock_t *);
int pthread_rwlock_wrlock (pthread_rwlock_t *);
int pthread_rwlock_tryrdlock (pthread_rwlock_t *);
int pthread_rwlock_trywrlock (pthread_rwlock_t *);
int pthread_rwlock_unlock (pthread_rwlock_t *);
int pthread_mutex_init (pthread_mutex_t *, const pthread_mutexattr_t *);
int pthread_mutex_lock (pthread_mutex_t *);
int pthread_mutex_trylock (pthread_mutex_t *);
int pthread_mutex_unlock (pthread_mutex_t *);
int pthread_mutex_destroy (pthread_mutex_t *);
/* As incl-local/pthread.h's (keep the two the same).  */
static inline int
__pthread_mutex_try_take (pthread_mutex_t *mutex)
{
  pthread_t expected = NULL;
  return __atomic_compare_exchange_n (&mutex->owner, &expected,
				      __pthread_running_thread, 0,
				      __ATOMIC_ACQUIRE, __ATOMIC_RELAXED);
}
extern void __pthread_lock_wake (pthread_mutex_t *mutex);
#endif
