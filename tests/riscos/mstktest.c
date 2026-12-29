/* Copyright (c) 2026 Andrew Youll.  */
/* mstktest: a thread for another core gets its whole stack mapped when it
   is created (5.0.3.13, P15; from P16 an mmap stack with a guard page).
   Also (P16): pthread_getattr_np describes the stack and its guard page;
   the guard page is PROT_NONE (asked of ARMEABISupport, not touched:
   ARMEABISupport 1.08 crashes on a protection fault in an mmap block
   unless the Reporter module is loaded, MODIFICATIONS P16); a stack too
   big for memory gives EAGAIN, not an abort; 200 threads with 8 MB stacks
   one after another (1.6 GB if the stacks weren't given back).
   From P17 (gate 5) an asked-for thread runs on a worker core.
   ARMEABISupport maps a thread stack a page at a time, by handling the
   abort when a page is first touched.  So reading 200 untouched pages deep
   in an ordinary thread's stack costs an abort each (microseconds), while
   in a thread asked for MWC (with MWC loaded) the pages are already mapped
   and each read is an ordinary load.  The thread runs on this core either
   way in 5.0.3.13.  Also: the cost of creating such a thread, and that it
   runs, uses its stack and joins.  Must print PASS.  */
#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <errno.h>
#include <sys/mman.h>
#include <swis.h>
#include "onlinux.h"

/* incl-local/internal/mwc.h (keep in step) */
struct __ul_mwc
{
  int asked, present, env_read, env;
  unsigned int version, workers, freq, cnt_lo, cnt_hi, cs;
  int reg;
  unsigned int chunk, level;
};
extern struct __ul_mwc __ul_mwc;
extern int __ul_mwc_detect (const char *info_name);
extern int __ul_commit_stack (void *handle);

extern int __pmp_mmap_holds (const void *addr, size_t len);

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c) && fails++ < 10) { printf ("WRONG: " __VA_ARGS__); putchar ('\n'); } } while (0)

