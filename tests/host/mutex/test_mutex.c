/* Copyright (c) 2026 Andrew Youll.  */
/* Host test for pthread/mutex.c and pthread/lock.c (P74): the lock-free
   fast paths (an atomic compare-and-swap to take a free mutex, an atomic
   store to give it up) alongside the general code, which takes "the
   hold" (here a recursive spinlock standing in for the big lock) to put
   threads on the waiting list, block them and wake them.  Real host
   threads on several cores, so a lost wakeup hangs (the run times out)
   and two owners at once show as a wrong count.  */
#include <pthread.h>
#include <internal/unix.h>
#include <internal/mwc.h>
#include <internal/identity.h>
#include <string.h>
#include <threads.h>
#include <stdatomic.h>

_Thread_local pthread_t fake_self;
volatile int __ul_mwc_on = 1;
static struct __pthread_callevery_block cev;
struct ul_global __ul_global = { 1, 0, &cev };

static atomic_int hold_owner;		/* 0 free, else a thread number */
static _Thread_local int hold_depth, my_id;

void
__pthread_disable_ints (void)
{
  if (hold_depth++ > 0)
    return;
  int expected = 0;
  while (!atomic_compare_exchange_weak (&hold_owner, &expected, my_id))
    {
      expected = 0;
      sched_yield ();
    }
}

void
__pthread_enable_ints (void)
{
  if (--hold_depth == 0)
    atomic_store (&hold_owner, 0);
}

int __pthread_held (void) { return hold_depth; }
pthread_t __ul_mwc_thread (void) { return fake_self; }

/* Wait, holding nothing, until a waker changes this thread's state.  */
/* A waiter left asleep with the mutex free (a lost wakeup) is counted
   after 200 ms of that, and let go so the run can end.  */
static atomic_int lost;

