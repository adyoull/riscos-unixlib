/* Copyright (c) 2027 Andrew Youll.  */
/* exmontest: a thread switch on this core, and the return from a signal
   handler, must clear the processor's exclusive monitor (P200, from Strada).

   A thread reads a word with LDREX and is then held up, before its STREX,
   until other code has changed the word and done another LDREX with no
   STREX, as every compare-and-swap that fails does.  If the monitor is left
   set, the first thread's STREX succeeds and the change is lost.  The STREX
   must fail.  The last LDREX is of the same word, or of another one (whether
   an STREX then succeeds is up to the processor).

   The other code is: 1, a thread on the same core; 2, a SIGSEGV handler,
   entered from a load between the two; 3, a SIGALRM handler (not in a task
   window or a Wimp task, where there is no interval timer).
   Must print PASS.  A PASS with an older UnixLib means that the processor
   (any ARMv8 one) or RISC OS clears the monitor itself.  */
#define _GNU_SOURCE
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/time.h>
#include <time.h>
#include <ucontext.h>

static volatile unsigned word __attribute__ ((aligned (64)));
static volatile unsigned other __attribute__ ((aligned (64)));
static volatile unsigned turn_a __attribute__ ((aligned (64)));
static volatile unsigned turn_b __attribute__ ((aligned (64)));
static volatile unsigned *volatile last;	/* the last LDREX's word */
static volatile int stop;

/* Change the word, say so, then leave the monitor set.  */
static inline __attribute__ ((always_inline)) void
change (void)
{
  __atomic_fetch_add (&word, 1, __ATOMIC_SEQ_CST);
  unsigned v;
  __asm__ volatile ("str %1, [%2]\n\t"
		    "ldrex %0, [%3]"
		    : "=&r" (v) : "r" (turn_b + 1), "r" (&turn_b), "r" (last)
		    : "memory");
}

static void *
thread_b (void *arg)
{
  (void) arg;
  unsigned seen = 0;
  while (!stop)
    {
      while (turn_a == seen && !stop)	/* plain loads only */
	;
      seen = turn_a;
      change ();
    }
  return NULL;
}

/* LDREX, wait until turn_b isn't WAS (SPINS loads at most), STREX.  0 if the
   STREX succeeded, 1 if it failed, 2 if turn_b never changed, 3 if it had
   before the LDREX (not counted).  */
static int __attribute__ ((noinline))
held_up (unsigned was, unsigned spins)
{
  unsigned old, t, fail;
  __asm__ volatile ("ldrex %0, [%3]\n\t"
		    "ldr %1, [%4]\n\t"
		    "cmp %1, %5\n\t"
		    "movne %2, #3\n\t"
		    "bne 3f\n"
		    "1:	ldr %1, [%4]\n\t"
		    "cmp %1, %5\n\t"
		    "bne 2f\n\t"
		    "subs %6, %6, #1\n\t"
		    "bne 1b\n\t"
		    "mov %2, #2\n\t"
		    "b 3f\n"
		    "2:	add %0, %0, #1\n\t"
		    "strex %2, %0, [%3]\n"
		    "3:\n"
		    : "=&r" (old), "=&r" (t), "=&r" (fail)
		    : "r" (&word), "r" (&turn_b), "r" (was), "r" (spins)
		    : "cc", "memory");
  return fail;
}

static int bad;

static void
report (const char *what, int n, const int *got, unsigned changes)
{
  int wrong = got[0] || got[1] < n / 2;
  printf ("%s, last LDREX of %s word: of %d, STREX failed, as it should, %d;"
	  " succeeded, a change lost, %d; not counted %d\n", what,
	  last == &word ? "the same" : "another", n, got[1], got[0],
	  got[2] + got[3]);
  /* The same told from the word itself.  */
  printf ("  the word is %u, %u changes were made: %s\n", word, changes,
	  wrong ? "WRONG" : "ok");
  fflush (stdout);
  bad |= wrong;
}

static void
by_thread (void)
{
  pthread_t t;
  pthread_attr_t a;
  pthread_attr_init (&a);
  pthread_attr_setmwc_np (&a, 0);	/* on this core */
  stop = 0;
  word = turn_a = turn_b = 0;
  if (pthread_create (&t, &a, thread_b, NULL))
    {
      printf ("no thread: WRONG\n");
      bad = 1;
      return;
    }
  int got[4] = { 0, 0, 0, 0 };
  for (int i = 0; i < 100; i++)
    {
      unsigned was = turn_b;
      turn_a++;
      got[held_up (was, 200000000)]++;
      while (turn_b == was)
	;
    }
  stop = 1;
  pthread_join (t, NULL);
  report ("thread switch", 100, got, turn_b + got[0]);
}

static void
on_segv (int sig, siginfo_t *si, void *ctx)
{
  (void) sig;
  (void) si;
  struct sigcontext *uc = ctx;
  change ();
  uc->arm_pc += 4;
}

static int __attribute__ ((noinline))
faulted (volatile unsigned *nowhere)
{
  unsigned old, t, fail;
  __asm__ volatile ("ldrex %0, [%3]\n\t"
		    "ldr %1, [%4]\n\t"		/* the fault */
		    "add %0, %0, #1\n\t"
		    "strex %2, %0, [%3]\n\t"
		    : "=&r" (old), "=&r" (t), "=&r" (fail)
		    : "r" (&word), "r" (nowhere) : "memory");
  return fail;
}

static void
by_fault (void)
{
  struct sigaction sa;
  memset (&sa, 0, sizeof sa);
  sa.sa_sigaction = on_segv;
  sa.sa_flags = SA_SIGINFO;
  sigaction (SIGSEGV, &sa, NULL);
  void *p = mmap (NULL, 4096, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);
  int got[4] = { 0, 0, 0, 0 };
  word = turn_b = 0;
  for (int i = 0; i < 1000; i++)
    got[faulted (p)]++;
  report ("SIGSEGV handler", 1000, got, turn_b + got[0]);
}

static void
on_alarm (int sig)
{
  (void) sig;
  change ();
}

static void
by_alarm (void)
{
  struct sigaction sa;
  memset (&sa, 0, sizeof sa);
  sa.sa_handler = on_alarm;
  sigaction (SIGALRM, &sa, NULL);
  int got[4] = { 0, 0, 0, 0 };
  word = turn_b = 0;
  for (int i = 0; i < 100; i++)
    {
      unsigned was = turn_b;
      struct itimerval it = { { 0, 0 }, { 0, 20000 } };
      if (setitimer (ITIMER_REAL, &it, NULL))
	{
	  printf ("SIGALRM handler: no interval timer here; not tried\n");
	  return;
	}
      got[held_up (was, 200000000)]++;
    }
  report ("SIGALRM handler", 100, got, turn_b + got[0]);
}

int
main (void)
{
  for (int k = 0; k < 2; k++)
    {
      last = k ? &other : &word;
      by_fault ();
      by_alarm ();
      by_thread ();
    }
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}
