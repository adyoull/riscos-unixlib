/* PerfTest: P136-P139 (5.0.3.15): checks and timings.
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   perftest [getenv|mutex|read|sleep|all]   (default all)

   getenv  RISC OS variables of every kind and length read by getenv, on
	   core 0 and on a thread asked for another core (P138: one
	   OS_ReadVarVal for a short value); 2000 reads timed on each.
   mutex   a recursive mutex 1000 deep, then four threads (two asked for
	   another core) taking one 3 deep 20000 times each (P139).
   read    2000 lseek + read into a buffer on the thread's own stack, on
	   core 0 and on an MWC-asked thread (P136: no StackOp for the
	   thread's own stack; *MWCInfo shows the SWIs).
   sleep   usleep, nanosleep and sleep timed with a thread started (P137:
	   a core-0 sleep is a timed wait in a Wimp task, e.g. a
	   TaskWindow).  Each must last at least what was asked and not
	   more than 30 ms over (60 ms for sleep (1)).

   alloc   (5.0.3.15-rc2) 1 MB malloc + free and calloc + free, 200 each,
	   timed; calloc's memory is checked zero (P152); aligned_alloc and
	   posix_memalign (P142); qsort_r of 300,000 ints (P141).
   numeric (rc2) strtod and printf ("%.17g") round trips of 20,000
	   values on four threads at once, two asked for other cores (P140);
	   sqrt and hypot results (P154).
   sem     (rc2) 100,000 sem_post with nobody waiting, and sem_trywait,
	   timed (P153); a ping-pong between two threads.

   mzero   (rc4, P158) whether a 1 MB malloc reusing freed memory comes
	   back zeroed: "not zeroed" normally (P152), "zeroed" with
	   UnixLib$MallocZero 1.  Prints which; PASS either way.
   zfill   (rc6, for the A9 "write full line of zeros" mode) write
	   bandwidth of an 8 MB buffer, best of 5, in MB/s: memset with
	   0 and with &5A, an STM loop (8 registers, 32 bytes, one cache
	   line on the A9) of zeros and of &5A, and the time of 100 x
	   calloc (1 MB) and 100 x malloc (1 MB) (zeroed by default, P160).
	   Every zero fill is read back: all of it must be 0.  The mode
	   only speeds up zeros, so the &5A figures are the control.
   held    (rc3, P156) a thread on another core that sleeps (usleep, a
	   timed condition wait) while it holds UnixLib's lock must not
	   stop the other threads: they get the lock while it sleeps.
	   Bounded: the old library only makes the waits long.

   Every check prints PASS or FAIL; the last line is "PerfTest: PASS" or
   "PerfTest: FAIL".  */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <math.h>
#include <semaphore.h>
#include <kernel.h>
#include <swis.h>

static int failures;

