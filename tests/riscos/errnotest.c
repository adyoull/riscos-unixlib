/* Copyright (c) 2026 Andrew Youll.  */
/* errnotest: errno through __errno_location () (5.0.3.13, P13).
   - errno set by a failing call is seen by the macro and by the old
     global (what programs built with older headers read);
   - each thread keeps its own errno across preemptive switches on the
     program's core (the switcher saves and restores the global);
   - pthread_self () is unchanged;
   - the identity helper's register reads are safe in user mode on RISC
     OS (TPIDRURO and TPIDRURW read 0 on the program's core), and with
     MWC's register selected the results are the same as without.
   Must print PASS.  */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c) && fails++ < 10) { printf ("WRONG: " __VA_ARGS__); putchar ('\n'); } } while (0)

/* What a program built with the old <errno.h> does.  */
#undef errno
extern int errno;
static int old_errno (void) { return errno; }
static void old_set_errno (int v) { errno = v; }
static int *old_errno_addr (void) { return &errno; }
#define errno (*__errno_location ())

extern int __ul_mwc_tpreg;

static unsigned tpidruro (void) { unsigned v; __asm__ volatile ("mrc p15, 0, %0, c13, c0, 3" : "=r" (v)); return v; }
static unsigned tpidrurw (void) { unsigned v; __asm__ volatile ("mrc p15, 0, %0, c13, c0, 2" : "=r" (v)); return v; }
/* TPIDRURW is writable in user mode: used to act as MWC would for a
   thread on another core.  */
static void set_tpidrurw (void *v) { __asm__ volatile ("mcr p15, 0, %0, c13, c0, 2" : : "r" (v) : "memory"); }

/* Called through a volatile pointer, so __errno_location's
   __attribute__ ((const)) can't let the compiler skip the calls.  */
static int *(*volatile loc) (void) = __errno_location;

/* The layout the library uses (incl-local/pthread.h): thread_errno is the
   fourth word of struct __pthread_thread.  */
#define THREAD_ERRNO(t) ((int *) (t) + 3)

static volatile int go;
static pthread_t seen[2];

static void *
worker (void *arg)
{
  int mine = (int) arg;
  seen[mine == 2000] = pthread_self ();
  while (!go)
    ;
  /* Set errno, then spin across several 2 cs ticks (the other thread
     sets its own meanwhile), and check it's still ours.  */
  int bad = 0;
  for (int round = 0; round < 40; round++)
    {
      errno = mine + round;
      clock_t until = clock () + 3;
      while (clock () < until)
	;
      if (errno != mine + round || old_errno () != mine + round)
	bad++;
    }
  return (void *) bad;
}

static void
run_checks (const char *how)
{
  /* 1. A failing call.  */
  errno = 0;
  int fd = open ("<Wimp$ScrapDir>.no.such.file.errnotest", O_RDONLY);
  CHECK (fd == -1 && errno == ENOENT, "%s: open sets errno to ENOENT (%d)", how, errno);
  CHECK (old_errno () == errno, "%s: the old global matches the macro", how);
  old_set_errno (EINVAL);
  CHECK (errno == EINVAL, "%s: a write to the old global is seen by the macro", how);
  CHECK (loc () == old_errno_addr (), "%s: __errno_location is the global errno", how);

  /* 2. Two threads, each with its own errno, preempted.  */
  pthread_t a, b;
  void *ra, *rb;
  go = 0;
  pthread_create (&a, NULL, worker, (void *) 1000);
  pthread_create (&b, NULL, worker, (void *) 2000);
  go = 1;
  pthread_join (a, &ra);
  pthread_join (b, &rb);
  CHECK (ra == 0 && rb == 0, "%s: each thread kept its errno (%d, %d rounds wrong)", how, (int) ra, (int) rb);

  /* 3. pthread_self in each thread is the id pthread_create gave.  */
  CHECK (seen[0] == a && seen[1] == b, "%s: pthread_self in the threads", how);
}

int
main (void)
{
  unsigned ro = tpidruro (), rw = tpidrurw ();
  printf ("TPIDRURO %08x, TPIDRURW %08x\n", ro, rw);
  run_checks ("no MWC");
  if (ro == 0)
    {
      __ul_mwc_tpreg = 0;
      run_checks ("TPIDRURO selected");
    }
  else
    printf ("TPIDRURO isn't 0 here: not selecting it\n");
  if (rw == 0)
    {
      __ul_mwc_tpreg = 1;
      run_checks ("TPIDRURW selected");
    }
  else
    printf ("TPIDRURW isn't 0 here: not selecting it\n");
  /* As on another core: TPIDRURW holds a thread's pointer.  Only the
     main thread runs here, so a switch in between is harmless.  */
  if (rw == 0)
    {
      pthread_t me = pthread_self ();
      __ul_mwc_tpreg = 1;
      set_tpidrurw (me);
      int *where = loc ();
      *where = 77;
      CHECK (where == THREAD_ERRNO (me), "the register's thread: its own thread_errno");
      CHECK (pthread_self () == me, "the register's thread: pthread_self");
      CHECK (where != old_errno_addr () && old_errno () != 77, "the register's thread: not the global");
      set_tpidrurw (0);
      CHECK (loc () == old_errno_addr (), "register 0 again: the global");
    }
  __ul_mwc_tpreg = -1;

  /* The cost of one __errno_location call (through a pointer, so not
     hoisted; code using errno gets one call per function, usually).  */
  clock_t t0 = clock ();
  volatile int sink = 0;
  for (int i = 0; i < 1000000; i++)
    sink += *loc ();
  clock_t t1 = clock ();
  /* A million rounds: each centisecond is 10 ns a round.  */
  printf ("__errno_location call: %d ns\n", (int) (t1 - t0) * 10);
  printf ("%d checks, %d wrong\n%s\n", checks, fails, fails ? "FAIL" : "PASS");
  return fails != 0;
}
