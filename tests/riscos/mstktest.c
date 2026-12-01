/* mstktest: a thread for another core gets its whole stack mapped when it
   is created (5.0.3.13, P15).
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
#include <time.h>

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
  if (present)
    CHECK (asked < 500 && plain > 10 * (asked + 1) && plain2 > 10 * (asked + 1),
	   "asked-for thread's pages already mapped (%d ns), ordinary thread's mapped on first touch (%d, %d ns)",
	   asked, plain, plain2);
  else
    CHECK (asked > 500 && plain > 500, "without MWC, an asked-for thread is ordinary (%d ns, %d ns)", asked, plain);

  printf ("%d checks, %d wrong\n%s\n", checks, fails, fails ? "FAIL" : "PASS");
  return fails != 0;
}
