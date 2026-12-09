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
#include <threads.h>
#include <stdatomic.h>

_Thread_local pthread_t fake_self;
volatile int __ul_mwc_on = 1;
static struct __pthread_callevery_block cev;
struct ul_global __ul_global = { 1, &cev };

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
