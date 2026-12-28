/*
 * bits/pthreadtypes.h - the pthread types, on their own
 * Copyright (c) 2002-2015 UnixLib Developers
 * Copyright (c) 2026 UnixLib Developers
 * Copyright (c) 2026 Andrew Youll.
 *
 * 2026 (P64): the types that were inside <pthread.h>, moved here
 * unchanged, as glibc has them.  <stdio.h>, <signal.h>, <errno.h> and
 * <semaphore.h> include this file for pthread_t instead of including
 * <pthread.h> part-way (with __need_pthread_t).  Two problems went with
 * the part-way include (the GNU Octave port, 8 Dec 2026): a <pthread.h>
 * wrapper (gnulib's) took it for the real one, so pthread_mutex_lock,
 * PTHREAD_MUTEX_INITIALIZER and the rest were never declared; and
 * <pthread.h> -> <sched.h> -> ... -> <signal.h> -> <pthread.h> (still
 * being read) left pthread_t unknown.  This file includes nothing that
 * leads back to <pthread.h> or <signal.h>.
 *
 * Not for programs to include directly; include <pthread.h>.
 */

#ifndef __BITS_PTHREADTYPES_H
#define __BITS_PTHREADTYPES_H

#ifndef __UNIXLIB_FEATURES_H
#include <features.h>
#endif

#define __need_size_t
#include <stddef.h>

#define __need_clock_t
#define __need_clockid_t
#include <time.h>

#include <bits/sched.h> /* for struct sched_param */

__BEGIN_DECLS

/* (Still guarded by __pthread_t_defined, as before, so a copy of the old
   block elsewhere doesn't define everything twice.)  */
#ifndef __pthread_t_defined
#define __pthread_t_defined

/* Mutex/rwlock/cond var attributes structure */
struct __pthread_lock_attr
{
  int pshared; /* can the mutex be shared between processes */
  int type; /* mutex type */
  clockid_t clock_id; /* CLOCK_REALTIME or CLOCK_MONOTONIC */
};

/* Mutex/rwlock type */
enum __pthread_locktype
{
  LOCK_INVALID = 0,
  LOCK_READ  = 'R',
  LOCK_WRITE = 'W',
  LOCK_MUTEX = 'M'
};

/* Mutex/rwlock object */
struct __pthread_lock
{
  /* Number of times the current thread has got this lock recursively */
  unsigned int count;
  /* Type of lock.  */
  enum __pthread_locktype type;
  /* Thread that currently owns the lock.  */
  struct __pthread_thread *owner;
  /* Linked list of threads that are blocked on this lock.  */
  struct __pthread_thread *waiting;
  /* Attributes of the lock.  */
  struct __pthread_lock_attr attr;
};

/* Condition var object */
struct __pthread_cond
{
  /* Linked list of threads that are blocked on this condition var.  */
  struct __pthread_thread *waiting;
  /* Absolute (CLOCK_REALTIME) or relative (CLOCK_MONOTONIC) clock?  */
  clockid_t clock_id;
};

typedef struct __pthread_lock pthread_mutex_t;
typedef struct __pthread_lock pthread_rwlock_t;
typedef struct __pthread_cond pthread_cond_t;

typedef struct __pthread_lock_attr pthread_mutexattr_t;
typedef struct __pthread_lock_attr pthread_rwlockattr_t;
typedef struct __pthread_lock_attr pthread_condattr_t;

typedef struct __pthread_thread *pthread_t; /* Thread ID type */

/* Thread attributes object */
struct __pthread_attr
{
  int detachstate;  /* Whether newly created threads should be joinable or detached */
  size_t guardsize; /* Amount of extra memory to allocate at the end of the stack, in case of overflow */
                    /* Not used under RISC OS as the stack is extensible */
  void *stackaddr;  /* Address of the stack to use for the thread */
                    /* Ignored under RISC OS, as a malloced area may be unsuitable for the stack */
  size_t stacksize; /* Size to use for the thread's stack (ignored) */
  struct sched_param param; /* Scheduling parameters. Currently ignored */
};

typedef struct __pthread_attr pthread_attr_t;

typedef int pthread_key_t; /* Key type for thread specific data */

typedef int pthread_once_t; /* Type for pthread_once */

/* Current schedulability state of the thread */
enum __pthread_state
{
  STATE_IDLE,
  STATE_MUTEX_WAIT, /* Waiting for a mutex to become available */
  STATE_COND_WAIT, /* Waiting for a condition variable to be signalled */
  STATE_COND_TIMED_WAIT, /* Waiting for a condition variable with a timeout */
  STATE_JOIN,
  STATE_UNALLOCED,
  STATE_BLOCKED, /* Waiting on a semaphore */

  /* All states below this point are for threads that may be switched in by the scheduler */
  STATE_RUNNING, /* A normally running thread */
  STATE_CLEANUP  /* A (possibly cancelled) thread that is running its cleanup handlers */
};


#endif /* !__pthread_t_defined */

/* 2026 (P68): spin locks (POSIX).  A new type, as glibc's.  */
#ifndef __pthread_spinlock_t_defined
#define __pthread_spinlock_t_defined
typedef volatile int pthread_spinlock_t;
#endif

__END_DECLS

#endif /* __BITS_PTHREADTYPES_H */
