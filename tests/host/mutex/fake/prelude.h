/* Copyright (c) 2026 Andrew Youll.  */
/* Host test shim (P74), included first: the host's own pthread names are
   moved aside so fake/pthread.h can define UnixLib's; the test's threads
   are C11 threads.  */
#define pthread_t host_pthread_t
#define pthread_mutex_t host_pthread_mutex_t
#define pthread_mutexattr_t host_pthread_mutexattr_t
#define pthread_rwlockattr_t host_pthread_rwlockattr_t
#define pthread_rwlock_t host_pthread_rwlock_t
#define pthread_cond_t host_pthread_cond_t
#include <errno.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <sched.h>
#undef pthread_t
#undef pthread_mutex_t
#undef pthread_mutexattr_t
#undef pthread_cond_t
#undef pthread_rwlock_t
#undef pthread_rwlockattr_t
/* lock.c and mutex.c's EABI code (the atomics) is what's tested.  */
#define __ARM_EABI__ 1
