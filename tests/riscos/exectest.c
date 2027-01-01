/* Copyright (c) 2026-2027 Andrew Youll.  */
/* exectest: code run from memory the program allocated (issue 9, from David
   Sharp: a JIT's code in a malloc block hung when the block came from
   UnixLib's own mmap pages), and a jump to memory that can't be executed.

   exectest          everything below but "fatal"
   exectest malloc   code run in malloc blocks of 1 KB to 8 MB, from the
		     heap and from UnixLib's mmap pages, new and used before
   exectest map      the same in read/write, read/write/execute and
		     read/execute maps, and after mprotect
   exectest fault    a jump to a page without execute access: SIGSEGV, with
		     the pc, and the handler can carry on
   exectest rw       a jump to a read/write page with that handler: it runs
   exectest stack    code on stacks and in static data
   exectest fatal    "fault" with no handler: must end with a report

   A jump to memory that can't be executed hung a program for good at one
   time.  Before each, with MWC loaded, a thread on another core waits 3 s;
   if the jump hasn't come back it gives the page execute access, so the
   program (and the desktop) carries on, and the test says HUNG.  The jumps of
   "fault" and "fatal" aren't made without such a thread.  Must print PASS.  */
#define _GNU_SOURCE
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>
#include <kernel.h>
#include <swis.h>
#include "onlinux.h"

/* A small heap, so that malloc soon takes UnixLib's mmap pages.  */
int __dynamic_da_max_size = 4 * 1024 * 1024;
const char * const __dynamic_da_name = "ExecTest Heap";

extern int __pmp_mmap_holds (const void *addr, size_t len);

static int bad, have_mwc;
static int armeabi;	/* UnixLib$MMap armeabi: ARMEABISupport's maps */
static volatile int hung, done_jump, watching;
static volatile unsigned faults, fault_pc, fault_addr;
static unsigned *page;
static volatile unsigned *entries;	/* the prefetch abort handler's count */

static void
say (int cond, const char *what)
{
  printf ("%-64s %s\n", what, cond ? "ok" : "WRONG");
  fflush (stdout);
  if (!cond)
    bad = 1;
}