static void
check (int ok, const char *what)
{
  printf ("%s: %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok)
    failures++;
}

static double
now_ms (void)
{
  struct timespec t;
  clock_gettime (CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
}

static int
run_on (int mwc, void *(*fn) (void *), void *arg)
{
  pthread_attr_t at;
  pthread_t t;
  void *ret = NULL;
  pthread_attr_init (&at);
  pthread_attr_setmwc_np (&at, mwc);
  if (pthread_create (&t, &at, fn, arg) != 0)
    return -1;
  pthread_join (t, &ret);
  return (int) (size_t) ret;
}

/* ---- getenv (P138) ---- */

static char long300[301], exact254[255], exact255[256];

static void
setvar (const char *name, const char *value, int type)
{
  if (value == NULL)
    _swix (OS_SetVarVal, _INR (0, 4), name, NULL, -1, 0, 0);
  else if (type == 1)
    {
      int n = atoi (value);
      _swix (OS_SetVarVal, _INR (0, 4), name, &n, 4, 0, 1);
    }
  else
    _swix (OS_SetVarVal, _INR (0, 4), name, value, strlen (value), 0, type);
}

static int
getenv_checks (const char *where)
{
  struct { const char *name, *want; } c[] = {
    { "PerfT$Short", "hello" },
    { "PerfT$Long", long300 },
    { "PerfT$254", exact254 },
    { "PerfT$255", exact255 },
    { "PerfT$Num", "42" },
    { "PerfT$Macro", "hello!" },
    { "PerfT$Missing", NULL },
  };
  int bad = 0;
  for (unsigned i = 0; i < sizeof c / sizeof c[0]; i++)
    {
      errno = 0;
      const char *v = getenv (c[i].name);
      int ok = c[i].want ? (v && strcmp (v, c[i].want) == 0) : (v == NULL);
      if (c[i].want == NULL && errno != 0)
	ok = 0;
      if (!ok)
	{
	  printf ("  %s: %s gave %.40s%s\n", where, c[i].name,
		  v ? v : "(null)", v && strlen (v) > 40 ? "..." : "");
	  bad++;
	}
    }
  double t0 = now_ms ();
  for (int i = 0; i < 2000; i++)
    if (getenv ("PerfT$Short") == NULL)
      bad++;
  printf ("  %s: 2000 getenv (\"PerfT$Short\") in %.1f ms\n", where,
	  now_ms () - t0);
  return bad;
}

static void *
getenv_thread (void *arg)
{
  (void) arg;
  return (void *) (size_t) getenv_checks ("MWC-asked thread");
}

static void
test_getenv (void)
{
  memset (long300, 'L', 300);
  memset (exact254, 'a', 254);
  memset (exact255, 'b', 255);
  setvar ("PerfT$Short", "hello", 0);
  setvar ("PerfT$Long", long300, 0);
  setvar ("PerfT$254", exact254, 0);
  setvar ("PerfT$255", exact255, 0);
  setvar ("PerfT$Num", "42", 1);
  setvar ("PerfT$Macro", "<PerfT$Short>!", 2);
  setvar ("PerfT$Missing", NULL, 0);
  check (getenv_checks ("core 0") == 0, "getenv: RISC OS variables on core 0");
  check (run_on (1, getenv_thread, NULL) == 0,
	 "getenv: RISC OS variables on an MWC-asked thread");
  const char *names[] = { "PerfT$Short", "PerfT$Long", "PerfT$254",
			  "PerfT$255", "PerfT$Num", "PerfT$Macro" };
  for (unsigned i = 0; i < sizeof names / sizeof names[0]; i++)
    setvar (names[i], NULL, 0);
}

/* ---- recursive mutex (P139) ---- */

static pthread_mutex_t rm;
static volatile int shared_count;

static void *
mutex_thread (void *arg)
{
  (void) arg;
  int bad = 0;
  for (int i = 0; i < 20000; i++)
    {
      if (pthread_mutex_lock (&rm) || pthread_mutex_lock (&rm)
	  || pthread_mutex_lock (&rm))
	bad++;
      shared_count++;
      if (pthread_mutex_unlock (&rm) || pthread_mutex_unlock (&rm)
	  || pthread_mutex_unlock (&rm))
	bad++;
    }
  return (void *) (size_t) bad;
}

static void *
trylock_thread (void *arg)
{
  (void) arg;
  int r = pthread_mutex_trylock (&rm);
  if (r == 0)
    pthread_mutex_unlock (&rm);
  return (void *) (size_t) r;
}

static void *
unlock_thread (void *arg)
{
  (void) arg;
  return (void *) (size_t) pthread_mutex_unlock (&rm);
}

static void
test_mutex (void)
{
  pthread_mutexattr_t ma;
  pthread_mutexattr_init (&ma);
  pthread_mutexattr_settype (&ma, PTHREAD_MUTEX_RECURSIVE);
  pthread_mutex_init (&rm, &ma);

  int bad = 0;
  for (int i = 0; i < 1000; i++)
    bad += pthread_mutex_lock (&rm) != 0;
  check (bad == 0 && run_on (0, trylock_thread, NULL) == EBUSY,
	 "mutex: 1000 deep, another thread's trylock is EBUSY");
  for (int i = 0; i < 999; i++)
    bad += pthread_mutex_unlock (&rm) != 0;
  check (bad == 0 && run_on (1, trylock_thread, NULL) == EBUSY,
	 "mutex: still held after 999 unlocks (MWC-asked trylock)");
  bad += pthread_mutex_unlock (&rm) != 0;
  check (bad == 0 && run_on (1, trylock_thread, NULL) == 0,
	 "mutex: free after the 1000th unlock");
  check (pthread_mutex_unlock (&rm) == EPERM, "mutex: unlock when free is EPERM");

  /* A non-owner's unlock while it is held twice: EPERM.  */
  pthread_mutex_lock (&rm);
  pthread_mutex_lock (&rm);
  check (run_on (1, unlock_thread, NULL) == EPERM
	 && run_on (0, unlock_thread, NULL) == EPERM,
	 "mutex: another thread's unlock while held twice is EPERM");
  pthread_mutex_unlock (&rm);
  pthread_mutex_unlock (&rm);

  double t0 = now_ms ();
  pthread_mutex_lock (&rm);
  for (int i = 0; i < 100000; i++)
    {
      pthread_mutex_lock (&rm);
      pthread_mutex_unlock (&rm);
    }
  pthread_mutex_unlock (&rm);
  printf ("  100000 relock + unlock pairs on core 0: %.1f ms\n",
	  now_ms () - t0);

  shared_count = 0;
  pthread_t t[4];
  pthread_attr_t at[4];
  t0 = now_ms ();
  for (int i = 0; i < 4; i++)
    {
      pthread_attr_init (&at[i]);
      pthread_attr_setmwc_np (&at[i], i >= 2);
      if (pthread_create (&t[i], &at[i], mutex_thread, NULL) != 0)
	bad++;
    }
  for (int i = 0; i < 4; i++)
    {
      void *ret;
      pthread_join (t[i], &ret);
      bad += (int) (size_t) ret;
    }
  printf ("  4 threads x 20000 (3 deep): count %d, %.1f ms\n", shared_count,
	  now_ms () - t0);
  check (bad == 0 && shared_count == 80000,
	 "mutex: four threads (two MWC-asked), 3 deep, count 80000");
  pthread_mutex_destroy (&rm);
}

/* ---- reads into the thread's own stack (P136) ---- */

static const char *read_file = "/tmp/perftest.dat";

static int
read_checks (const char *where)
{
  int fd = open (read_file, O_RDONLY);
  if (fd < 0)
    return 1;
  char buf[4096];
  int bad = 0;
  double t0 = now_ms ();
  for (int i = 0; i < 2000; i++)
    {
      off_t off = (off_t) ((i * 7919) % (65536 - 512));
      if (lseek (fd, off, SEEK_SET) != off || read (fd, buf, 512) != 512)
	{
	  bad++;
	  continue;
	}
      for (int j = 0; j < 512; j += 37)
	if ((unsigned char) buf[j] != (unsigned char) ((off + j) * 13))
	  {
	    bad++;
	    break;
	  }
    }
  double t1 = now_ms ();
  /* A big buffer low in the stack, most of it never touched before.  */
  char big[48 * 1024];
  lseek (fd, 0, SEEK_SET);
  if (read (fd, big, sizeof big) != (ssize_t) sizeof big)
    bad++;
  else
    for (unsigned j = 0; j < sizeof big; j += 4093)
      if ((unsigned char) big[j] != (unsigned char) (j * 13))
	bad++;
  close (fd);
  printf ("  %s: 2000 reads into a stack buffer in %.1f ms\n", where, t1 - t0);
  return bad;
}

static void *
read_thread (void *arg)
{
  (void) arg;
  return (void *) (size_t) read_checks ("MWC-asked thread");
}

static void
test_read (void)
{
  FILE *f = fopen (read_file, "wb");
  if (f == NULL)
    {
      check (0, "read: make the file");
      return;
    }
  for (int i = 0; i < 65536; i++)
    fputc ((unsigned char) (i * 13), f);
  fclose (f);
  check (read_checks ("core 0") == 0, "read: stack buffers on core 0");
  pthread_attr_t at;
  pthread_attr_init (&at);
  pthread_attr_setmwc_np (&at, 1);
  pthread_attr_setstacksize (&at, 256 * 1024);
  pthread_t t;
  void *ret = (void *) 1;
  if (pthread_create (&t, &at, read_thread, NULL) == 0)
    pthread_join (t, &ret);
  check (ret == NULL, "read: stack buffers on an MWC-asked thread");
  remove (read_file);
}

/* ---- sleep (P137) ---- */

static pthread_mutex_t park_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t park_c = PTHREAD_COND_INITIALIZER;
static int park_done;

static void *
park_thread (void *arg)
{
  (void) arg;
  pthread_mutex_lock (&park_m);
  while (!park_done)
    pthread_cond_wait (&park_c, &park_m);
  pthread_mutex_unlock (&park_m);
  return NULL;
}

static void
timed (const char *what, double want, double slack, int kind, long arg)
{
  double t0 = now_ms ();
  if (kind == 0)
    usleep ((useconds_t) arg);
  else if (kind == 1)
    {
      struct timespec ts = { 0, arg };
      nanosleep (&ts, NULL);
    }
  else
    sleep ((unsigned) arg);
  double got = now_ms () - t0;
  char msg[96];
  snprintf (msg, sizeof msg, "sleep: %s lasted %.2f ms (asked %.1f)", what,
	    got, want);
  check (got >= want - 0.05 && got <= want + slack, msg);
}

static void *
sleep_tests (void *arg)
{
  (void) arg;
  timed ("usleep (1500)", 1.5, 30, 0, 1500);
  timed ("usleep (20000)", 20, 30, 0, 20000);
  timed ("nanosleep (15 ms)", 15, 30, 1, 15000000L);
  timed ("nanosleep (35 ms)", 35, 30, 1, 35000000L);
  timed ("sleep (1)", 1000, 60, 2, 1);
  return NULL;
}

static void
test_sleep (void)
{
  int wimp = 0;
  _swix (Wimp_ReadSysInfo, _IN (0) | _OUT (0), 5, &wimp);
  printf ("  in a Wimp task: %s\n", wimp ? "yes" : "no");
  pthread_t p;
  pthread_create (&p, NULL, park_thread, NULL);
  printf ("  main thread, one thread parked:\n");
  sleep_tests (NULL);
  printf ("  a second core-0 thread, one parked:\n");
  run_on (0, sleep_tests, NULL);
  pthread_mutex_lock (&park_m);
  park_done = 1;
  pthread_cond_broadcast (&park_c);
  pthread_mutex_unlock (&park_m);
  pthread_join (p, NULL);
}


/* ---- rc2: alloc (P141, P142, P152) ---- */

static int
cmp_int (const void *a, const void *b, void *arg)
{
  (void) arg;
  int x = *(const int *) a, y = *(const int *) b;
  return (x > y) - (x < y);
}

static void
test_alloc (void)
{
  double t0 = now_ms ();
  int bad = 0;
  for (int i = 0; i < 200; i++)
    {
      char *p = malloc (1024 * 1024);
      if (!p)
	bad++;
      else
	{
	  p[0] = p[1024 * 1024 - 1] = (char) i;
	  free (p);
	}
    }
  printf ("  200 x malloc (1 MB) + free: %.1f ms\n", now_ms () - t0);
  t0 = now_ms ();
  for (int i = 0; i < 200; i++)
    {
      unsigned char *p = calloc (1024 * 1024, 1);
      if (!p)
	{
	  bad++;
	  continue;
	}
      for (int j = 0; j < 1024 * 1024; j += 509)
	if (p[j])
	  {
	    bad++;
	    break;
	  }
      memset (p, 0xA5, 1024 * 1024);	/* dirty it for the next round */
      free (p);
    }
  printf ("  200 x calloc (1 MB) + check + free: %.1f ms\n", now_ms () - t0);
  check (bad == 0, "alloc: 1 MB blocks; calloc's always zero");

  /* realloc growing and moving keeps the contents */
  bad = 0;
  unsigned char *r = malloc (100 * 1024);
  for (int j = 0; j < 100 * 1024; j++)
    r[j] = (unsigned char) (j * 7);
  void *block = malloc (64 * 1024);	/* something after it, perhaps */
  r = realloc (r, 3 * 1024 * 1024);
  if (!r)
    bad++;
  else
    for (int j = 0; j < 100 * 1024; j++)
      if (r[j] != (unsigned char) (j * 7))
	{
	  bad++;
	  break;
	}
  free (block);
  free (r);
  check (bad == 0, "alloc: realloc 100 KB -> 3 MB keeps the contents");

  void *a = aligned_alloc (64, 1000), *b = aligned_alloc (8, 24);
  void *c = NULL;
  int pm = posix_memalign (&c, 4096, 5000);
  errno = 0;
  void *d = aligned_alloc (24, 100);
  check (a && ((unsigned) a & 63) == 0 && b && ((unsigned) b & 7) == 0
	 && pm == 0 && c && ((unsigned) c & 4095) == 0
	 && d == NULL && errno == EINVAL,
	 "alloc: aligned_alloc (64, 8, bad 24), posix_memalign (4096)");
  free (a);
  free (b);
  free (c);

  int n = 300000;
  int *v = malloc (n * sizeof (int));
  unsigned seed = 1;
  for (int i = 0; i < n; i++)
    {
      seed = seed * 1103515245u + 12345u;
      v[i] = (int) (seed >> 1);
    }
  t0 = now_ms ();
  errno = 0;
  qsort_r (v, n, sizeof (int), cmp_int, NULL);
  int sorted = errno == 0;
  for (int i = 1; i < n; i++)
    if (v[i - 1] > v[i])
      sorted = 0;
  printf ("  qsort_r of %d ints: %.1f ms\n", n, now_ms () - t0);
  check (sorted, "alloc: qsort_r sorts, errno unchanged");
  free (v);
}

/* ---- rc2: numeric (P140, P154) ---- */

static void *
numeric_thread (void *arg)
{
  unsigned seed = (unsigned) (size_t) arg;
  int bad = 0;
  char buf[64];
  for (int i = 0; i < 20000; i++)
    {
      seed = seed * 1103515245u + 12345u;
      unsigned seed2 = seed * 69069u + 1u;
      union { double d; unsigned long long u; } x;
      x.u = ((unsigned long long) seed << 32) | seed2;
      if (isnan (x.d) || isinf (x.d))
	continue;
      snprintf (buf, sizeof buf, "%.17g", x.d);
      double y = strtod (buf, NULL);
      if (memcmp (&y, &x.d, sizeof y) != 0)
	bad++;
    }
  return (void *) (size_t) bad;
}

static void
test_numeric (void)
{
  pthread_t t[4];
  pthread_attr_t at[4];
  double t0 = now_ms ();
  int bad = 0;
  for (int i = 0; i < 4; i++)
    {
      pthread_attr_init (&at[i]);
      pthread_attr_setmwc_np (&at[i], i >= 2);
      if (pthread_create (&t[i], &at[i], numeric_thread,
			  (void *) (size_t) (i * 7919 + 1)) != 0)
	bad++;
    }
  for (int i = 0; i < 4; i++)
    {
      void *r;
      pthread_join (t[i], &r);
      bad += (int) (size_t) r;
    }
  printf ("  4 threads x 20000 printf/strtod round trips: %.1f ms\n",
	  now_ms () - t0);
  check (bad == 0, "numeric: %.17g and strtod round trip on 4 threads");

  volatile double two = 2.0, m1 = -1.0, big = 1e300;
  double s2 = sqrt (two);
  union { double d; unsigned long long u; } u = { s2 };
  check (u.u == 0x3FF6A09E667F3BCDull && hypot (3.0, 4.0) == 5.0
	 && hypot (big, big) > 1e300 && isnan (sqrt (m1))
	 && sqrtf (2.0f) == 1.41421354f,
	 "numeric: sqrt, sqrtf, hypot");
}

/* ---- rc2: semaphores (P153) ---- */

static sem_t ping, pong;

static void *
pong_thread (void *arg)
{
  (void) arg;
  for (int i = 0; i < 2000; i++)
    {
      sem_wait (&ping);
      sem_post (&pong);
    }
  return NULL;
}

static void
test_sem (void)
{
  sem_t s;
  sem_init (&s, 0, 0);
  pthread_t p;
  pthread_create (&p, NULL, park_thread, NULL);	/* threads running */
  double t0 = now_ms ();
  for (int i = 0; i < 100000; i++)
    sem_post (&s);
  double t1 = now_ms ();
  int got = 0;
  while (sem_trywait (&s) == 0)
    got++;
  double t2 = now_ms ();
  printf ("  100000 sem_post (nobody waiting): %.1f ms; trywait x %d: %.1f ms\n",
	  t1 - t0, got, t2 - t1);
  check (got == 100000 && sem_trywait (&s) == -1 && errno == EAGAIN,
	 "sem: posts and trywaits balance");
  pthread_mutex_lock (&park_m);
  park_done = 1;
  pthread_cond_broadcast (&park_c);
  pthread_mutex_unlock (&park_m);
  pthread_join (p, NULL);
  park_done = 0;

  for (int mwc = 0; mwc < 2; mwc++)
    {
      sem_init (&ping, 0, 0);
      sem_init (&pong, 0, 0);
      pthread_attr_t at;
      pthread_attr_init (&at);
      pthread_attr_setmwc_np (&at, mwc);
      t0 = now_ms ();
      pthread_create (&p, &at, pong_thread, NULL);
      for (int i = 0; i < 2000; i++)
	{
	  sem_post (&ping);
	  sem_wait (&pong);
	}
      pthread_join (p, NULL);
      printf ("  2000 ping-pongs with a %s thread: %.1f ms\n",
	      mwc ? "MWC-asked" : "core-0", now_ms () - t0);
    }
  check (1, "sem: ping-pong finished");
  sem_destroy (&s);
}

/* ---- rc3: sleeping while holding UnixLib's lock (P156) ---- */

extern int __pthread_disable_ints (void);
extern int __pthread_enable_ints (void);
extern int __pthread_held (void);
extern int __ul_mwc_aux_self (void);

static pthread_mutex_t hm = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t hc = PTHREAD_COND_INITIALIZER;
static volatile int held_phase, held_signalled;

static void *
held_thread (void *arg)
{
  int which = (int) (size_t) arg;
  /* Only on another core: on core 0 a wait with the hold taken is a
     fatal error, as it should be (review).  */
  if (!__ul_mwc_aux_self ())
    {
      held_phase = 2;
      return (void *) -1;
    }
  __pthread_disable_ints ();		/* hold the lock, as a bug would */
  held_phase = 1;
  int r = 0;
  if (which == 0)
    usleep (300000);
  else
    {
      struct timespec ts;
      clock_gettime (CLOCK_REALTIME, &ts);
      ts.tv_nsec += 400000000;
      if (ts.tv_nsec >= 1000000000)
	ts.tv_sec++, ts.tv_nsec -= 1000000000;
      pthread_mutex_lock (&hm);
      while (!held_signalled && r == 0)
	r = pthread_cond_timedwait (&hc, &hm, &ts);
      pthread_mutex_unlock (&hm);
    }
  if (__pthread_held () != 1)	/* the depth is back (review) */
    r = 99;
  __pthread_enable_ints ();
  return (void *) (size_t) r;
}

static void
test_held (void)
{
  /* Only on another core: held_thread checks (on core 0 a condition
     wait with the hold taken is a fatal error, as it should be).  */
  sem_t hs;
  sem_init (&hs, 0, 0);
  for (int which = 0; which < 2; which++)
    {
      pthread_attr_t at;
      pthread_attr_init (&at);
      pthread_attr_setmwc_np (&at, 1);
      pthread_t t;
      held_phase = 0;
      held_signalled = 0;
      if (pthread_create (&t, &at, held_thread, (void *) (size_t) which))
	{
	  check (0, "held: thread");
	  return;
	}
      pthread_attr_destroy (&at);
      while (!held_phase)
	usleep (1000);
      if (held_phase == 2)
	{
	  pthread_join (t, NULL);
	  printf ("  held: the thread isn't on another core: skipped\n");
	  return;
	}
      usleep (20000);
      /* Something that needs UnixLib's lock: a key set, and (for the
	 condition) the signal itself.  */
      double t0 = now_ms ();
      sem_post (&hs);			/* takes UnixLib's lock */
      sem_trywait (&hs);
      if (which == 1)
	{
	  pthread_mutex_lock (&hm);
	  held_signalled = 1;
	  pthread_cond_signal (&hc);
	  pthread_mutex_unlock (&hm);
	}
      double got = now_ms () - t0;
      void *r;
      pthread_join (t, &r);
      char msg[120];
      snprintf (msg, sizeof msg, "held: %s on a worker holding the lock;"
		" core 0 waited %.1f ms%s", which ? "condition wait" : "usleep",
		got, which ? ((int) (size_t) r == 0 ? ", signal seen" :
			      ", wait timed out") : "");
      check (got < 100.0 && r == NULL, msg);
    }
}

/* ---- rc4: UnixLib$MallocZero (P158) ---- */

static void
test_mzero (void)
{
  unsigned char *p = malloc (1024 * 1024);
  if (!p)
    {
      check (0, "mzero: malloc");
      return;
    }
  memset (p, 0xA5, 1024 * 1024);
  free (p);
  unsigned char *q = malloc (1024 * 1024);
  int zero = 1;
  for (int j = 0; q && j < 1024 * 1024; j += 4096)
    if (q[j + 100])
      zero = 0;
  printf ("  mzero: a reused 1 MB block came back %s (UnixLib$MallocZero %s)\n",
	  zero ? "zeroed" : "not zeroed", getenv ("UnixLib$MallocZero")
	  ? getenv ("UnixLib$MallocZero") : "unset");
  free (q);
  check (q != NULL, "mzero: done");
}

/* ---- rc6: zero fill bandwidth (the A9's full line of zeros) ---- */

#define ZF_SIZE (8 * 1024 * 1024)

static void
zf_stm (void *buf, size_t len, unsigned int v)
{
  /* 32 bytes a store: a whole A9 cache line when BUF is 32-aligned.  */
  register unsigned int r2 __asm__ ("r2") = v;
  register unsigned int r3 __asm__ ("r3") = v;
  register unsigned int r4 __asm__ ("r4") = v;
  register unsigned int r5 __asm__ ("r5") = v;
  register unsigned int r6 __asm__ ("r6") = v;
  register unsigned int r7 __asm__ ("r7") = v;
  register unsigned int r8 __asm__ ("r8") = v;
  register unsigned int r9 __asm__ ("r9") = v;
  char *p = buf, *end = p + len;
  while (p < end)
    __asm__ volatile ("stmia %0!, {r2-r9}"
		      : "+r" (p)
		      : "r" (r2), "r" (r3), "r" (r4), "r" (r5), "r" (r6),
			"r" (r7), "r" (r8), "r" (r9)
		      : "memory");
}

static int
zf_all (const unsigned char *b, size_t len, unsigned char v)
{
  const unsigned int *w = (const unsigned int *) b;
  unsigned int vv = v * 0x01010101u;
  for (size_t i = 0; i < len / 4; i++)
    if (w[i] != vv)
      return 0;
  return 1;
}

static double
zf_best (unsigned char *b, int how, unsigned int v, int *ok)
{
  double best = 1e9;
  for (int r = 0; r < 5; r++)
    {
      memset (b, (int) (v ? 0 : 0x77), ZF_SIZE);	/* not already v */
      double t0 = now_ms ();
      if (how == 0)
	memset (b, (int) (v & 0xFF), ZF_SIZE);
      else
	zf_stm (b, ZF_SIZE, v);
      double t = now_ms () - t0;
      if (t < best)
	best = t;
      if (!zf_all (b, ZF_SIZE, (unsigned char) v))
	*ok = 0;
    }
  return best > 0 ? ZF_SIZE / (1024.0 * 1024.0) / (best / 1000.0) : 0;
}

static void
test_zfill (void)
{
  unsigned char *raw = malloc (ZF_SIZE + 64);
  if (!raw)
    {
      check (0, "zfill: malloc 8 MB");
      return;
    }
  unsigned char *b = (unsigned char *) (((unsigned long) raw + 31) & ~31ul);
  int ok = 1;
  double m0 = zf_best (b, 0, 0, &ok);
  double m5 = zf_best (b, 0, 0x5A5A5A5A, &ok);
  double s0 = zf_best (b, 1, 0, &ok);
  double s5 = zf_best (b, 1, 0x5A5A5A5A, &ok);
  printf ("  zfill: 8 MB, best of 5, MB/s: memset 0 %.0f, memset &5A %.0f;"
	  " STM 0 %.0f, STM &5A %.0f\n", m0, m5, s0, s5);
  check (ok, "zfill: every fill reads back as written");
  free (raw);

  int cz = 1;
  double t0 = now_ms ();
  for (int i = 0; i < 100; i++)
    {
      unsigned char *c = calloc (1, 1024 * 1024);
      if (!c)
	{
	  cz = 0;
	  break;
	}
      if (!zf_all (c, 1024 * 1024, 0))
	cz = 0;
      memset (c, 0x5A, 1024 * 1024);	/* dirty it for the next one */
      free (c);
    }
  double tc = now_ms () - t0;
  t0 = now_ms ();
  for (int i = 0; i < 100; i++)
    {
      unsigned char *c = malloc (1024 * 1024);
      if (!c)
	break;
      c[0] = 1;
      free (c);
    }
  double tm = now_ms () - t0;
  printf ("  zfill: 100 x calloc (1 MB) + check + dirty + free %.1f ms;"
	  " 100 x malloc (1 MB) + free %.1f ms (UnixLib$MallocZero %s)\n",
	  tc, tm, getenv ("UnixLib$MallocZero")
	  ? getenv ("UnixLib$MallocZero") : "unset");
  check (cz, "zfill: calloc's memory is all zero");
}

int
main (int argc, char **argv)
{
  const char *what = argc > 1 ? argv[1] : "all";
  int all = strcmp (what, "all") == 0;
  if (all || strcmp (what, "getenv") == 0)
    test_getenv ();
  if (all || strcmp (what, "mutex") == 0)
    test_mutex ();
  if (all || strcmp (what, "read") == 0)
    test_read ();
  if (all || strcmp (what, "sleep") == 0)
    test_sleep ();
  if (all || strcmp (what, "alloc") == 0)
    test_alloc ();
  if (all || strcmp (what, "numeric") == 0)
    test_numeric ();
  if (all || strcmp (what, "sem") == 0)
    test_sem ();
  if (strcmp (what, "held") == 0)
    test_held ();
  if (strcmp (what, "mzero") == 0)
    test_mzero ();
  if (strcmp (what, "zfill") == 0)
    test_zfill ();
  printf ("PerfTest: %s\n", failures ? "FAIL" : "PASS");
  return failures != 0;
}
