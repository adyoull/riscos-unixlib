/* Copyright (c) 2026 Andrew Youll.  */
/* P64: with a <pthread.h> wrapper (gnulib's kind), the headers that need
   pthread_t mustn't use up the wrapper's single include of the real
   <pthread.h> before the program includes it.  Compiled as C and C++.  */
#include <stdio.h>
#include <errno.h>
#include <signal.h>
#include <semaphore.h>
#include <pthread.h>

static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
static pthread_once_t o = PTHREAD_ONCE_INIT;
static void f (void) { }

int
g (pthread_t t)
{
  pthread_mutexattr_t a;
  int type;
  pthread_spinlock_t s;
  clock_t c = 0;
  (void) c;
  pthread_mutexattr_init (&a);
  pthread_mutexattr_gettype (&a, &type);
  pthread_once (&o, f);
  pthread_mutex_lock (&m);
  pthread_mutex_unlock (&m);
  pthread_spin_init (&s, 0);
  return pthread_kill (t, 0) + sched_yield ();
}