/* No SWI on a thread of another core, so it works while core 0 is stuck.  */
static long long
ns (void)
{
  struct timespec t;
  clock_gettime (CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1000000000LL + t.tv_nsec;
}

/* Is this thread on another core?  (Its thread register is its own; core 0
   has one for all.)  */
extern int __ul_mwc_tpreg;
static int
on_worker (void)
{
  void *tp = NULL;
  if (__ul_mwc_tpreg == 0)
    __asm__ volatile ("mrc p15, 0, %0, c13, c0, 3" : "=r" (tp));
  else if (__ul_mwc_tpreg > 0)
    __asm__ volatile ("mrc p15, 0, %0, c13, c0, 2" : "=r" (tp));
  return tp == (void *) pthread_self ();
}

/* What core 0 is doing, seen from the worker with loads only.  */
extern unsigned int __ul_cb_stats[8];	/* callbacks; not switched; -; pc */
static struct { unsigned cb, quick, pc, entries, lr; } seen[3];
static void
look (int i)
{
  seen[i].cb = __ul_cb_stats[0];
  seen[i].quick = __ul_cb_stats[1];
  seen[i].pc = __ul_cb_stats[3];
  seen[i].entries = entries ? entries[0] : 0;
  seen[i].lr = entries ? entries[1] : 0;
}

static volatile int rescue_rc;
static void *
rescue (void *arg)
{
  (void) arg;
  if (!on_worker ())
    return NULL;			/* watching stays 0 */
  look (0);
  long long t0 = ns ();
  watching = 1;
  int mid = 0;
  while (!done_jump && ns () - t0 < 3000000000LL)
    if (!mid && ns () - t0 > 1000000000LL)
      look (1), mid = 1;
  if (!done_jump)
    {
      look (2);
      hung = 1;
      for (int i = 0; i < 5; i++)
	if ((rescue_rc = mprotect (page, 4096, PROT_READ | PROT_WRITE
				   | PROT_EXEC)) == 0)
	  break;
    }
  return NULL;
}

/* A count in front of the prefetch abort environment handler, in the RMA:
   does RISC OS call it, how often, and for which address?  */
static void *old_handler, *old_r12;
static unsigned *stub;
static void
count_entries (void)
{
  static const unsigned code[] = {
    0xE92D0003,			/* push {r0, r1} */
    0xE59F1018,			/* ldr r1, [pc, #24]	-> word 9 */
    0xE5910000,			/* ldr r0, [r1] */
    0xE2800001,			/* add r0, r0, #1 */
    0xE5810000,			/* str r0, [r1] */
    0xE581E004,			/* str lr, [r1, #4] */
    0xE8BD0003,			/* pop {r0, r1} */
    0xE51FF004,			/* ldr pc, [pc, #-4]	-> word 8 */
    0, 0, 0, 0 };
  if (_swix (OS_Module, _IN (0) | _IN (3) | _OUT (2), 6, sizeof code, &stub))
    return;
  if (_swix (OS_ChangeEnvironment, _INR (0, 3) | _OUTR (1, 2), 2, 0, 0, 0,
	     &old_handler, &old_r12))
    return;
  memcpy (stub, code, sizeof code);
  stub[8] = (unsigned) old_handler;
  stub[9] = (unsigned) (stub + 10);
  entries = stub + 10;
  _swix (OS_SynchroniseCodeAreas, _INR (0, 2), 1, stub, stub + 11);
  _swix (OS_ChangeEnvironment, _INR (0, 3), 2, stub, old_r12, 0);
}

static void
uncount_entries (void)
{
  if (!entries)
    return;
  _swix (OS_ChangeEnvironment, _INR (0, 3), 2, old_handler, old_r12, 0);
  entries = NULL;
  _swix (OS_Module, _IN (0) | _IN (2), 7, stub);
}

static void
put_code (unsigned *at, int value)
{
  at[0] = 0xE3A00000u | value;		/* mov r0, #value */
  at[1] = 0xE12FFF1Eu;			/* bx lr */
  __builtin___clear_cache ((char *) at, (char *) (at + 2));
}

/* A jump, watched from another core if there is one.  MUST: not made if
   it isn't watched (-1).  */
static int
watched_jump (unsigned *at, int must)
{
  page = (unsigned *) ((unsigned) at & ~4095u);
  hung = done_jump = watching = 0;
  pthread_t t;
  pthread_attr_t a;
  pthread_attr_init (&a);
  pthread_attr_setmwc_np (&a, 1);
  int have = have_mwc && pthread_create (&t, &a, rescue, NULL) == 0;
  if (have)
    {
      long long t0 = ns ();
      while (!watching && ns () - t0 < 1000000000LL)
	;
    }
  int r = -1;
  if (watching || !must)
    r = ((int (*) (void)) at) ();
  else
    printf ("  (not tried: nothing on another core to rescue it)\n");
  done_jump = 1;
  if (have)
    pthread_join (t, NULL);
  if (hung)
    {
      printf ("  HUNG; mprotect on another core gave %d.  Core 0, 0, 1 and"
	      " 3 s in:\n", rescue_rc);
      for (int i = 0; i < 3; i++)
	printf ("    callbacks %u, in code outside the slot %u (pc &%08X);"
		" abort handler calls %u (lr &%08X)\n", seen[i].cb,
		seen[i].quick, seen[i].pc, seen[i].entries, seen[i].lr);
      fflush (stdout);
    }
  return r;
}

static int
try_code (const char *what, unsigned *at, int value)
{
  put_code (at, value);
  int r = watched_jump (at, 0);
  char line[100];
  snprintf (line, sizeof line, "%s%s", what,
	    hung ? ": HUNG, rescued" : "");
  say (r == value && !hung, line);
  return r == value && !hung;
}

static void
malloc_part (void)
{
  static const unsigned kb[] = { 1, 60, 65, 200, 1400, 8192 };
  void *keep[64];
  int n = 0, mapped = 0;
  for (int pass = 0; pass < 2; pass++)
    for (unsigned i = 0; i < sizeof kb / sizeof kb[0]; i++)
      {
	/* Until one comes from the mmap pages, or 6 have been made.  */
	for (int k = 0; k < 6 && n < 64; k++)
	  {
	    unsigned *p = malloc (kb[i] * 1024);
	    if (!p)
	      break;
	    keep[n++] = p;
	    int own = __pmp_mmap_holds (p, 4);
	    mapped += own;
	    if (k && !own)
	      continue;
	    char what[80];
	    snprintf (what, sizeof what, "code in malloc (%u KB), %s%s", kb[i],
		      own ? "mmap pages" : "heap",
		      pass ? ", after frees" : "");
	    try_code (what, p + kb[i] * 128, 40 + k);
	    if (own)
	      break;
	  }
	if (i == sizeof kb / sizeof kb[0] - 1)
	  while (n)
	    free (keep[--n]);
      }
  if (!armeabi)
    say (mapped > 0, "blocks came from UnixLib's mmap pages too");
  /* calloc and realloc take the same pages.  */
  unsigned *c = calloc (1, 3 << 20);
  if (c)
    {
      try_code ("code in calloc (3 MB)", c + 5000, 50);
      c = realloc (c, 6 << 20);
      if (c)
	try_code ("code in it after realloc (6 MB)", c + 1200000, 51);
      free (c);
    }
}

static void
map_part (void)
{
  const int f = MAP_PRIVATE | MAP_ANON;
  for (int again = 0; again < 2; again++)
    {
      unsigned *p = mmap (NULL, 65536, PROT_READ | PROT_WRITE, f, -1, 0);
      try_code (again ? "code in a read/write map, pages used before"
		: "code in a read/write map", p + 5000, 60);
      mprotect (p, 65536, PROT_READ | PROT_EXEC);
      say (watched_jump (p + 5000, 0) == 60 && !hung,
	   "  and after mprotect to read/execute");
      mprotect (p, 65536, PROT_READ | PROT_WRITE);
      try_code ("  and back to read/write", p + 5000, 61);
      munmap (p, 65536);
      p = mmap (NULL, 65536, PROT_READ | PROT_WRITE | PROT_EXEC, f, -1, 0);
      try_code ("code in a read/write/execute map", p + 5000, 62);
      munmap (p, 65536);
    }
}

static void
handler (int sig, siginfo_t *si, void *ctx)
{
  struct sigcontext *uc = ctx;
  (void) sig;
  faults++;
  fault_pc = uc->arm_pc;
  fault_addr = (unsigned) si->si_addr;
  uc->arm_r0 = 7;
  uc->arm_pc = uc->arm_lr;
}

static void
fault_one (const char *what, unsigned *at)
{
  char line[120];
  faults = 0;
  unsigned e0 = entries ? *entries : 0;
  int r = watched_jump (at, 1);
  printf ("  (returned %d; %u handler calls, pc &%08X, address &%08X, want"
	  " &%08X; RISC OS called the prefetch abort handler %u times)\n", r,
	  faults, fault_pc, fault_addr, (unsigned) at,
	  entries ? *entries - e0 : 0);
  snprintf (line, sizeof line, "jump to %s%s", what,
	    hung ? ": HUNG, rescued" : ": SIGSEGV, carried on");
  say (!hung && r == 7 && faults == 1 && fault_pc == (unsigned) at
       && fault_addr == (unsigned) at, line);
}

static void
fault_part (void)
{
  const int f = MAP_PRIVATE | MAP_ANON;
  if (armeabi)
    {
      /* On the Pi 4 a jump to its PROT_NONE page ended in an illegal
	 instruction in SVC mode, and the program hung on its way out.  */
      printf ("(the fault part isn't for ARMEABISupport's maps)\n");
      return;
    }
  struct sigaction sa, old;
  memset (&sa, 0, sizeof sa);
  sa.sa_sigaction = handler;
  sa.sa_flags = SA_SIGINFO;
  sigaction (SIGSEGV, &sa, &old);
  count_entries ();
  unsigned *p = mmap (NULL, 4096, PROT_READ | PROT_WRITE, f, -1, 0);
  put_code (p + 4, 42);
  mprotect (p, 4096, PROT_NONE);
  fault_one ("a PROT_NONE page", p + 4);
  for (int i = 0; i < 3 && !hung; i++)
    {
      mprotect (p, 4096, PROT_READ);
      fault_one ("a read-only page", p + 4);
    }
  uncount_entries ();
  munmap (p, 4096);
  sigaction (SIGSEGV, &old, NULL);
}

/* A page that can be written but not executed, which UnixLib no longer
   makes (P198): RISC OS 5 tries the jump again for ever and never calls the
   handler.  With an older UnixLib this shows that; now it must run.  */
static void
rw_part (void)
{
  struct sigaction sa, old;
  memset (&sa, 0, sizeof sa);
  sa.sa_sigaction = handler;
  sa.sa_flags = SA_SIGINFO;
  sigaction (SIGSEGV, &sa, &old);
  count_entries ();
  faults = 0;
  unsigned *p = mmap (NULL, 4096, PROT_READ | PROT_WRITE,
		      MAP_PRIVATE | MAP_ANON, -1, 0);
  put_code (p + 4, 42);
  int r = watched_jump (p + 4, 1);
  printf ("  (returned %d; %u handler calls; RISC OS called the prefetch"
	  " abort handler %u times)\n", r, faults, entries ? *entries : 0);
  say (r == 42 && !hung, "jump to a read/write page, with a handler");
  uncount_entries ();
  munmap (p, 4096);
  sigaction (SIGSEGV, &old, NULL);
}

/* Code on a stack (GCC's nested functions need it) and in static data.
   Not rescued if it hangs: mprotect can't change these.  */
static int
on_stack (int value)
{
  unsigned code[2];
  put_code (code, value);
  __asm__ volatile ("" : : "r" (code) : "memory");
  return ((int (*) (void)) code) ();
}

static void *
stack_thread (void *arg)
{
  return (void *) (on_stack ((int) arg) + (on_worker () ? 100 : 0));
}

static void
stack_part (void)
{
  static unsigned data[2];
  puts ("code in static data:"), fflush (stdout);
  put_code (data, 70);
  say (((int (*) (void)) data) () == 70, "code in static data");
  puts ("code on the main stack:"), fflush (stdout);
  say (on_stack (71) == 71, "code on the main stack");
  for (int k = 0; k <= have_mwc; k++)
    {
      printf ("code on a thread's stack, %s:\n",
	      k ? "another core" : "this core");
      fflush (stdout);
      pthread_t t;
      pthread_attr_t a;
      void *r = NULL;
      pthread_attr_init (&a);
      pthread_attr_setmwc_np (&a, k);
      pthread_create (&t, &a, stack_thread, (void *) 72);
      pthread_join (t, &r);
      say ((int) r == 72 + 100 * k, "code on a thread's stack");
    }
}

static void
fatal_part (void)
{
  unsigned *p = mmap (NULL, 4096, PROT_READ | PROT_WRITE,
		      MAP_PRIVATE | MAP_ANON, -1, 0);
  put_code (p + 4, 42);
  mprotect (p, 4096, PROT_READ);
  printf ("jumping to &%08X, a read-only page, with no handler: a report"
	  " must follow\n", (unsigned) (p + 4));
  fflush (stdout);
  int r = watched_jump (p + 4, 1);
  printf ("returned %d%s\nFAIL\n", r, hung ? ": HUNG, rescued" : "");
}

int
main (int argc, char **argv)
{
  const char *part = argc > 1 ? argv[1] : "";
  if (on_linux ())
    printf ("(RISC OS on Linux)\n");
  have_mwc = _swix (OS_SWINumberFromString, _IN (1) | _OUT (0), "MWC_Info",
		    &(int){0}) == NULL;
  if (!have_mwc)
    printf ("(MWC isn't loaded: nothing can rescue a jump that hangs)\n");
  const char *how = getenv ("UnixLib$MMap");
  armeabi = how && !strcmp (how, "armeabi");
  if (!strcmp (part, "fatal"))
    {
      fatal_part ();
      return 1;
    }
  if (!*part || !strcmp (part, "malloc"))
    malloc_part ();
  if (!*part || !strcmp (part, "map"))
    map_part ();
  if (!*part || !strcmp (part, "fault"))
    fault_part ();
  if (!*part || !strcmp (part, "rw"))
    rw_part ();
  if (!*part || !strcmp (part, "stack"))
    stack_part ();
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}