static long long
now_ns (void)
{
  struct timespec ts;
  clock_gettime (CLOCK_MONOTONIC, &ts);
  return ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

#define PAGES 200

/* Read a byte from each of PAGES pages starting 64 KB below this frame
   (untouched so far: the thread has only just started); return the time
   per page in ns.  Then use a little of the stack properly.  */
static void *
probe (void *arg)
{
  (void) arg;
  char here;
  unsigned int top = ((unsigned int) &here & ~0xFFFu) - 64 * 1024;
  volatile unsigned int sum = 0;
  long long t0 = now_ns ();
  for (int i = 0; i < PAGES; i++)
    sum += *(volatile unsigned char *) (top - i * 0x1000);
  long long t1 = now_ns ();
  char buf[4096];
  memset (buf, 7, sizeof buf);
  sum += buf[100];
  return (void *) (int) ((t1 - t0) / PAGES);
}

static int
run (int ask, long long *create_ns)
{
  pthread_attr_t a;
  pthread_t t;
  void *r = (void *) -1;
  pthread_attr_init (&a);
  pthread_attr_setmwc_np (&a, ask);
  long long t0 = now_ns ();
  int e = pthread_create (&t, &a, probe, NULL);
  *create_ns = now_ns () - t0;
  CHECK (e == 0 && pthread_join (t, &r) == 0, "%s thread ran and joined", ask ? "asked" : "ordinary");
  pthread_attr_destroy (&a);
  return (int) r;
}

static volatile int release;
static void *wait_release (void *a) { (void) a; while (!release) usleep (5000); return (void *) 3; }
static void *nothing (void *a) { return a; }

/* The protection ARMEABISupport records for the page at P
   (MMapOp GET_PROT, 1.07 and later), or -1.  */
static int
page_prot (const void *p)
{
  int prot;
  if (_swix (ARMEABISupport_MMapOp, _INR(0,1) | _OUT(0), 6, p, &prot))
    return -1;
  return prot;
}

int
main (void)
{
  int present = __ul_mwc_detect ("MWC_Info");
  memset (&__ul_mwc, 0, sizeof __ul_mwc);	/* pthread_create looks again */
  printf ("MWC %s\n", present ? "present: an asked-for thread's stack should be mapped at creation"
			      : "not present: no stack is mapped early");

  CHECK (__ul_commit_stack (NULL) == -1, "a bad stack handle: -1");

  long long c_plain, c_asked;
  int plain = run (0, &c_plain);
  int asked = run (1, &c_asked);
  int plain2 = run (0, &c_plain);
  printf ("reading %d deep stack pages: ordinary thread %d and %d ns a page, asked-for thread %d ns a page\n",
	  PAGES, plain, plain2, asked);
  printf ("pthread_create: ordinary %lld us, asked-for %lld us\n", c_plain / 1000, c_asked / 1000);

  /* An ordinary thread's first touches abort (several us each); mapped
     pages are ordinary loads (well under 1 us).  */
  if (present && on_linux ())
    /* There the thread is in another Linux process, which maps each page
       (it has its memory already) as it's first touched.  */
    CHECK (plain > 5 * asked && plain2 > 5 * asked,
	   "asked-for thread's pages have their memory already (%d ns), ordinary thread's get it on first touch (%d, %d ns)",
	   asked, plain, plain2);
  else if (present)
    CHECK (asked < 500 && plain > 10 * (asked + 1) && plain2 > 10 * (asked + 1),
	   "asked-for thread's pages already mapped (%d ns), ordinary thread's mapped on first touch (%d, %d ns)",
	   asked, plain, plain2);
  else
    CHECK (asked > 500 && plain > 500, "without MWC, an asked-for thread is ordinary (%d ns, %d ns)", asked, plain);

  /* P16: the stack's description and its guard page.  */
  if (present)
    {
      pthread_attr_t a, got;
      pthread_t t;
      void *r = NULL;
      pthread_attr_init (&a);
      pthread_attr_setmwc_np (&a, 1);
      release = 0;
      CHECK (pthread_create (&t, &a, wait_release, NULL) == 0, "asked-for thread made");
      CHECK (pthread_getattr_np (t, &got) == 0 && got.guardsize == 4096 && got.stacksize >= 1024 * 1024
	     && ((unsigned) got.stackaddr & 0xFFF) == 0,
	     "getattr_np: stack %p, %u bytes, guard %u", got.stackaddr, (unsigned) got.stacksize, (unsigned) got.guardsize);
      unsigned char *lo = got.stackaddr;
      volatile unsigned char sink = *(volatile unsigned char *) lo;
      (void) sink;
      CHECK (1, "the lowest usable stack page reads");
      /* In UnixLib's own mmap area, guard page and all (the guard itself
	 is tested by mwcruntest fault).  From ARMEABISupport, if ours
	 couldn't: as it records them, the stack read/write, the guard page
	 no access.  */
      if (__pmp_mmap_holds (lo - 4096, 8192))
	CHECK (page_prot (lo) == -1 && page_prot (lo - 4096) == -1,
	       "the stack is in UnixLib's own area, not ARMEABISupport's");
      else
	{
	  int p_lo = page_prot (lo), p_guard = page_prot (lo - 4096);
	  printf ("protection as ARMEABISupport reports it: stack page %d, guard page %d\n", p_lo, p_guard);
	  CHECK ((p_lo & (PROT_READ | PROT_WRITE)) == (PROT_READ | PROT_WRITE) && p_guard == PROT_NONE,
		 "stack read/write, guard page PROT_NONE (%d, %d)", p_lo, p_guard);
	}
      release = 1;
      CHECK (pthread_join (t, &r) == 0 && r == (void *) 3, "the thread ran on and joined");
      /* Its stack is given back once it has been joined (P17: it ran on
	 another core; MWC 0.02 confirms unmapping then is safe).  */
      usleep (50000);
      CHECK (page_prot (lo) == -1, "the joined thread's stack is given back (%d)", page_prot (lo));

      /* Too big for memory: EAGAIN, not an abort.  */
      pthread_attr_setstacksize (&a, 0xF0000000u);
      int e = pthread_create (&t, &a, nothing, NULL);
      CHECK (e == EAGAIN, "a 3.75 GB stack: EAGAIN (%d)", e);
      if (e == 0)
	pthread_join (t, NULL);
      pthread_attr_setstacksize (&a, (size_t) -1);
      e = pthread_create (&t, &a, nothing, NULL);
      CHECK (e == EAGAIN, "a stack of SIZE_MAX: EAGAIN, not one page (%d)", e);
      if (e == 0)
	pthread_join (t, NULL);

      /* Stacks given back: 200 threads with 8 MB stacks, one at a time.  */
      pthread_attr_setstacksize (&a, 8u * 1024 * 1024);
      int made = 0;
      long long t0 = now_ns ();
      for (int i = 0; i < 200; i++)
	{
	  if (pthread_create (&t, &a, nothing, NULL) != 0)
	    break;
	  pthread_join (t, NULL);
	  made++;
	}
      long long t1 = now_ns ();
      CHECK (made == 200, "200 threads with 8 MB stacks one after another (%d made)", made);
      printf ("an asked-for thread with an 8 MB stack: %lld us to make and join\n", (t1 - t0) / 1000 / (made ? made : 1));
      pthread_attr_destroy (&a);
    }

  printf ("%d checks, %d wrong\n%s\n", checks, fails, fails ? "FAIL" : "PASS");
  return fails != 0;
}
