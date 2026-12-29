/* Copyright (c) 2026 Andrew Youll.  */
/* P21: UnixLib's OS_UpCall 6 handler.  A thread that makes OS_UpCall 6 on
   a poll word (as V3DRender 0.52 does in a GPU wait, with *V3DRender sleep
   on) should be claimed (r0 = 0) while another thread can run, left out
   by the switcher until the word is set, then run again.  Here a second
   thread plays the GPU: it sets the word 2 ms later and yields (V3DRender
   calls OS_SetCallBack instead).

   "up6test"      claimed waits, then single-thread and word-set cases.
   "up6test off"  with UnixLib$UpCall6 = 0: never claimed.
   "up6test fwd"  (P29/P30, needs MWC) a thread on another core makes the
                  UpCall (forwarded: MWC runs it on core 0 in a callback)
                  while a core-0 thread could run: never claimed, and the
                  core-0 threads are left alone.
   On RISC OS on Linux the handler isn't used (P127), so nothing is claimed
   there: that's what is checked.  Not in a task window, which takes
   OS_UpCall 6 for itself and would wait for the word for ever.  */

#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <swis.h>
#include <time.h>
#include "onlinux.h"

extern void __ul_upcall6_counts (unsigned int *calls, unsigned int *claims);

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { if (fails++ < 20) { printf ("WRONG: " __VA_ARGS__); putchar ('\n'); } } } while (0)

static volatile unsigned int word;
static volatile int stop, pending;
static volatile long long set_at;
static volatile unsigned long counter;
static volatile int yieldy, b_go, b_done;

