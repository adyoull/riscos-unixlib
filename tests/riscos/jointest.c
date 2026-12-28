/* Copyright (c) 2026 David Sharp and Andrew Youll.  */
/* jointest: pthread_join of a thread that is ending at the same moment
   (pthread/exit.c: a join that came between pthread_exit's check of
   'joined' and its STATE_IDLE was never woken, and hung for ever).

   With MWC this was hit often: re-taking the hold in pthread_exit can wait
   for another core, and core 0 switches to the joiner in that window.
   Without MWC the window is a few instructions.

   This copies what a game did (openQ4: Mesa's GL thread and a sound thread
   on worker cores, a short-lived image-loading thread joined on core 0):
     - feeder: on a worker core, waits on a condition variable for batches
       that the other threads post;
     - sleeper: on a worker core, 4 ms pthread_cond_timedwaits and an
       OS_ReadVarVal (forwarded to core 0) each time;
     - main, on core 0: posts batches, makes N short-lived core-0 threads
       (each posts 3 batches and ends) and joins them, again and again;
     - watchdog: on a worker core; if nothing moves for 10 s it prints
       where each thread is and FAIL, and ends the program.
   Usage: jointest [seconds] [threads at once] [mwc]  (default 60 4 1;
   mwc 0 runs everything on core 0).
   Prints PASS or FAIL.  Without MWC everything runs on core 0.

   Pi 4, MWC 1.18, 60 s, 4 at once: 5.0.3.16 hung in 9 runs of 22 (after
   3 to 47 s); with the fix, 0 of 16.  */
#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <kernel.h>
#include <swis.h>

static pthread_mutex_t qlock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t qwork = PTHREAD_COND_INITIALIZER;
static pthread_cond_t qdone = PTHREAD_COND_INITIALIZER;
static volatile int posted, done, stopping;
static volatile unsigned long feeds, sleeps, churned;
/* For the watchdog: 0 running, 1 waiting on a condition, 2 starting,
   3 at the end of its start routine.  */
static volatile int feeder_at, main_at, churn_at[16];
static int at_once;

static void *
feeder (void *arg)
{
  (void) arg;
  pthread_mutex_lock (&qlock);
  while (!stopping)
    {
      while (done == posted && !stopping)
	{
	  feeder_at = 1;
	  pthread_cond_wait (&qwork, &qlock);
	  feeder_at = 0;
	}
      while (done < posted)
	{
	  volatile unsigned x = 0;
	  pthread_mutex_unlock (&qlock);
	  for (int i = 0; i < 2000; i++)
	    x += i;
	  pthread_mutex_lock (&qlock);
	  done++;
	  feeds++;
	}
      pthread_cond_broadcast (&qdone);
    }
  pthread_mutex_unlock (&qlock);
  return NULL;
}

static pthread_mutex_t slock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t swake = PTHREAD_COND_INITIALIZER;

static void *
sleeper (void *arg)
{
  (void) arg;
  while (!stopping)
    {
      struct timespec until;
      char v[16];
      _kernel_swi_regs r;
      clock_gettime (CLOCK_REALTIME, &until);
      until.tv_nsec += 4000000;
      if (until.tv_nsec >= 1000000000L)
	{
	  until.tv_sec++;
	  until.tv_nsec -= 1000000000L;
	}
      pthread_mutex_lock (&slock);
      if (!stopping)
	pthread_cond_timedwait (&swake, &slock, &until);
      pthread_mutex_unlock (&slock);
      r.r[0] = (int) "Sys$Year";
      r.r[1] = (int) v;
      r.r[2] = sizeof v;
      r.r[3] = 0;
      r.r[4] = 0;
      _kernel_swi (OS_ReadVarVal, &r, &r);
      sleeps++;
    }
  return NULL;
}

static void
post_and_wait (volatile int *at)
{
  pthread_mutex_lock (&qlock);
  posted++;
  pthread_cond_signal (&qwork);
  if ((posted & 7) == 0)
    while (done < posted)
      {
	*at = 1;
	pthread_cond_wait (&qdone, &qlock);
	*at = 0;
      }
  pthread_mutex_unlock (&qlock);
}