static long long
now_ms (void)
{
  struct timespec t;
  clock_gettime (CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

void
__pthread_block (void)
{
  long long free_since = 0;
  while (__atomic_load_n (&fake_self->state, __ATOMIC_ACQUIRE) == STATE_MUTEX_WAIT)
    {
      if (__atomic_load_n (&fake_self->mutex->owner, __ATOMIC_ACQUIRE) == NULL)
	{
	  if (free_since == 0)
	    free_since = now_ms ();
	  else if (now_ms () - free_since > 200)
	    {
	      atomic_fetch_add (&lost, 1);
	      return;
	    }
	}
      else
	free_since = 0;
      sched_yield ();
    }
}

void
__pthread_wake (pthread_t t)
{
  __atomic_store_n (&t->state, STATE_RUNNING, __ATOMIC_RELEASE);
}

void pthread_yield (void) { sched_yield (); }
void __pthread_fatal_error (const char *m) { fprintf (stderr, "FATAL %s\n", m); abort (); }
void __pthread_lock_fatal (const pthread_mutex_t *m, const void *c) { (void) m; (void) c; __pthread_fatal_error ("lock"); abort (); }
int __ul_mwc_owner_gone (pthread_t t) { (void) t; return 0; }

#ifndef THREADS
#define THREADS 8
#endif
#ifndef ROUNDS
#define ROUNDS 200000
#endif
#ifndef YIELD_EVERY
#define YIELD_EVERY 64
#endif
static pthread_mutex_t m;
static long counter;
static atomic_int inside, both;
static atomic_long taken;

static int
worker (void *arg)
{
  static struct __pthread_thread nodes[THREADS];
  int id = (int) (long) arg;
  my_id = id + 1;
  fake_self = &nodes[id];
  fake_self->state = STATE_RUNNING;
  for (int i = 0; i < ROUNDS; i++)
    {
      int r = (i % 7 == 3) ? pthread_mutex_trylock (&m) : pthread_mutex_lock (&m);
      if (r == EBUSY)
	continue;
      if (r != 0)
	abort ();
      if (atomic_fetch_add (&inside, 1) != 0)
	atomic_fetch_add (&both, 1);
      long c = counter;
      if (i % YIELD_EVERY == 0)
	sched_yield ();		/* held while switched away: others wait */
      counter = c + 1;
      atomic_fetch_add (&taken, 1);
      atomic_fetch_sub (&inside, 1);
      if (pthread_mutex_unlock (&m) != 0)
	abort ();
    }
  return 0;
}

/* (P176) Locks of all zeros: every thread's first use of each lock at
   the same moment.  */
#define ZROUNDS 20000
static pthread_mutex_t zm[ZROUNDS];
static pthread_rwlock_t zr[ZROUNDS];
static int zcount[ZROUNDS], zrcount[ZROUNDS];
static atomic_int zarrived[ZROUNDS], zerr;

static int
zworker (void *arg)
{
  static struct __pthread_thread nodes[4];
  int id = (int) (long) arg;
  my_id = id + 1;
  fake_self = &nodes[id];
  fake_self->state = STATE_RUNNING;
  for (int i = 0; i < ZROUNDS; i++)
    {
      atomic_fetch_add (&zarrived[i], 1);
      for (int n = 0; atomic_load (&zarrived[i]) < 4; n++)
	if (n > 100)
	  sched_yield ();	/* fewer cores than threads */
      if (pthread_mutex_lock (&zm[i]) != 0)
	atomic_fetch_add (&zerr, 1);
      zcount[i]++;
      if (pthread_mutex_unlock (&zm[i]) != 0)
	atomic_fetch_add (&zerr, 1);
      if (pthread_rwlock_wrlock (&zr[i]) != 0)
	atomic_fetch_add (&zerr, 1);
      zrcount[i]++;
      if (pthread_rwlock_unlock (&zr[i]) != 0)
	atomic_fetch_add (&zerr, 1);
    }
  return 0;
}

static int
zeros (void)
{
  int bad = 0;
#define Z(c) do { if (!(c)) { bad++; printf ("WRONG: %s\n", #c); } } while (0)
  static pthread_mutex_t a, b, c, d;
  static pthread_rwlock_t ra, rb, rc;
  Z (pthread_mutex_lock (&a) == 0 && pthread_mutex_lock (&a) == EDEADLK
     && pthread_mutex_unlock (&a) == 0);
  Z (pthread_mutex_destroy (&a) == 0 && pthread_mutex_lock (&a) == EINVAL);
  Z (pthread_mutex_trylock (&b) == 0 && pthread_mutex_unlock (&b) == 0);
  Z (pthread_mutex_unlock (&c) == EPERM && pthread_mutex_destroy (&c) == 0);
  pthread_mutexattr_t n = { 0, PTHREAD_MUTEX_NORMAL, 0 };
  pthread_mutex_init (&d, &n);
  Z (pthread_mutex_destroy (&d) == 0 && pthread_mutex_lock (&d) == EINVAL);
  memset (&d, 0x55, sizeof (d));
  Z (pthread_mutex_lock (&d) == EINVAL);
  memset (&d, 0, sizeof (d));
  d.count = 1;
  Z (pthread_mutex_lock (&d) == EINVAL);
  Z (pthread_rwlock_rdlock (&ra) == 0 && pthread_rwlock_tryrdlock (&ra) == 0
     && pthread_rwlock_trywrlock (&ra) == EBUSY
     && pthread_rwlock_unlock (&ra) == 0 && pthread_rwlock_unlock (&ra) == 0);
  Z (pthread_rwlock_destroy (&ra) == 0 && pthread_rwlock_rdlock (&ra) == EINVAL);
  Z (pthread_rwlock_trywrlock (&rb) == 0 && pthread_rwlock_unlock (&rb) == 0);
  Z (pthread_rwlock_destroy (&rc) == 0 && pthread_rwlock_wrlock (&rc) == EINVAL);
  thrd_t t[4];
  for (int i = 0; i < 4; i++)
    thrd_create (&t[i], zworker, (void *) (long) i);
  for (int i = 0; i < 4; i++)
    thrd_join (t[i], NULL);
  int wrong = 0;
  for (int i = 0; i < ZROUNDS; i++)
    wrong += zcount[i] != 4 || zrcount[i] != 4 || zm[i].waiting != NULL
	     || zr[i].waiting != NULL;
  Z (wrong == 0 && zerr == 0);
  printf ("locks of zeros: 4 threads x %d first uses: %d wrong, %d errors: %s\n",
	  ZROUNDS, wrong, (int) zerr, bad ? "WRONG" : "ok");
  return bad;
}

int
main (void)
{
  int fails = 0;
  static struct __pthread_thread mainnode;
  fake_self = &mainnode;
  mainnode.state = STATE_RUNNING;
  my_id = 99;

  /* Single-thread semantics, as before.  */
  pthread_mutexattr_t a = { PTHREAD_PROCESS_PRIVATE, PTHREAD_MUTEX_RECURSIVE, 0 };
  pthread_mutex_t r;
  pthread_mutex_init (&r, &a);
  int ok = pthread_mutex_lock (&r) == 0 && pthread_mutex_lock (&r) == 0
	   && r.count == 2 && pthread_mutex_unlock (&r) == 0
	   && r.owner == fake_self && pthread_mutex_unlock (&r) == 0
	   && r.owner == NULL && r.count == 0
	   && pthread_mutex_unlock (&r) == EPERM;
  printf ("recursive mutex: %s\n", ok ? "ok" : "WRONG"); fails += !ok;
  a.type = PTHREAD_MUTEX_ERRORCHECK;
  pthread_mutex_init (&r, &a);
  ok = pthread_mutex_lock (&r) == 0 && pthread_mutex_lock (&r) == EDEADLK
       && pthread_mutex_trylock (&r) == EBUSY && pthread_mutex_unlock (&r) == 0
       && pthread_mutex_trylock (&r) == 0 && pthread_mutex_unlock (&r) == 0
       && pthread_mutex_destroy (&r) == 0;
  printf ("errorcheck mutex: %s\n", ok ? "ok" : "WRONG"); fails += !ok;

  fails += zeros ();

  /* Contention.  */
  pthread_mutex_init (&m, NULL);
  thrd_t t[THREADS];
  for (int i = 0; i < THREADS; i++)
    thrd_create (&t[i], worker, (void *) (long) i);
  for (int i = 0; i < THREADS; i++)
    thrd_join (t[i], NULL);
  ok = both == 0 && lost == 0 && counter == taken && m.owner == NULL && m.count == 0 && m.waiting == NULL;
  printf ("lost wakeups: %d\n", lost);
  printf ("%d threads x %d (a seventh trylock): count %ld of %ld taken, two"
	  " inside at once %d, ends free with nobody waiting: %s\n", THREADS, ROUNDS, counter, (long) taken,
	  both, ok ? "ok" : "WRONG");
  fails += !ok;
  printf ("mutex: %s\n", fails ? "FAIL" : "PASS");
  return fails != 0;
}