static long long
now_ns (void)
{
  struct timespec ts;
  clock_gettime (CLOCK_MONOTONIC, &ts);
  return ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static int
upcall6 (volatile unsigned int *w)
{
  int r0 = 6;
  if (_swix (OS_UpCall, _INR(0,1) | _OUT(0), 6, w, &r0) != NULL)
    return -1;
  return r0;
}

static void *
gpu (void *arg)
{
  (void) arg;
  while (!stop)
    {
      counter++;
      if (yieldy)
	pthread_yield ();
      if (pending && now_ns () >= set_at)
	{
	  pending = 0;
	  word = 1;
	  pthread_yield ();
	}
    }
  return NULL;
}

/* P23: a second waiter on the same word.  V3DRender clears the word at
   the start of each wait, so a set that came for the first waiter can be
   lost; this one sets and clears it (the lost wake), then makes its own
   UpCall, which should let the first waiter go at once.  */
static void *
second (void *arg)
{
  (void) arg;
  while (!stop)
    {
      if (!b_go)
	{
	  pthread_yield ();
	  continue;
	}
      long long t0 = now_ns ();
      while (now_ns () - t0 < 1000000)
	pthread_yield ();
      word = 1;
      word = 0;
      upcall6 (&word);
      b_go = 0;
      b_done++;
    }
  return NULL;
}

/* P29/P30: the UpCall made from another core, forwarded.  */
static volatile int fwd_claimed, fwd_done, fwd_odd;
static void *
fwd_caller (void *arg)
{
  (void) arg;
  for (int i = 0; i < 200; i++)
    {
      word = 0;
      int r = upcall6 (&word);
      if (r == 0)
	fwd_claimed++;
      else if (r != 6)
	fwd_odd++;
    }
  fwd_done = 1;
  return NULL;
}

static int
fwd_mode (void)
{
  pthread_t g, a;
  pthread_attr_t at;
  CHECK (pthread_create (&g, NULL, gpu, NULL) == 0, "core-0 thread made");
  pthread_attr_init (&at);
  pthread_attr_setmwc_np (&at, 1);
  CHECK (pthread_create (&a, &at, fwd_caller, NULL) == 0, "aux thread made");
  unsigned long c0 = counter;
  while (!fwd_done)
    pthread_yield ();
  pthread_join (a, NULL);
  stop = 1;
  pthread_join (g, NULL);
  unsigned int calls, claims;
  __ul_upcall6_counts (&calls, &claims);
  printf ("up6test fwd: 200 UpCalls from another core: %d claimed, %d odd; "
	  "the core-0 thread counted %lu meanwhile; handler: %u calls, %u claimed\n",
	  fwd_claimed, fwd_odd, counter - c0, calls, claims);
  CHECK (fwd_claimed == 0 && claims == 0, "never claimed (%d, %u)", fwd_claimed, claims);
  CHECK (fwd_odd == 0, "passed on as unclaimed (%d)", fwd_odd);
  CHECK (counter - c0 > 0, "the core-0 thread ran meanwhile");
  printf ("%d checks, %d wrong\n%s\n", checks, fails, fails ? "FAIL" : "PASS");
  return fails != 0;
}

int
main (int argc, char **argv)
{
  int off = argc > 1 && strcmp (argv[1], "off") == 0;
  setvbuf (stdout, NULL, _IOLBF, 0);
  if (argc > 1 && strcmp (argv[1], "fwd") == 0)
    return fwd_mode ();
  int tw = 0;
  if (_swix (0x43380 /* TaskWindow_TaskInfo */, _IN(0) | _OUT(0), 0, &tw)
      == NULL && tw != 0)
    {
      puts ("up6test: run it outside a task window\nFAIL");
      return 1;
    }
  if (off)
    _swix (OS_SetVarVal, _INR(0,4), "UnixLib$UpCall6", "0", 1, 0, 0);
  else if (on_linux ())
    {
      puts ("RISC OS on Linux: no UpCall 6 should be claimed");
      off = 1;
    }

  /* One thread: never claimed.  */
  word = 0;
  int r = upcall6 (&word);
  CHECK (r == 6, "one thread: not claimed (r0 %d)", r);

  pthread_t t;
  CHECK (pthread_create (&t, NULL, gpu, NULL) == 0, "thread made");
  struct timespec ms = { 0, 30000000 };
  nanosleep (&ms, NULL);

  /* Word already set: not claimed.  */
  word = 1;
  r = upcall6 (&word);
  CHECK (r == 6, "word already set: not claimed (r0 %d)", r);

  int claimed = 0, early = 0;
  long long total = 0, worst = 0;
  unsigned long ran = 0;
  for (int i = 0; i < 100; i++)
    {
      word = 0;
      unsigned long c0 = counter;
      long long t0 = now_ns ();
      set_at = t0 + 2000000;
      pending = 1;
      r = upcall6 (&word);
      long long dt = now_ns () - t0;
      if (r == 0)
	{
	  claimed++;
	  total += dt;
	  if (dt > worst)
	    worst = dt;
	  ran += counter - c0;
	  if (word == 0)
	    early++;
	}
      /* (Not claimed: wait for the word as V3DRender would.)  */
      while (pending)
	;
    }
  /* P23: shared word, lost wake.  */
  pthread_t tb;
  long long shared_total = 0, shared_worst = 0;
  int shared_claimed = 0;
  if (!off)
    {
      yieldy = 1;
      CHECK (pthread_create (&tb, NULL, second, NULL) == 0, "second waiter made");
      for (int i = 0; i < 20; i++)
	{
	  word = 0;
	  int d0 = b_done;
	  long long t0 = now_ns ();
	  b_go = 1;
	  r = upcall6 (&word);
	  long long dt = now_ns () - t0;
	  if (r == 0)
	    {
	      shared_claimed++;
	      shared_total += dt;
	      if (dt > shared_worst)
		shared_worst = dt;
	    }
	  while (b_done == d0)
	    pthread_yield ();
	}
      yieldy = 0;
    }
  stop = 1;
  pthread_join (t, NULL);
  if (!off)
    {
      pthread_join (tb, NULL);
      printf ("up6test: shared word: %d of 20 claimed, first waiter back in %lld us on average, %lld us at most\n",
	      shared_claimed, shared_claimed ? shared_total / shared_claimed / 1000 : 0,
	      shared_worst / 1000);
      CHECK (shared_claimed == 20, "shared word: all claimed (%d)", shared_claimed);
      CHECK (shared_claimed == 0 || shared_worst < 8000000,
	     "shared word: the first waiter came back when the second waited, not at the safety net (%lld us at most)",
	     shared_worst / 1000);
    }

  unsigned int calls, claims;
  __ul_upcall6_counts (&calls, &claims);
  printf ("up6test%s: %d of 100 waits claimed; claimed ones lasted %lld us on average, %lld us at most; "
	  "the other thread counted %lu meanwhile; %d resumed before the word was set; "
	  "handler: %u calls, %u claimed\n",
	  off ? " off" : "", claimed, claimed ? total / claimed / 1000 : 0,
	  worst / 1000, ran, early, calls, claims);

  if (off)
    {
      CHECK (claimed == 0 && claims == 0, "UnixLib$UpCall6=0: nothing claimed (%d, %u)", claimed, claims);
      _swix (OS_SetVarVal, _INR(0,4), "UnixLib$UpCall6", 0, -1, 0, 0);
    }
  else
    {
      CHECK (claimed == 100, "every wait claimed with another thread running (%d)", claimed);
      CHECK (early == 0, "never resumed before the word was set (%d)", early);
      CHECK (claimed == 0 || (total / claimed >= 1900000 && worst < 60000000),
	     "claimed waits: %lld us on average, %lld us at most",
	     claimed ? total / claimed / 1000 : 0, worst / 1000);
      CHECK (ran > 0, "the other thread ran meanwhile");
      CHECK (claims >= (unsigned int) claimed, "handler's count %u", claims);
    }

  /* One thread again: not claimed.  */
  word = 0;
  r = upcall6 (&word);
  CHECK (r == 6, "one thread again: not claimed (r0 %d)", r);

  printf ("%d checks, %d wrong\n%s\n", checks, fails, fails ? "FAIL" : "PASS");
  return fails != 0;
}