static void *
watchdog (void *arg)
{
  unsigned long last = 0, still = 0;
  (void) arg;
  while (!stopping)
    {
      struct timespec t = { 1, 0 };
      nanosleep (&t, NULL);
      if (feeds + churned != last)
	{
	  last = feeds + churned;
	  still = 0;
	  continue;
	}
      if (++still == 10)
	{
	  static const char *const what[] =
	    { "running or blocked", "waits on a condition", "starting",
	      "ended" };
	  printf ("No progress for 10 s: posted %d, done %d; feeder %s; "
		  "main %s (so in pthread_join if it isn't waiting);",
		  posted, done, what[feeder_at], what[main_at]);
	  for (int i = 0; i < at_once; i++)
	    printf (" thread %d %s;", i, what[churn_at[i]]);
	  printf ("\nFAIL: pthread_join hung\n");
	  fflush (stdout);
	  /* Not OS_Exit: from another core that ends whichever program
	     core 0 is running.  UnixLib's _exit ends this one.  */
	  _exit (1);
	}
    }
  return NULL;
}

static void *
churn (void *arg)
{
  int k = (int) (long) arg & 15;
  char *p = malloc (4096 + (((int) (long) arg >> 4) & 4095));
  churn_at[k] = 0;
  memset (p, 1, 4096);
  for (int i = 0; i < 3; i++)
    post_and_wait (&churn_at[k]);
  free (p);
  churned++;
  churn_at[k] = 3;
  return NULL;
}

int
main (int argc, char **argv)
{
  int secs = argc > 1 ? atoi (argv[1]) : 60;
  pthread_attr_t aux;
  pthread_t f, s, w, c[16];
  /* A copy: the next getenv, which time () makes, frees what this one gave
     (Multicore: it ran without MWC, and still said PASS).  */
  const char *lvl = getenv ("MWC$Level");
  lvl = lvl ? strdup (lvl) : NULL;
  int on_aux = 0;
  time_t start = time (NULL), last = start;
  unsigned long loops = 0;

  at_once = argc > 2 ? atoi (argv[2]) : 4;
  if (at_once < 1)
    at_once = 1;
  if (at_once > 16)
    at_once = 16;
  pthread_attr_init (&aux);
  if (argc > 3 && atoi (argv[3]) == 0)
    pthread_attr_setmwc_np (&aux, 0);
  else if (lvl && *lvl && pthread_attr_setmwc_np (&aux, 1) == 0)
    on_aux = 1;
  printf ("jointest: %d s, %d short-lived thread(s) at once; feeder, sleeper "
	  "and watchdog %s\n", secs, at_once,
	  on_aux ? "on worker cores" : "on this core (no MWC)");
  pthread_create (&f, &aux, feeder, NULL);
  pthread_create (&s, &aux, sleeper, NULL);
  pthread_create (&w, &aux, watchdog, NULL);
  while (time (NULL) - start < secs)
    {
      for (int i = 0; i < 6; i++)
	post_and_wait (&main_at);
      for (int i = 0; i < at_once; i++)
	{
	  churn_at[i] = 2;
	  pthread_create (&c[i], NULL, churn, (void *) (long) ((loops << 4) | i));
	}
      post_and_wait (&main_at);
      for (int i = 0; i < at_once; i++)
	pthread_join (c[i], NULL);
      loops++;
      if (time (NULL) - last >= 10)
	{
	  last = time (NULL);
	  printf ("%ld s: %lu threads made and joined\n",
		  (long) (last - start), churned);
	  fflush (stdout);
	}
    }
  pthread_mutex_lock (&qlock);
  stopping = 1;
  pthread_cond_broadcast (&qwork);
  pthread_mutex_unlock (&qlock);
  pthread_mutex_lock (&slock);
  pthread_cond_broadcast (&swake);
  pthread_mutex_unlock (&slock);
  pthread_join (f, NULL);
  pthread_join (s, NULL);
  pthread_join (w, NULL);
  printf ("PASS: %lu threads made and joined, %lu batches, %lu sleeps\n",
	  churned, feeds, sleeps);
  return 0;
}
