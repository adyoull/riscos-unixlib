/* Copyright (c) 2026 Andrew Youll.  */
/* mwcruntest: threads on the other cores (5.0.3.13, P17, gate 5).
   With MWC loaded, threads asked for MWC run on the worker cores ("aux"
   threads).  This checks what they do through UnixLib: they really run
   on a worker, in parallel; mutexes, condition variables, semaphores,
   join, detach, errno, __thread and keys, malloc, stdio and files, the
   clock and sleeping, from aux threads and between them and this core.
   Without MWC everything runs here and the same checks still pass (the
   speed-up check is skipped).  Must print PASS.

   Other modes, each its own run (see the Obey file):
     exitmain  the main thread calls pthread_exit while aux threads run;
               the program must end when they do ("all threads done").
     auxexit   an aux thread calls exit (3): the program ends at once.
     fault     an aux thread reads its stack's guard page: a message
               naming it, then the program ends with SIGSEGV.
     system    system () while aux threads run: they are held off it and
               go on afterwards.
     sockerr   a failing socket call (a non-blocking recv, recvmsg and read
               with nothing to read) and a failing open, on an aux thread
               and here: each must give -1 and its errno (EWOULDBLOCK,
               ENOENT), never errno 0 (Strada's stage 2, 3 Dec).
     stdio     (P34) an aux thread freads a 1 MB file in 8-byte and in
               4 KB pieces, and fwrites one in 4 KB pieces: the data and
               ftell are right, and the SWIs forwarded to core 0 are
               counted (about 16 per MB with 64 KB buffers).
     walltime  (P47) an aux thread reads the time of day 30,000 times
               (clock_gettime CLOCK_REALTIME, gettimeofday, time): each
               within 50 ms of core 0's reading, never going back by more
               than 20 ms, with only a few SWIs to core 0.
     nestwait  (P45) an aux thread makes another (so it's an aux thread's
               child, as GLib's gmain in Strada), which waits 1.5 s on a
               condition variable until the first signals it.  Run with
               UnixLib$LockStats to see the waits' FutexWait results.
     selwait   (P44) an aux thread waits 300 ms in select (), then in
               poll (), on a UDP socket with nothing to read: each must
               time out after about 300 ms, with SWIs to core 0 counted
               (a few hundred, not tens of thousands).
     bursts    (P43) 4 aux threads each, 50 times, malloc 2,000 blocks of
               8 bytes to 4 KB, check them, and free them all: a burst of
               frees as CuraEngine's layers make.  Prints the time; run with
               and without UnixLib$MallocCache 0, and with UnixLib$LockStats.
     mallocsv  (P40) as mallocs, with sizes doubling from 24 bytes to 12 KB
               as growing vectors ask for.
     mallocs   (P36) 4 aux threads each make 100,000 malloc/free pairs, as
               against one thread doing one share: prints the slowdown per
               pair and the futex sleeps (the big lock).
     bigblock  (P37) blocks of 16 MB and more get dynamic areas of their
               own ("... Block"): a 128 MB malloc (two areas: 128 MB and
               a page), a 20 MB calloc (zeroed), realloc in place (shrink)
               and moving (grow), one from an aux thread; after the frees
               no Block areas are left.
     bigoff    (P37) with UnixLib$MallocArea 0: a 32 MB malloc makes no
               Block area.
     bigleak   (P37) a 20 MB block not freed before exit; then run
               bigcount: none of this program's Block areas are left.
     tcache0   (P62) the same with threads on this core.
     mutexes   (P74) an uncontended mutex lock + unlock on core 0 and on
               another core (ns); 3 aux threads and 2 core-0 threads
               taking one mutex 100,000 times each: exact, never two in.
     clock0    (P72) CLOCK_MONOTONIC on core 0: the cost of a read; 500 ms
               of it against clock (); main and a worker read in turn
               20,000 times each, never going backwards.
     spinlock  (P68) pthread_spin_lock from 3 aux threads and 2 threads
               on this core, 200,000 increments each: the total is exact.
     mallocs0  (P62) 1,000,000 free/malloc pairs (64 live; 16-512 bytes,
               then 1-8 KB) on the main thread, on another core, on the
               main thread again, and on another thread on this core: ms.
     tcache    (P39) 4 aux threads, 3 rounds: each mallocs blocks of 1 to
               600 bytes (P40: a quarter up to 20 KB) and fills them, frees some itself, reallocs and
               callocs some, and passes the rest to the next thread to
               check and free; then the threads end (their caches go back
               to the heap) and new ones start.  Every block's contents
               are checked.
     lines     (P35) this thread writes 20,000 text lines with fprintf to a
               file (64 KB buffer): prints the time; checks the file.
     mstats    (P52) mallinfo () adds up; two threads churn blocks of
               mixed sizes for 2.5 s; malloc_stats (); with
               UnixLib$MallocStats <file> and UnixLib$MallocStatsEvery 1
               set, the file has two lines or more.
     pmpmt     (P77) 4 aux threads map, fill, protect, MAP_FIXED over and
               unmap 300 blocks of 64 KB to 1 MB each, checking contents at
               every step (the big lock is let go of for the SWIs).
     popenfail (P80) with stdout redirected (> file): popen and system of
               commands that don't exist, and one that does; the file
               must hold lines a to f and be closed afterwards.
     cputime   (P82) getrusage and CLOCK_PROCESS_CPUTIME_ID to the
               microsecond, agreeing with clock (), never backwards.
     faultresume (P87, P88) a load from a PROT_NONE page and from NULL, a
               udf and a jump into the page, 10,000 times each: the
               handler's arm_pc/si_addr are right and moving arm_pc
               carries on, flags kept; signal () still resets.
     lockfair  (P174) core 0 gets the big lock within 200 ms while a
               thread on another core calls pread without a pause.
     joingap   (P178) 200 joins of a thread between its look for a joiner
               and its end; 2,000 at other moments leave no memory behind.
     mainjoin [0-2] (P178) a join of the main thread after its
               pthread_exit, by a thread here, on another core, and in the
               gap.
     zerolock  (P176) 4 threads on 4 cores take each of 20,000 calloced
               mutexes and rwlocks, never initialised, at the same moment.
     faultone  (P168) as faultresume, with a second thread running and
               some handlers longer than a tick.
     faultthreads (P168, P170) two threads fault at once, a third runs.
               faultthreadsmwc: with a thread on another core too.
     handlerlock (P177) a SIGSEGV handler takes and lets go of a mutex
               that other core-0 threads are queued for.  handlerblock: it
               waits for one, which must end the program and say why.
     faultnest (P89) a fault in the SIGSEGV handler is delivered again,
               nested, 2, 3 and 16 levels deep, and by SafeFetch's way
               (siglongjmp from the inner handler): each level carries on
               with its own context.  faultnestmax: 17 levels must end
               the program ("recursion of signal SIGSEGV").
     workerfault (P90, P91) uname on an aux thread; a udf and a PROT_NONE
               load on aux threads: core 0's handler gets their pc, address
               and si_code (the threads end; moving arm_pc does nothing).
     cbguard   (P183) a callback that comes while the program isn't mapped in
               is turned away, and nothing else changes.
     endearly  (P185) joins, here and on another core, of threads that end
               without pthread_exit: a bare OS_Exit, MWC_Kill.  The last,
               detached, must not keep the program from ending after the
               main thread's pthread_exit.
     startfault (P182) threads that fault on their first instruction on
               another core: core 0 must report every one.
     workerresume (P92) with MWC level 14 and UnixLib$MWCFaults 1 (opt-in):
               faultresume's faults (and a
               load from &FFFFFFFC) on an aux thread, 10,000 each, handled
               and carried on there; faultnest's nesting and siglongjmp too.
     statvfs   (P93) statvfs/fstatvfs/statfs of a scrap directory, and
               fdopendir on it (it then owns the fd).
     spawn     (P96) posix_spawn of this program ("spawnchild": a line
               to stdout, exit 42) with its stdout opened on a file by a
               file action; a failing file action is posix_spawn's error.
     ifaddrs   (P97) getifaddrs: each IPv4 interface address, with its
               netmask, broadcast address and flags.
     workerfork (P98) posix_spawn, execve, vfork and system on an aux
               thread: refused (ENOSYS, -1); posix_spawn from core 0 after.
     freenull  (P108, P109) 1,000,000 free (NULL) on an aux thread (no
               lock); getauxval's HWCAP, platform, page size, unknown.
     ownaux    threads with HotSpot's attribute and mmap stacks run on
               other cores.
     areas     (P106) this program's dynamic areas still there (1 if any).
     areaexit  (P106) heap and mmap areas used by aux threads, then the
               end ULExitHow says (0-4: return, exit/_exit/abort on an
               aux thread, pthread_exit on main).
     vforkpipe a vfork child writes to a pipe and _exits: the parent reads it.
     resumeblock (P104) a fault resumed by moving the pc, then blocking
               waits (join, timed condition wait, sleep), 50 times.
     freemem, abortmem (P105) the free pool; 64 MB mapped, then abort ().
     mallocmix (P103) one aux thread mallocs, another frees, two more
               churn calloc/realloc (contents checked); timed.
     fionread  (P99) ioctl FIONREAD on a pipe as it's written and read.
     ifindex   (P101) if_nameindex, if_nametoindex, if_indextoname.
     guard     (P100) __unixlib_mmap_stacks: thread stacks in UnixLib's
               mmap area; getattr, MAP_FIXED and mprotect of HotSpot's
               zones; 100 overflows into the zone on core 0 (SIGSEGV,
               siglongjmp); 200 threads with zones come and go.
     todfine   (P84) gettimeofday and CLOCK_REALTIME on this core to the
               microsecond: many values, never backwards, near time ().
     hiddensfx (P85) ".h" is a hidden file (RISC OS /h), not a suffix.
     sfixdir   (P83) a Unix directory named "c" (a suffix): mkdir, a file
               in it, stat, readdir; "getopt/c" still means getopt.c.
     popenfail2 (P81) as popenfail, with commands that redirect their own
               output, and fork and vfork + exec of a program that
               doesn't exist (/bin/sh): lines a to f, file closed.
     popenfork (P79) popen with a pthread_atfork prepare handler that joins
               an aux thread (OpenBLAS): no abort; write-mode pipes
               closed out of order.
     trimrace [n] (P129) an aux thread maps 6 MB and shrinks it to a
               page with mremap (the cache's trim gives back more than
               128 pages, letting the lock go between batches) while this core maps 4.7 MB from
               the same cached pages and writes every page: no page of
               this core's mapping may be taken away.  Needs
               UnixLib$MMapCache 4 (TrimRace sets it).
     fatalmap  (P130) writes to a PROT_NONE page of its own mapping with
               no handler: the fatal report must name the data address,
               UnixLib's mmap area and the page's state.  Ends the program.
     tickersolo (P132) with UnixLib$TickerSolo 1 (TickerSolo sets it):
               while the main thread is the only core-0 thread the ticker
               is off; a second core-0 thread starts it (both progress);
               it stops again when that thread ends; a condition wait on
               core 0 woken by an aux thread still works.  (P161) Prints
               the longest stretch of ticks with no switch, and the
               ticker's counters for a phase that fails.
     prio      (P162) thread priorities with MWC 1.17 (level 16): none
               before the program's first worker thread; the range, set/get on core 0 (recorded, no effect) and on a
               worker (through MWC), explicit and inherited priorities,
               core 0 still round robin (15 against -16), and the split
               between busy worker threads at 0 and -1.  (P163)
               SCHED_FIFO/RR 1..99 folded into bands (+4, +8), an
               attribute's 60, and nice on a worker thread.  Without level 16:
               that nothing changes (range 0..0, only 0 accepted).
     cbgap [aux [plain|counter|swi|clock]] (P161) main and a second
               core-0 thread spin (AUX threads on other cores): the
               ticks, callbacks and switches, and the longest run of
               ticks with no switch.  With no last word, main reads
               CLOCK_MONOTONIC for 4 s; with one, it spins for 200 ticks
               doing nothing, reading the counter, OS_ReadMonotonicTime
               or CLOCK_MONOTONIC.  A diagnosis aid.
     pmprace   (P78) 2 aux threads mprotect, and MAP_FIXED, the same
               pages at the same moment: every call succeeds, zeros after.
     eprintf   (P76) fprintf to an unbuffered file: return values, %n,
               long output; 4 aux threads write 1,500 lines each: every
               line whole (one write per fprintf).
     mapcache  (P54) mmap's freed pages are reused, zeroed, with no SWI;
               2000 malloc/free pairs of 100 KB-2 MB on this core and on
               another: maps, SWIs a pair (few, unless run with
               UnixLib$MMapCache 0), every block checked.
     profile   (P58) run with UnixLib$Profile <prefix>: two threads on
               this core spin for 1 s, then _exit; "profcheck DIR PREFIX"
               then checks the profile file (a total, the heaviest line
               in the spin).
     auxabort  (7 Dec) an aux thread with a 20 MB block calls abort ();
     auxfault  or reads its stack's guard page (a data abort), or
     auxtrap   runs an undefined instruction (as WebKit's WTFCrash):
               then bigcount (no Block left).
     slotgrow  an aux thread mallocs and fills 24 MB in 64 KB blocks, so
               the heap grows the wimpslot from the worker (riscos-mesa's
               GL thread, 3 Dec: a translation fault in sysmalloc).  Run
               it with a small slot.  */
#define _GNU_SOURCE
#include <errno.h>
#include <swis.h>
#include "onlinux.h"
#include <ucontext.h>
#include <pthread.h>
#include <sched.h>
#include <semaphore.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <sys/select.h>
#include <sys/poll.h>
#include <sys/time.h>
#include <sys/wait.h>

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
extern volatile int __ul_mwc_on;

static int fails, checks;
static pthread_mutex_t print_lock = PTHREAD_MUTEX_INITIALIZER;
#define CHECK(c, ...) do { checks++; if (!(c)) { pthread_mutex_lock (&print_lock); if (fails++ < 20) { printf ("WRONG: " __VA_ARGS__); putchar ('\n'); } pthread_mutex_unlock (&print_lock); } } while (0)

static int mwc;			/* MWC present and usable */
static int stage, last_stage = 99;	/* "mwcruntest N": stages 1..N only */
extern void __ul_mwc_trace (const char *, unsigned int, unsigned int);
#define STAGE(name) do { if (++stage > last_stage) goto done; printf ("-- %d: %s\n", stage, name); __ul_mwc_trace ("test stage " name, stage, 0); } while (0)
static pthread_attr_t aux_attr;

static long long
now_ns (void)
{
  struct timespec ts;
  clock_gettime (CLOCK_MONOTONIC, &ts);
  return ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

/* The thread pointer MWC put in TPIDRURO, or in TPIDRURW on RISC OS on
   Linux, where TPIDRURO is the HAL's (MWC_Info says which).  NULL on this
   core.  */
extern int __ul_mwc_tpreg;	/* -1 until MWC is used */

static void *
tp (void)
{
  void *t;
  if (__ul_mwc_tpreg < 0)
    return NULL;
  if (__ul_mwc_tpreg == 0)
    __asm__ volatile ("mrc p15, 0, %0, c13, c0, 3" : "=r" (t));
  else
    __asm__ volatile ("mrc p15, 0, %0, c13, c0, 2" : "=r" (t));
  return t;
}

static int
make (pthread_t *t, void *(*fn) (void *), void *arg)
{
  return pthread_create (t, &aux_attr, fn, arg);
}

/* ---- identity and parallel speed ------------------------------------ */

static void *
whoami (void *arg)
{
  (void) arg;
  return tp () == (void *) pthread_self () ? (void *) 1 : (void *) 2;
}

static volatile unsigned int sink;

static void *
spin (void *arg)
{
  unsigned int n = (unsigned int) arg, x = 12345;
  for (unsigned int i = 0; i < n; i++)
    x = x * 1103515245u + 12345u;
  sink = x;
  return NULL;
}

/* ---- mutex ----------------------------------------------------------- */

#define INCS 20000
static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
static volatile long counter;

static void *
incr (void *arg)
{
  (void) arg;
  for (int i = 0; i < INCS; i++)
    {
      pthread_mutex_lock (&m);
      counter++;
      pthread_mutex_unlock (&m);
    }
  return NULL;
}

/* ---- malloc ---------------------------------------------------------- */

static void *
heap (void *arg)
{
  unsigned int seed = (unsigned int) arg;
  void *blk[64] = { 0 };
  size_t len[64] = { 0 };
  int bad = 0;
  for (int i = 0; i < 20000; i++)
    {
      seed = seed * 1103515245u + 12345u;
      int k = (seed >> 8) & 63;
      if (blk[k])
	{
	  unsigned char *p = blk[k];
	  for (size_t j = 0; j < len[k]; j += 61)
	    if (p[j] != (unsigned char) k)
	      bad++;
	  free (blk[k]);
	  blk[k] = NULL;
	}
      else
	{
	  len[k] = 1 + ((seed >> 16) & 4095);
	  blk[k] = malloc (len[k]);
	  if (blk[k] == NULL)
	    bad++;
	  else
	    memset (blk[k], k, len[k]);
	}
    }
  for (int k = 0; k < 64; k++)
    free (blk[k]);
  return (void *) bad;
}

/* ---- condition variable: a queue ------------------------------------- */

#define ITEMS 3000
static pthread_mutex_t qm = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t qnot_empty = PTHREAD_COND_INITIALIZER;
static pthread_cond_t qnot_full = PTHREAD_COND_INITIALIZER;
static int queue[8], qhead, qcount, produced_done;

static void *
producer (void *arg)
{
  (void) arg;
  for (int i = 1; i <= ITEMS; i++)
    {
      pthread_mutex_lock (&qm);
      while (qcount == 8)
	pthread_cond_wait (&qnot_full, &qm);
      queue[(qhead + qcount++) & 7] = i;
      pthread_cond_signal (&qnot_empty);
      pthread_mutex_unlock (&qm);
    }
  pthread_mutex_lock (&qm);
  produced_done = 1;
  pthread_cond_broadcast (&qnot_empty);
  pthread_mutex_unlock (&qm);
  return NULL;
}

static void *
consumer (void *arg)
{
  (void) arg;
  long sum = 0;
  for (;;)
    {
      pthread_mutex_lock (&qm);
      while (qcount == 0 && !produced_done)
	pthread_cond_wait (&qnot_empty, &qm);
      if (qcount == 0)
	{
	  pthread_mutex_unlock (&qm);
	  break;
	}
      sum += queue[qhead];
      qhead = (qhead + 1) & 7;
      qcount--;
      pthread_cond_signal (&qnot_full);
      pthread_mutex_unlock (&qm);
    }
  return (void *) sum;
}

/* ---- timed waits and the clock -------------------------------------- */

static void *
timed (void *arg)
{
  (void) arg;
  pthread_mutex_t tm = PTHREAD_MUTEX_INITIALIZER;
  pthread_cond_t tc = PTHREAD_COND_INITIALIZER;
  struct timespec ts;
  clock_gettime (CLOCK_REALTIME, &ts);
  ts.tv_nsec += 50000000;
  if (ts.tv_nsec >= 1000000000)
    {
      ts.tv_nsec -= 1000000000;
      ts.tv_sec++;
    }
  long long t0 = now_ns ();
  pthread_mutex_lock (&tm);
  int e = pthread_cond_timedwait (&tc, &tm, &ts);
  pthread_mutex_unlock (&tm);
  long long waited = now_ns () - t0;
  CHECK (e == ETIMEDOUT, "aux timed wait: ETIMEDOUT (%d)", e);
  CHECK (waited > 30000000 && waited < 200000000, "aux timed wait of 50 ms took %lld us", waited / 1000);

  t0 = now_ns ();
  struct timespec ten = { 0, 10000000 };
  nanosleep (&ten, NULL);
  long long slept = now_ns () - t0;
  CHECK (slept >= 9500000 && slept < 40000000, "aux nanosleep 10 ms took %lld us", slept / 1000);
  t0 = now_ns ();
  usleep (5000);
  slept = now_ns () - t0;
  CHECK (slept >= 4500000 && slept < 30000000, "aux usleep 5 ms took %lld us", slept / 1000);
  return (void *) (int) (slept / 1000);
}

static volatile long long aux_clock;
static void *
read_clock (void *arg)
{
  (void) arg;
  aux_clock = now_ns ();
  return NULL;
}

/* ---- semaphores ------------------------------------------------------ */

static sem_t ping, pong;
#define ROUNDS 2000
static void *
ponger (void *arg)
{
  (void) arg;
  for (int i = 0; i < ROUNDS; i++)
    {
      sem_wait (&ping);
      sem_post (&pong);
    }
  return NULL;
}

/* ---- errno, __thread, keys ------------------------------------------- */

static __thread int tls_val;
static pthread_key_t key;
static volatile int errno_go;

static void *
errno_thread (void *arg)
{
  int mine = (int) arg, bad = 0;
  tls_val = mine;
  pthread_setspecific (key, (void *) mine);
  while (!errno_go)
    sched_yield ();
  for (int i = 0; i < 20000; i++)
    {
      errno = mine;
      if (i % 97 == 0)
	sched_yield ();
      if (errno != mine || tls_val != mine
	  || pthread_getspecific (key) != (void *) mine)
	bad++;
    }
  /* A failing call sets this thread's errno.  */
  errno = 0;
  if (close (-1) != -1 || errno != EBADF)
    bad += 1000;
  return (void *) bad;
}

/* ---- stdio and files from aux threads -------------------------------- */

static void *
files (void *arg)
{
  int n = (int) arg, bad = 0;
  char name[64], buf[64];
  snprintf (name, sizeof name, "/tmp/mwcrun%d", n);
  FILE *f = fopen (name, "w");
  if (!f)
    return (void *) 100;
  for (int i = 0; i < 200; i++)
    fprintf (f, "line %d of %d\n", i, n);
  fclose (f);
  f = fopen (name, "r");
  if (!f)
    return (void *) 101;
  for (int i = 0; i < 200; i++)
    {
      char want[64];
      snprintf (want, sizeof want, "line %d of %d\n", i, n);
      if (!fgets (buf, sizeof buf, f) || strcmp (buf, want) != 0)
	bad++;
    }
  fclose (f);
  remove (name);
  return (void *) bad;
}

/* ---- detached threads ------------------------------------------------ */

static volatile int detached_ran;
static void *
detached (void *arg)
{
  (void) arg;
  __atomic_fetch_add (&detached_ran, 1, __ATOMIC_SEQ_CST);
  return NULL;
}

/* ---- the other modes ------------------------------------------------- */

static void *
slow_worker (void *arg)
{
  usleep ((int) arg * 1000);
  printf ("aux thread %d done\n", (int) arg);
  return NULL;
}

static void *
exits (void *arg)
{
  (void) arg;
  usleep (20000);
  printf ("aux thread calls exit (3)\n");
  exit (3);
}

static void *
faults (void *arg)
{
  (void) arg;
  pthread_attr_t a;
  pthread_getattr_np (pthread_self (), &a);
  printf ("aux thread reads its guard page at %p\n", (char *) a.stackaddr - 4096);
  volatile char c = *((volatile char *) a.stackaddr - 4096);
  (void) c;
  printf ("WRONG: still running after the fault\n");
  return NULL;
}

static volatile unsigned int ticks;
static volatile int stop;
static void *
ticker (void *arg)
{
  (void) arg;
  while (!stop)
    ticks++;
  return NULL;
}

static void *
yielder (void *arg)
{
  (void) arg;
  while (!stop)
    {
      sched_yield ();
      __atomic_fetch_add (&ticks, 1, __ATOMIC_RELAXED);
    }
  return NULL;
}

/* ---- P20: short timed waits --------------------------------------- */

/* The average length of N timed waits of US microseconds on a condition
   using clock CLK, nobody signalling.  */
static long long
avg_wait_ns (clockid_t clk, int us, int n)
{
  pthread_condattr_t ca;
  pthread_condattr_init (&ca);
  pthread_condattr_setclock (&ca, clk);
  pthread_cond_t c;
  pthread_cond_init (&c, &ca);
  pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
  long long t0 = now_ns ();
  pthread_mutex_lock (&m);
  for (int i = 0; i < n; i++)
    {
      struct timespec ts;
      clock_gettime (clk, &ts);
      ts.tv_nsec += us * 1000L;
      while (ts.tv_nsec >= 1000000000)
	{
	  ts.tv_nsec -= 1000000000;
	  ts.tv_sec++;
	}
      int e;
      do
	e = pthread_cond_timedwait (&c, &m, &ts);
      while (e == 0);
      if (e != ETIMEDOUT)
	CHECK (0, "timed wait gave %d", e);
    }
  pthread_mutex_unlock (&m);
  pthread_cond_destroy (&c);
  return (now_ns () - t0) / n;
}

static void *
aux_waits (void *arg)
{
  (void) arg;
  return (void *) (int) (avg_wait_ns (CLOCK_MONOTONIC, 1000, 200) / 1000);
}

static volatile int sleeper_stop;
static void *
sleeper (void *arg)
{
  (void) arg;
  while (!sleeper_stop)
    usleep (20000);
  return NULL;
}

/* ---- P22: suspend ---------------------------------------------------- */

static volatile int sus_stop;
static volatile unsigned long sus_count;
static void *
sus_spin (void *arg)
{
  (void) arg;
  while (!sus_stop)
    sus_count++;
  return NULL;
}

static volatile unsigned long swi_count;
static void *
sus_swis (void *arg)
{
  (void) arg;
  while (!sus_stop)
    {
      unsigned int t;
      _swix (OS_ReadMonotonicTime, _OUT(0), &t);
      swi_count++;
    }
  return NULL;
}

static volatile unsigned long heap_count;
static void *
sus_heap (void *arg)
{
  (void) arg;
  while (!sus_stop)
    {
      void *p = malloc (64 + (heap_count & 255));
      free (p);
      heap_count++;
    }
  return NULL;
}

static pthread_mutex_t sus_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t sus_c = PTHREAD_COND_INITIALIZER;
static volatile int sus_go, sus_woke;
static void *
sus_waiter (void *arg)
{
  (void) arg;
  pthread_mutex_lock (&sus_m);
  while (!sus_go)
    pthread_cond_wait (&sus_c, &sus_m);
  pthread_mutex_unlock (&sus_m);
  sus_woke = 1;
  return NULL;
}

static void
ms_sleep (int ms)
{
  struct timespec ts = { 0, ms * 1000000L };
  nanosleep (&ts, NULL);
}

/* Suspend T, check COUNTER stays still for 20 ms and the registers look
   right, resume, check it moves.  */
static void
check_suspend (const char *what, pthread_t t, volatile unsigned long *counter)
{
  long long t0 = now_ns ();
  int e = pthread_suspend_thread (t);
  long long dt = now_ns () - t0;
  {
    extern unsigned int __ul_mwc_suspend_err, __ul_mwc_suspend_where;
    CHECK (e == 0, "%s: suspend gave %d (MWC error &%X at %u)", what, e,
	   __ul_mwc_suspend_err, __ul_mwc_suspend_where);
  }
  unsigned long c1 = *counter;
  ms_sleep (20);
  unsigned long c2 = *counter;
  CHECK (c1 == c2, "%s: still while suspended (%lu then %lu)", what, c1, c2);
  mcontext_t mc;
  memset (&mc, 0, sizeof mc);
  CHECK (pthread_get_thread_registers (t, &mc) == 0, "%s: registers", what);
  pthread_attr_t a;
  void *lo = NULL;
  size_t sz = 0;
  if (pthread_getattr_np (t, &a) == 0)
    {
      pthread_attr_getstack (&a, &lo, &sz);
      pthread_attr_destroy (&a);
    }
  unsigned int sp = (unsigned int) mc.gregs[13], pc = (unsigned int) mc.gregs[15];
  CHECK (sz == 0 || (sp >= (unsigned int) lo && sp <= (unsigned int) lo + sz),
	 "%s: sp %08x in its stack %p+%u", what, sp, lo, (unsigned) sz);
  CHECK (pc != 0, "%s: pc %08x", what, pc);
  CHECK (pthread_resume_thread (t) == 0, "%s: resume", what);
  ms_sleep (20);
  CHECK (*counter != c2, "%s: runs again after resume", what);
  printf ("suspend: %s: stopped in %lld us; sp %08x pc %08x\n", what, dt / 1000, sp, pc);
}

static pthread_t sus_target;
static volatile unsigned long core0_count;
static void *
core0_spin (void *arg)
{
  (void) arg;
  while (!sus_stop)
    core0_count++;
  return NULL;
}
static volatile int aux_result = -1;
static void *
aux_suspender (void *arg)
{
  pthread_t t = *(pthread_t *) arg;
  int r = pthread_suspend_thread (t);
  unsigned long c1 = core0_count;
  struct timespec ts = { 0, 20000000 };
  nanosleep (&ts, NULL);
  unsigned long c2 = core0_count;
  mcontext_t mc;
  int g = pthread_get_thread_registers (t, &mc);
  int q = pthread_resume_thread (t);
  aux_result = (r == 0 && c1 == c2 && g == 0 && q == 0) ? 0
	       : 1 + (r != 0) * 2 + (c1 != c2) * 4 + (g != 0) * 8;
  return NULL;
}

/* ---- sockerr: errors from failing SWIs on an aux thread -------------- */

static int sock_fd = -1;

/* Each failing call 200 times; returns the number of wrong results.  */
static int
sock_errors (const char *where)
{
  int wrong = 0, n = 0;
  char buf[64];
  for (int i = 0; i < 200; i++)
    {
      errno = 12345;
      ssize_t r = recv (sock_fd, buf, sizeof buf, 0);
      int e = errno;
      if (r != -1 || (e != EWOULDBLOCK && e != EAGAIN))
	{
	  if (wrong++ < 3)
	    printf ("WRONG: %s: recv gave %d, errno %d\n", where, (int) r, e);
	}
      struct iovec iov = { buf, sizeof buf };
      struct msghdr mh;
      memset (&mh, 0, sizeof mh);
      mh.msg_iov = &iov;
      mh.msg_iovlen = 1;
      errno = 12345;
      r = recvmsg (sock_fd, &mh, 0);
      e = errno;
      if (r != -1 || (e != EWOULDBLOCK && e != EAGAIN))
	{
	  if (wrong++ < 3)
	    printf ("WRONG: %s: recvmsg gave %d, errno %d\n", where, (int) r, e);
	}
      errno = 12345;
      r = read (sock_fd, buf, sizeof buf);
      e = errno;
      if (r != -1 || (e != EWOULDBLOCK && e != EAGAIN))
	{
	  if (wrong++ < 3)
	    printf ("WRONG: %s: read gave %d, errno %d\n", where, (int) r, e);
	}
      errno = 12345;
      int fd = open ("/nonexistent/sockerr/file", O_RDONLY);
      e = errno;
      if (fd != -1 || e != ENOENT)
	{
	  if (wrong++ < 3)
	    printf ("WRONG: %s: open gave %d, errno %d\n", where, fd, e);
	  if (fd >= 0)
	    close (fd);
	}
      n += 4;
    }
  printf ("sockerr: %s: %d failing calls, %d wrong\n", where, n, wrong);
  return wrong;
}

/* What code built with UnixLib's headers before P13 reads: the global
   errno itself (its errno.h had "extern int errno;").  */
static int
old_header_errno (void)
{
#undef errno
  extern int errno;
  int e = errno;
#define errno (*__errno_location ())
  return e;
}

static void *
sock_aux (void *arg)
{
  (void) arg;
  if (tp ())
    {
      /* Not a check: shows what a library built with old headers sees.  */
      char buf[8];
      errno = 0;
      int r = recv (sock_fd, buf, sizeof buf, 0);
      int e = errno, old = old_header_errno ();
      printf ("sockerr: aux thread: recv %d: errno %d; the global errno, as "
	      "old headers read it, %d\n", r, e, old);
    }
  return (void *) (long) sock_errors (tp () ? "aux thread" : "aux thread (on this core)");
}

/* ---- slotgrow: the heap grows the wimpslot from an aux thread -------- */

static void *
slot_grower (void *arg)
{
  (void) arg;
  int blocks = 0;
  unsigned int sum = 0;
  for (int i = 0; i < 384; i++)
    {
      unsigned char *b = malloc (64 * 1024);
      if (b == NULL)
	break;
      memset (b, i & 0xff, 64 * 1024);
      sum += b[i * 97 % (64 * 1024)];
      blocks++;
    }
  printf ("slotgrow: %s: %d blocks of 64 KB filled (sum %u)\n",
	  tp () ? "aux thread" : "this core", blocks, sum);
  return (void *) (long) blocks;
}

/* ---- stdio: buffered reads and writes from an aux thread (P34) -------- */

#define STDIO_FILE "<Wimp$ScrapDir>.mwcstdio"
#define STDIO_SIZE (1 << 20)

static unsigned int
fwd_swis (void)
{
  /* MWC_ReadStats (level 2): word 13, SWIs sent to core 0.  */
  int num;
  unsigned int buf[128];
  if (!mwc || _swix (OS_SWINumberFromString, _IN(1) | _OUT(0), "MWC_ReadStats", &num))
    return 0;
  if (_swix (num | (1 << 17), _INR(0,1), buf, sizeof buf))
    return 0;
  return buf[13];
}

static unsigned char stdio_pat (long i) { return (unsigned char) (i * 7 + (i >> 9)); }

static void *
stdio_worker (void *arg)
{
  int piece = (int) (long) arg;
  long bad = 0;
  FILE *f = fopen (STDIO_FILE, "rb");
  if (f == NULL)
    return (void *) -1L;
  unsigned char b[4096];
  long pos = 0;
  while (pos < STDIO_SIZE)
    {
      size_t n = fread (b, 1, piece, f);
      if (n != (size_t) piece)
	{
	  bad++;
	  break;
	}
      for (int i = 0; i < piece; i++)
	if (b[i] != stdio_pat (pos + i))
	  bad++;
      pos += piece;
      if ((pos & 0xFFFF) == 0 && ftell (f) != pos)
	bad++;
    }
  if (fread (b, 1, 1, f) != 0 || !feof (f))
    bad++;
  fclose (f);
  return (void *) bad;
}

static void *
stdio_writer (void *arg)
{
  (void) arg;
  FILE *f = fopen (STDIO_FILE, "wb");
  if (f == NULL)
    return (void *) -1L;
  unsigned char b[4096];
  long bad = 0;
  for (long pos = 0; pos < STDIO_SIZE; pos += sizeof b)
    {
      for (int i = 0; i < (int) sizeof b; i++)
	b[i] = stdio_pat (pos + i);
      if (fwrite (b, 1, sizeof b, f) != sizeof b)
	bad++;
    }
  if (fclose (f) != 0)
    bad++;
  return (void *) bad;
}

static int
stdio_mode (void)
{
  pthread_t t;
  void *r;
  int bad = 0;
  unsigned int s0 = fwd_swis ();
  long long t0 = now_ns ();
  make (&t, stdio_writer, NULL);
  pthread_join (t, &r);
  unsigned int s1 = fwd_swis ();
  printf ("stdio: aux thread wrote 1 MB in 4 KB fwrites: %lld ms, %u SWIs to core 0, %ld wrong\n",
	  (now_ns () - t0) / 1000000, s1 - s0, (long) r);
  bad += (long) r != 0;
  int pieces[2] = { 4096, 8 };
  for (int k = 0; k < 2; k++)
    {
      s0 = fwd_swis ();
      t0 = now_ns ();
      make (&t, stdio_worker, (void *) (long) pieces[k]);
      pthread_join (t, &r);
      s1 = fwd_swis ();
      printf ("stdio: aux thread read 1 MB in %d-byte freads: %lld ms, %u SWIs to core 0, %ld wrong\n",
	      pieces[k], (now_ns () - t0) / 1000000, s1 - s0, (long) r);
      bad += (long) r != 0;
    }
  remove (STDIO_FILE);
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad != 0;
}

/* ---- mallocs: malloc/free from several aux threads at once (P36) ----- */

static unsigned int
mwc_stat (int word)
{
  int num;
  unsigned int buf[128];
  if (!mwc || _swix (OS_SWINumberFromString, _IN(1) | _OUT(0), "MWC_ReadStats", &num))
    return 0;
  if (_swix (num | (1 << 17), _INR(0,1), buf, sizeof buf))
    return 0;
  return buf[word];
}

#define MALLOC_PAIRS 100000

static int malloc_work;		/* busy loops between pairs */
static int malloc_vec;		/* (P40) sizes as growing vectors: 24 B to 12 KB */
static volatile unsigned int malloc_sink;

static void *
malloc_worker (void *arg)
{
  unsigned int seed = (unsigned int) (long) arg;
  void *keep[16] = { 0 };
  long bad = 0;
  for (int i = 0; i < MALLOC_PAIRS; i++)
    {
      seed = seed * 1103515245 + 12345;
      if (malloc_work < 0)
	{
	  unsigned int y = seed;
	  for (int w = 0; w < -malloc_work; w++)
	    y = y * 69069 + 1;
	  malloc_sink += y;
	  continue;
	}
      size_t n = malloc_vec ? (size_t) 24 << ((seed >> 16) % 10)
			    : 16 + ((seed >> 16) & 255);
      int k = (seed >> 8) & 15;
      free (keep[k]);
      keep[k] = malloc (n);
      if (keep[k] == NULL)
	bad++;
      else
	((char *) keep[k])[0] = (char) i;
      unsigned int x = seed;
      for (int w = 0; w < malloc_work; w++)
	x = x * 69069 + 1;
      malloc_sink += x;
    }
  for (int k = 0; k < 16; k++)
    free (keep[k]);
  if (tp () == NULL)
    bad += 1000000;		/* not on another core */
  return (void *) bad;
}

static int
mallocs_mode (int work)
{
  pthread_t t[4];
  void *r;
  long bad = 0;
  malloc_work = work;
  long long t0 = now_ns ();
  make (&t[0], malloc_worker, (void *) 1L);
  pthread_join (t[0], &r);
  bad += (long) r;
  long long one = now_ns () - t0;
  unsigned int f0 = mwc_stat (10);
  t0 = now_ns ();
  for (int i = 0; i < 4; i++)
    make (&t[i], malloc_worker, (void *) (long) (i + 2));
  for (int i = 0; i < 4; i++)
    {
      pthread_join (t[i], &r);
      bad += (long) r;
    }
  long long four = now_ns () - t0;
  unsigned int f1 = mwc_stat (10);
  printf ("mallocs (%d loops between): %d pairs: 1 aux thread %lld ms; 4 at once %lld ms "
	  "(%.2f of the one-thread time; 1.0 = no slower per pair); futex sleeps %u\n",
	  work, MALLOC_PAIRS, one / 1000000, four / 1000000,
	  one ? (double) four / one : 0.0, f1 - f0);
  if (bad >= 1000000)
    printf ("(some threads ran on this core: %ld)\n", bad / 1000000);
  /* The same loops with no malloc, to show what the cores give.  */
  malloc_work = -work;
  t0 = now_ns ();
  for (int i = 0; i < 4; i++)
    make (&t[i], malloc_worker, (void *) (long) (i + 2));
  for (int i = 0; i < 4; i++)
    pthread_join (t[i], &r);
  printf ("mallocs: the 4 threads with the work loops only: %lld ms\n", (now_ns () - t0) / 1000000);
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad != 0;
}

/* ---- lines: line-by-line text output to a file (P35) ----------------- */

static int
lines_mode (void)
{
  long long t0 = now_ns ();
  FILE *f = fopen (STDIO_FILE, "w");
  if (f == NULL)
    {
      printf ("FAIL: fopen\n");
      return 1;
    }
  for (int i = 0; i < 20000; i++)
    fprintf (f, "%d %d %d\n", i, i * 3, i * 7);
  fclose (f);
  long long w = now_ns () - t0;
  f = fopen (STDIO_FILE, "r");
  int bad = f == NULL;
  for (int i = 0; f && i < 20000; i++)
    {
      int a, b, c;
      if (fscanf (f, "%d %d %d", &a, &b, &c) != 3 || a != i || b != i * 3 || c != i * 7)
	{
	  bad++;
	  break;
	}
    }
  if (f)
    fclose (f);
  remove (STDIO_FILE);
  printf ("lines: 20000 lines with fprintf: %lld ms\n%s\n", w / 1000000, bad ? "FAIL" : "PASS");
  return bad != 0;
}

/* ---- (P37) large blocks in areas of their own ------------------------ */

/* This program's Block areas ("<heap name> Block"): how many, and
   whether ADDR (if not 0) is in one.  */
static int
block_areas (const void *addr, int *in)
{
  int n = 0, area = -1;
  if (in)
    *in = 0;
  for (;;)
    {
      if (_swix (OS_DynamicArea, _INR(0,1) | _OUT(1), 3, area, &area) != NULL
	  || area == -1)
	break;
      unsigned int base = 0, size = 0;
      const char *name = NULL;
      if (_swix (OS_DynamicArea, _INR(0,1) | _OUT(2) | _OUT(3) | _OUT(8), 2,
		 area, &size, &base, &name) != NULL || name == NULL)
	continue;
      size_t l = strlen (name);
      if (strncmp (name, "mwcruntest", 10) != 0 || l < 6
	  || strcmp (name + l - 6, " Block") != 0)
	continue;
      n++;
      if (in && addr && (unsigned int) addr - base < size)
	*in = 1;
    }
  return n;
}

static void *
big_worker (void *arg)
{
  int *bad = arg;
  unsigned char *p = malloc (40u << 20);
  int in;
  if (p == NULL || (block_areas (p, &in), !in))
    (*bad)++;
  if (p)
    {
      p[0] = 1;
      p[(40u << 20) - 1] = 2;
      free (p);
    }
  return NULL;
}

static int
bigblock_mode (void)
{
  int bad = 0, in, n;
  size_t big = 128u << 20;

  unsigned char *a = malloc (big);
  n = block_areas (a, &in);
  printf ("bigblock: 128 MB at %p: %d Block areas, in one: %d\n", a, n, in);
  if (a == NULL || !in || n < 1)
    bad++;
  if (a)
    {
      memset (a, 0x5a, big);
      if (a[0] != 0x5a || a[big - 1] != 0x5a)
	bad++;
    }

  unsigned char *c = calloc (20, 1u << 20);
  block_areas (c, &in);
  if (c == NULL || !in)
    bad++;
  else
    for (size_t i = 0; i < (20u << 20); i += 4093)
      if (c[i])
	{
	  bad++;
	  break;
	}
  if (c)
    {
      memset (c, 0x33, 20u << 20);
      unsigned char *c2 = realloc (c, 17u << 20);	/* shrink: in place */
      printf ("bigblock: realloc 20 to 17 MB: %s\n",
	      c2 == c ? "in place" : "moved");
      if (c2 != c || c2[(17u << 20) - 1] != 0x33)
	bad++;
      c = c2;
      unsigned char *c3 = realloc (c, 30u << 20);	/* grow: may move */
      printf ("bigblock: realloc 17 to 30 MB: %s\n",
	      c3 == c ? "in place" : "moved");
      if (c3 == NULL || c3[0] != 0x33 || c3[(17u << 20) - 1] != 0x33)
	bad++;
      else
	c = c3;
      free (c);
    }
  free (a);

  /* Small blocks still come from the heap.  */
  void *s = malloc (1u << 20);
  block_areas (s, &in);
  if (s == NULL || in)
    bad++;
  free (s);

  pthread_t t;
  if (make (&t, big_worker, &bad) == 0)
    pthread_join (t, NULL);
  else
    bad++;

  n = block_areas (NULL, NULL);
  printf ("bigblock: Block areas after the frees: %d\n", n);
  if (n != 0)
    bad++;
  printf ("bigblock: %d wrong\n%s\n", bad, bad ? "FAIL" : "PASS");
  return bad != 0;
}

static int
bigoff_mode (void)
{
  int in;
  void *p = malloc (32u << 20);
  int n = block_areas (p, &in);
  printf ("bigoff: 32 MB at %p, Block areas %d\n", p, n);
  int bad = p == NULL || n != 0 || in;
  free (p);
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}

static int
bigleak_mode (void)
{
  int in;
  void *p = malloc (20u << 20);
  block_areas (p, &in);
  printf ("bigleak: 20 MB in a Block area: %d; exiting without free\n", in);
  printf ("%s\n", in ? "PASS" : "FAIL");
  return !in;
}

static int
bigcount_mode (void)
{
  int n = block_areas (NULL, NULL);
  printf ("bigcount: mwcruntest Block areas left: %d\n%s\n", n,
	  n ? "FAIL" : "PASS");
  return n != 0;
}

/* ---- (P52) UnixLib$MallocStats, mallinfo -------------------------- */

#include <malloc.h>

#define MS_SLOTS 2000
static void *ms_p[2][MS_SLOTS];
static unsigned int ms_seed[2] = { 12345, 67890 };

static unsigned int
ms_rand (int k)
{
  ms_seed[k] = ms_seed[k] * 1103515245u + 12345u;
  return ms_seed[k] >> 8;
}

/* Fill and free blocks of mixed sizes, one in 16 of them 600 bytes to
   60 KB, for about SECS seconds (a fragmenting load).  */
static long
ms_churn (int k, double secs)
{
  long n = 0;
  long long end = now_ns () + (long long) (secs * 1e9);
  while (now_ns () < end)
    for (int r = 0; r < 4096; r++, n++)
      {
	unsigned int i = ms_rand (k) % MS_SLOTS, v = ms_rand (k);
	free (ms_p[k][i]);
	size_t sz = (v & 15) == 0 ? 600 + v % 60000 : 16 + v % 500;
	ms_p[k][i] = malloc (sz);
	if (ms_p[k][i])
	  memset (ms_p[k][i], k, sz < 64 ? sz : 64);
      }
  return n;
}

static void *
ms_worker (void *arg)
{
  (void) arg;
  return (void *) ms_churn (1, 2.5);
}

static int
mstats_mode (void)
{
  int bad = 0;
  struct mallinfo a = mallinfo ();
  printf ("mallinfo: arena %d in use %d free %d top %d\n", a.arena,
	  a.uordblks, a.fordblks, a.keepcost);
  if (a.arena <= 0 || a.uordblks + a.fordblks != a.arena)
    printf ("WRONG: in use + free != arena\n"), bad++;
  char *big = malloc (1u << 20);
  struct mallinfo b = mallinfo ();
  if (big == NULL || b.uordblks - a.uordblks < (1 << 20)
      || b.uordblks + b.fordblks != b.arena)
    printf ("WRONG: 1 MB block: in use %d -> %d\n", a.uordblks, b.uordblks),
      bad++;
  free (big);
  pthread_t t;
  make (&t, ms_worker, NULL);
  long n0 = ms_churn (0, 2.5);
  void *r;
  pthread_join (t, &r);
  printf ("churn: %ld + %ld malloc/free pairs\n", n0, (long) r);
  struct mallinfo c = mallinfo ();
  printf ("mallinfo: arena %d in use %d free %d (chunks %d, fast %d)"
	  " top %d mapped %d/%d\n", c.arena, c.uordblks, c.fordblks,
	  c.ordblks, c.smblks, c.keepcost, c.hblks, c.hblkhd);
  if (c.uordblks + c.fordblks != c.arena || c.ordblks < 2)
    printf ("WRONG: after the churn\n"), bad++;
  fflush (stdout);
  malloc_stats ();
  const char *f = getenv ("UnixLib$MallocStats");
  if (f == NULL)
    printf ("(UnixLib$MallocStats not set: file not checked)\n");
  else
    {
      FILE *fp = fopen (f, "r");
      char line[700], last[700] = "";
      int lines = 0, since = 0;
      while (fp && fgets (line, sizeof (line), fp))
	{
	  if (strncmp (line, "mallocstats ", 12) == 0)
	    lines++, strcpy (last, line);
	  if (strstr (line, "since last: malloc "))
	    since++;
	}
      if (fp)
	fclose (fp);
      printf ("stats file: %d lines, last: %s", lines, last);
      if (lines < 2 || since != lines)
	printf ("WRONG: expected 2 or more lines\n"), bad++;
    }
  for (int k = 0; k < 2; k++)
    for (int i = 0; i < MS_SLOTS; i++)
      free (ms_p[k][i]);
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad != 0;
}

/* (P46, 7 Dec) an aux thread with a block in a Block area calls abort ()
   or faults: run bigcount afterwards (none left).  */
static void *
abort_worker (void *arg)
{
  int in;
  void *p = malloc (20u << 20);
  block_areas (p, &in);
  printf ("aux thread: 20 MB in a Block area: %d; %s\n", in,
	  arg ? "faults" : "calls abort ()");
  fflush (stdout);
  if (arg == (void *) 2)
    {
      /* As WebKit's WTFCrash: a trap (an undefined instruction).  (Its
	 write to &BBADBEEF first doesn't fault on a Pi 4: something is
	 mapped there, so it's not done here.)  */
      __asm__ volatile ("udf #0" ::: "memory");
      printf ("WRONG: still running after the trap\n");
      fflush (stdout);
      return p;
    }
  else if (arg)
    {
      /* A data abort: this thread's stack guard page.  */
      pthread_attr_t a;
      pthread_getattr_np (pthread_self (), &a);
      volatile char c = *((volatile char *) a.stackaddr - 4096);
      (void) c;
    }
  else
    abort ();
  printf ("WRONG: still running\n");
  return p;
}

/* ---- (P54) the own mmap area and its cache ----------------------------- */

#include <sys/mman.h>
extern int __pmp_stats (unsigned int *);

static int mc_cache_on;

/* Pairs of malloc/free of 100 KB to 2 MB, 8 live, each filled and
   checked; the SWIs the own mmap area made, per pair.  */
static void *
mc_churn (void *arg)
{
  long bad = 0;
  int k = arg != NULL;
  unsigned int seed = 777 + k;
  char *live[8] = { 0 };
  size_t len[8] = { 0 };
  for (int n = 0; n < 2000; n++)
    {
      int i = n & 7;
      if (live[i])
	{
	  if (live[i][0] != (char) i || live[i][len[i] - 1] != (char) ~i)
	    bad++;
	  free (live[i]);
	}
      seed = seed * 1103515245u + 12345u;
      len[i] = 100000 + (seed >> 8) % 1900000;
      live[i] = malloc (len[i]);
      if (!live[i])
	{
	  bad++;
	  continue;
	}
      live[i][0] = (char) i;
      live[i][len[i] - 1] = (char) ~i;
    }
  for (int i = 0; i < 8; i++)
    free (live[i]);
  return (void *) bad;
}

/* 2026 (P110): fresh mmaps claim pages ahead into the cache.  ULMaps
   maps of 64 KB, kept, each filled after a check that it came zeroed
   (pages taken ahead weren't zeroed when claimed); then all unmapped.
   On this core, then another.  SWIs per map, and pages taken ahead.  */
extern unsigned int __pmp_stats_ahead (void);

static void *
ah_maps (void *arg)
{
  (void) arg;
  const char *e = getenv ("ULMaps");
  int n = e ? atoi (e) : 200;
  if (n < 1 || n > 2000)
    n = 200;
  char **m = calloc (n, sizeof (char *));
  long bad = 0;
  if (!m)
    return (void *) 1;
  for (int i = 0; i < n; i++)
    {
      m[i] = mmap (NULL, 65536, PROT_READ | PROT_WRITE,
		   MAP_PRIVATE | MAP_ANON, -1, 0);
      if (m[i] == MAP_FAILED)
	{
	  m[i] = NULL;
	  bad++;
	  continue;
	}
      for (int k = 0; k < 65536; k += 4)
	if (*(int *) (m[i] + k))
	  {
	    bad++;
	    break;
	  }
      memset (m[i], 0x5A + i, 65536);
    }
  for (int i = 0; i < n; i++)
    if (m[i])
      {
	if (m[i][0] != (char) (0x5A + i) || m[i][65535] != (char) (0x5A + i))
	  bad++;
	munmap (m[i], 65536);
      }
  /* And again: from the cache now, zeroed.  */
  for (int i = 0; i < n; i++)
    {
      m[i] = mmap (NULL, 65536, PROT_READ | PROT_WRITE,
		   MAP_PRIVATE | MAP_ANON, -1, 0);
      if (m[i] == MAP_FAILED)
	{
	  m[i] = NULL;
	  bad++;
	  continue;
	}
      for (int k = 0; k < 65536; k += 4)
	if (*(int *) (m[i] + k))
	  {
	    bad++;
	    break;
	  }
    }
  for (int i = 0; i < n; i++)
    if (m[i])
      munmap (m[i], 65536);
  free (m);
  return (void *) bad;
}

/* 2026 (P112): executable maps served from the cache.  A read/write
   map (claiming ahead), then read/write/execute maps of 64 KB that take
   cached pages: code written there must run (a prefetch abort before).
   Then a read/write map unmapped and mapped again as read/write/execute.
   On this core, then another.  */
static void *
ah_exec (void *arg)
{
  (void) arg;
  long bad = 0;
  for (int round = 0; round < 2; round++)
    {
      char *rw = mmap (NULL, 65536, PROT_READ | PROT_WRITE,
		       MAP_PRIVATE | MAP_ANON, -1, 0);
      if (rw == MAP_FAILED)
	return (void *) 100;
      memset (rw, 1, 65536);
      if (round)
	munmap (rw, 65536);
      for (int i = 0; i < 4; i++)
	{
	  unsigned *x = mmap (NULL, 65536,
			      PROT_READ | PROT_WRITE | PROT_EXEC,
			      MAP_PRIVATE | MAP_ANON, -1, 0);
	  if (x == MAP_FAILED)
	    {
	      bad++;
	      continue;
	    }
	  unsigned *at = x + (i * 4096 + 100) / 4;
	  at[0] = 0xE3A00000u | (40 + i);	/* mov r0, #40+i */
	  at[1] = 0xE12FFF1Eu;			/* bx lr */
	  __builtin___clear_cache ((char *) at, (char *) (at + 2));
	  int (*fn) (void) = (int (*) (void)) at;
	  if (fn () != 40 + i)
	    bad++;
	  munmap (x, 65536);
	}
      if (!round)
	munmap (rw, 65536);
    }
  return (void *) bad;
}

static int
mapexec_mode (void)
{
  int bad = 0;
  for (int k = 0; k < 2; k++)
    {
      void *res;
      if (k == 0)
	res = ah_exec (NULL);
      else
	{
	  pthread_t t;
	  make (&t, ah_exec, NULL);
	  pthread_join (t, &res);
	}
      printf ("mapexec on %s: 8 read/write/execute maps after read/write"
	      " ones, code run in each; %ld wrong\n",
	      k ? "another core" : "this core", (long) res);
      if (res != NULL)
	bad++;
    }
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}

/* 2026 (P116): anonymous maps of 2 GB and more are refused at once
   (ENOMEM), with no area made; 64 MB still reserves.  */
static int
bigmap_mode (void)
{
  int bad = 0;
  unsigned int v0[8], v1[8];
  void *probe = mmap (NULL, 4096, PROT_READ | PROT_WRITE,
		      MAP_PRIVATE | MAP_ANON, -1, 0);
  if (probe == MAP_FAILED || !__pmp_stats (v0))
    {
      printf ("WRONG: no own mmap area\nFAIL\n");
      return 1;
    }
  static const unsigned mb[] = { 3800, 2900, 2048 };
  for (int i = 0; i < 3; i++)
    {
      errno = 0;
      long long t0 = now_ns ();
      void *p = mmap (NULL, (size_t) mb[i] << 20, PROT_NONE,
		      MAP_PRIVATE | MAP_ANON, -1, 0);
      long long us = (now_ns () - t0) / 1000;
      int e = errno;
      __pmp_stats (v1);
      printf ("bigmap: %u MB PROT_NONE: %s (errno %d) in %lld us, areas %u\n",
	      mb[i], p == MAP_FAILED ? "refused" : "MAPPED", e, us, v1[7]);
      if (p != MAP_FAILED)
	{
	  munmap (p, (size_t) mb[i] << 20);
	  bad++;
	}
      else if (e != ENOMEM || v1[7] != v0[7])
	bad++;
    }
  void *q = mmap (NULL, 64u << 20, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);
  printf ("bigmap: 64 MB PROT_NONE: %s\n", q == MAP_FAILED ? "FAILED" : "ok");
  if (q == MAP_FAILED)
    bad++;
  else
    munmap (q, 64u << 20);
  munmap (probe, 4096);
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}

/* 2026 (P115, Octave's gap 27): joins after Wimp_CloseDown, which ends
   the task's threads on other cores and frees MWC's records of them.
   One thread still running (sleeping), one that ended by returning 77
   before; both joined after the close: they must return (it hung).  */
static volatile int cd_stop;

static void *
cd_sleeper (void *arg)
{
  (void) arg;
  while (!cd_stop)
    usleep (2000);
  return (void *) 5;
}

static void *
cd_quick (void *arg)
{
  (void) arg;
  return (void *) 77;
}

static int
closedown_mode (void)
{
  int bad = 0;
  int task = 0;
  if (_swix (0x400C0, _INR (0, 3) | _OUT (1), 310, 0x4B534154, "ULCloseDown",
	     0, &task))
    {
      printf ("WRONG: Wimp_Initialise failed\nFAIL\n");
      return 1;
    }
  pthread_t s, q;
  if (make (&s, cd_sleeper, NULL) || make (&q, cd_quick, NULL))
    {
      printf ("WRONG: threads not made\nFAIL\n");
      return 1;
    }
  usleep (50000);			/* q has ended, s sleeps */
  _swix (0x400DD, _INR (0, 1), task, 0x4B534154);	/* Wimp_CloseDown */
  cd_stop = 1;		/* if MWC didn't end it, it ends (and fails) */
  long long t0 = now_ns ();
  void *rs = (void *) -1, *rq = (void *) -1;
  int es = pthread_join (s, &rs);
  int eq = pthread_join (q, &rq);
  long long us = (now_ns () - t0) / 1000;
  printf ("closedown: joins after Wimp_CloseDown returned in %lld us: "
	  "sleeper %d (%p), ended one %d (%p)\n", us, es, rs, eq, rq);
  if (es != 0 || rs != PTHREAD_CANCELED)
    bad++;
  if (eq != 0 || rq != (void *) 77)
    bad++;
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}

/* 2026 (P117): pread and pwrite leave the position remembered, not set
   back at once.  The position other calls see must be unchanged:
   read after preads, lseek SEEK_CUR, a dup's position, write after
   pwrite, the end of file, a position past the end.  Then 2,000 preads
   of 512 bytes on another core, timed (each SWI there waits for core 0).  */
static int pr_fd;
static long long pr_us;

static void *
pr_worker (void *arg)
{
  (void) arg;
  char buf[512];
  long bad = 0;
  long long t0 = now_ns ();
  for (int i = 0; i < 2000; i++)
    {
      off_t off = (off_t) ((i * 7919) % 120) * 512;
      if (pread (pr_fd, buf, 512, off) != 512
	  || buf[0] != (char) (off / 512) || buf[511] != (char) (off / 512))
	bad++;
    }
  pr_us = (now_ns () - t0) / 1000;
  return (void *) bad;
}

static int
preadmix_mode (void)
{
  int bad = 0;
  const char *name = "<Wimp$ScrapDir>.ULPreadMix";
  int fd = open (name, O_RDWR | O_CREAT | O_TRUNC, 0644);
  if (fd < 0)
    {
      printf ("WRONG: can't open %s\nFAIL\n", name);
      return 1;
    }
  char blk[512], buf[512];
  for (int i = 0; i < 128; i++)
    {
      memset (blk, i, sizeof blk);
      write (fd, blk, sizeof blk);
    }
  lseek (fd, 1000, SEEK_SET);
  for (int i = 0; i < 50; i++)
    pread (fd, buf, 100, 5000 + i * 300);
#define PCHK(c, what) do { if (!(c)) { printf ("WRONG: %s\n", what); bad++; } } while (0)
  PCHK (lseek (fd, 0, SEEK_CUR) == 1000, "lseek SEEK_CUR after preads");
  PCHK (read (fd, buf, 24) == 24 && buf[0] == 1 && buf[23] == 1,
	"read after preads continues at 1000");
  int fd2 = dup (fd);
  pread (fd2, buf, 10, 0);
  PCHK (lseek (fd2, 0, SEEK_CUR) == 1024, "a dup's position after its pread");
  PCHK (pwrite (fd, "ABCD", 4, 64) == 4, "pwrite");
  PCHK (write (fd, "WXYZ", 4) == 4, "write after pwrite");
  PCHK (pread (fd, buf, 4, 1024) == 4 && memcmp (buf, "WXYZ", 4) == 0,
	"write went to the position (1024)");
  PCHK (pread (fd, buf, 4, 64) == 4 && memcmp (buf, "ABCD", 4) == 0,
	"pwrite went to 64");
  lseek (fd, 0, SEEK_END);
  pread (fd, buf, 10, 0);
  PCHK (read (fd, buf, 10) == 0, "read at the end after a pread: end of file");
  lseek (fd, 70000, SEEK_SET);
  pread (fd, buf, 10, 100);
  PCHK (read (fd, buf, 10) == 0, "read past the end after a pread: end of file");
  PCHK (write (fd, "Q", 1) == 1, "write past the end after a pread");
  PCHK (pread (fd, buf, 1, 70000) == 1 && buf[0] == 'Q', "it went to 70000");
  PCHK (pread (fd, buf, 1, 66000) == 1 && buf[0] == 0, "the gap is zeros");
  close (fd2);
  /* Timing on another core.  */
  lseek (fd, 0, SEEK_SET);
  for (int i = 0; i < 128; i++)
    {
      memset (blk, i, sizeof blk);
      write (fd, blk, sizeof blk);
    }
  pr_fd = fd;
  pthread_t t;
  void *res;
  make (&t, pr_worker, NULL);
  pthread_join (t, &res);
  printf ("preadmix: 2000 preads of 512 bytes on another core: %lld us"
	  " (%lld us each); %ld wrong\n", pr_us, pr_us / 2000, (long) res);
  if (res != NULL)
    bad++;
  close (fd);
  remove (name);
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}

/* 2026 (P122): on another core, lseek only remembers the position and
   read reads at it (OS_GBPB 3), and a read into memory UnixLib knows
   isn't a stack (an anonymous mmap, the heap) doesn't ask ARMEABISupport
   (Multicore, 15 Dec: four SWIs to core 0 per lseek + read, now one).
   The positions every other call sees must be as before: checked on the
   aux thread, with a read-only and a read/write descriptor, then
   lseek + read of 4 KB at scattered places for 2 s, into an anonymous
   mmap and into a stack buffer, every byte checked.  */
#define LR_SZ (256 * 1024)
static const char *lr_name = "<Wimp$ScrapDir>.ULLseekRead";
static long lr_reads_map, lr_reads_stack;

static unsigned char
lr_byte (unsigned pos)
{
  return (unsigned char) (pos * 13 + (pos >> 9));
}

static void *
lr_worker (void *arg)
{
  (void) arg;
  long bad = 0;
  char b[64];
#define LCHK(c, what) do { if (!(c)) { printf ("WRONG: %s\n", what); bad++; } } while (0)
  /* Read-only.  */
  int fd = open (lr_name, O_RDONLY);
  LCHK (fd >= 0, "open read-only");
  LCHK (lseek (fd, 1000, SEEK_SET) == 1000, "lseek 1000");
  LCHK (lseek (fd, 0, SEEK_CUR) == 1000, "SEEK_CUR after lseek");
  LCHK (read (fd, b, 10) == 10 && (unsigned char) b[0] == lr_byte (1000)
	&& (unsigned char) b[9] == lr_byte (1009), "read at 1000");
  LCHK (read (fd, b, 10) == 10 && (unsigned char) b[0] == lr_byte (1010),
	"next read continues at 1010");
  LCHK (lseek (fd, 0, SEEK_CUR) == 1020, "SEEK_CUR after reads");
  LCHK (lseek (fd, 5, SEEK_CUR) == 1025, "SEEK_CUR +5");
  LCHK (read (fd, b, 1) == 1 && (unsigned char) b[0] == lr_byte (1025),
	"read after SEEK_CUR");
  LCHK (lseek (fd, -10, SEEK_END) == LR_SZ - 10, "SEEK_END - 10");
  LCHK (read (fd, b, 64) == 10 && (unsigned char) b[0] == lr_byte (LR_SZ - 10),
	"short read at the end");
  LCHK (read (fd, b, 64) == 0, "then end of file");
  LCHK (lseek (fd, LR_SZ + 5000, SEEK_SET) == LR_SZ + 5000, "lseek past the end");
  LCHK (read (fd, b, 10) == 0, "read past the end: end of file");
  LCHK (lseek (fd, 0, SEEK_CUR) == LR_SZ + 5000, "still past the end");
  LCHK (lseek (fd, LR_SZ, SEEK_SET) == LR_SZ && read (fd, b, 10) == 0,
	"read at the end: end of file");
  LCHK (lseek (fd, 7, SEEK_SET) == 7 && pread (fd, b, 4, 2000) == 4
	&& (unsigned char) b[0] == lr_byte (2000), "pread after lseek");
  LCHK (read (fd, b, 2) == 2 && (unsigned char) b[0] == lr_byte (7),
	"read after pread continues at 7");
  int fd2 = dup (fd);
  LCHK (lseek (fd2, 3000, SEEK_SET) == 3000 && lseek (fd, 0, SEEK_CUR) == 3000,
	"a dup shares the position");
  close (fd2);
  close (fd);
  /* Read/write: past the end is only remembered; a write there fills
     the gap with zeros.  */
  fd = open (lr_name, O_RDWR);
  LCHK (fd >= 0, "open read/write");
  LCHK (lseek (fd, LR_SZ + 100, SEEK_SET) == LR_SZ + 100 && read (fd, b, 4) == 0,
	"read/write: read past the end: end of file");
  struct stat st;
  LCHK (fstat (fd, &st) == 0 && st.st_size == LR_SZ, "not extended by it");
  LCHK (lseek (fd, 500, SEEK_SET) == 500 && write (fd, "WXYZ", 4) == 4,
	"write after lseek");
  LCHK (lseek (fd, 0, SEEK_CUR) == 504, "position after the write");
  LCHK (lseek (fd, 498, SEEK_SET) == 498 && read (fd, b, 8) == 8
	&& memcmp (b + 2, "WXYZ", 4) == 0 && (unsigned char) b[0] == lr_byte (498)
	&& (unsigned char) b[7] == lr_byte (505), "read back around it");
  LCHK (lseek (fd, LR_SZ + 100, SEEK_SET) == LR_SZ + 100 && write (fd, "Q", 1) == 1,
	"write past the end");
  LCHK (fstat (fd, &st) == 0 && st.st_size == LR_SZ + 101, "extended to it");
  LCHK (lseek (fd, LR_SZ + 50, SEEK_SET) == LR_SZ + 50 && read (fd, b, 51) == 51
	&& b[0] == 0 && b[49] == 0 && b[50] == 'Q', "the gap is zeros");
  LCHK (ftruncate (fd, LR_SZ) == 0, "truncate back");
  LCHK (lseek (fd, 500, SEEK_SET) == 500, "lseek 500");
  {
    char put[4] = { (char) lr_byte (500), (char) lr_byte (501),
		    (char) lr_byte (502), (char) lr_byte (503) };
    LCHK (write (fd, put, 4) == 4, "put the bytes back");
  }
  close (fd);
  /* lseek + read for 2 s each, into an anonymous mmap, then a stack
     buffer.  */
  fd = open (lr_name, O_RDONLY);
  unsigned char *map = mmap (0, 4096, PROT_READ | PROT_WRITE,
			     MAP_PRIVATE | MAP_ANON, -1, 0);
  unsigned char stk[4096];
  for (int which = 0; which < 2; which++)
    {
      unsigned char *buf = which ? stk : map;
      long n = 0;
      unsigned pos = 0;
      long long t0 = now_ns ();
      while (now_ns () - t0 < 2000000000LL)
	{
	  pos = (pos + 7 * 4096 + 123) % (LR_SZ - 4096);
	  if (lseek (fd, pos, SEEK_SET) != (off_t) pos
	      || read (fd, buf, 4096) != 4096)
	    {
	      bad++;
	      continue;
	    }
	  for (int i = 0; i < 4096; i += 97)
	    if (buf[i] != lr_byte (pos + i))
	      {
		bad++;
		break;
	      }
	  n++;
	}
      if (which)
	lr_reads_stack = n;
      else
	lr_reads_map = n;
    }
  munmap (map, 4096);
  close (fd);
  return (void *) bad;
}

static int
lseekread_mode (void)
{
  FILE *f = fopen (lr_name, "wb");
  if (f == NULL)
    {
      printf ("WRONG: can't make %s\nFAIL\n", lr_name);
      return 1;
    }
  for (unsigned i = 0; i < LR_SZ; i++)
    fputc (lr_byte (i), f);
  fclose (f);
  pthread_t t;
  void *res = (void *) 1;
  if (make (&t, lr_worker, NULL) == 0)
    pthread_join (t, &res);
  remove (lr_name);
  printf ("lseekread: on another core, lseek + read of 4 KB in 2 s: %ld into"
	  " an mmap, %ld into a stack buffer; %ld wrong\n", lr_reads_map,
	  lr_reads_stack, (long) res);
  printf ("%s\n", res ? "FAIL" : "PASS");
  return res != NULL;
}

/* (P174, from Multicore) lockfair: a thread on another core calls pread
   (4 KB, then 64 KB) again and again, while core 0 asks for the big lock
   every millisecond or so (pread of 1 byte).  Core 0's longest wait for a
   call must be under 200 ms (a task window takes up to about 90 itself).  Before, it could wait until the reads
   stopped.  The reads stop by themselves after 3 s, or the seconds given
   as an argument (to kill the thread meanwhile with *MWCKill: core 0 must
   carry on).  */
static volatile int lf_stop;
static volatile long lf_reads;
static int lf_fd, lf_size;
static long long lf_ns = 2500000000LL;

static void *
lf_worker (void *arg)
{
  static char buf[65536];
  long long t0 = now_ns ();
  unsigned pos = 0;
  long bad = 0;
  while (!lf_stop && now_ns () - t0 < lf_ns + 500000000LL)
    {
      if (pread (lf_fd, buf, lf_size, pos) != lf_size)
	bad++;
      pos = (pos + lf_size) & (LR_SZ - 65536 - 1);
      lf_reads++;
    }
  return (void *) bad;
}

static int
lockfair_mode (void)
{
  static const int sizes[2] = { 4096, 65536 };
  int bad = 0;
  FILE *f = fopen (lr_name, "wb");
  if (f == NULL)
    {
      printf ("WRONG: can't make %s\nFAIL\n", lr_name);
      return 1;
    }
  for (unsigned i = 0; i < LR_SZ; i++)
    fputc (lr_byte (i), f);
  fclose (f);
  lf_fd = open (lr_name, O_RDONLY);
  for (int k = 0; k < 2; k++)
    {
      lf_size = sizes[k];
      lf_stop = 0;
      lf_reads = 0;
      pthread_t t;
      void *res = (void *) 1;
      if (make (&t, lf_worker, NULL) != 0)
	{
	  printf ("WRONG: no thread\n");
	  bad++;
	  break;
	}
      long calls = 0, over = 0;
      long long t0 = now_ns (), longest = 0, sum = 0, a, b = t0;
      while (b - t0 < lf_ns)
	{
	  char c;
	  a = now_ns ();
	  if (pread (lf_fd, &c, 1, 5) != 1 || (unsigned char) c != lr_byte (5))
	    bad++;
	  b = now_ns ();
	  calls++;
	  sum += b - a;
	  if (b - a > longest)
	    longest = b - a;
	  if (b - a > 20000000LL)
	    over++;
	  while (now_ns () - b < 1000000LL)
	    ;
	}
      long reads = lf_reads;
      lf_stop = 1;
      pthread_join (t, &res);
      printf ("lockfair: %d KB reads on another core: %ld in %lld ms; core 0:"
	      " %ld calls, %lld us each, longest %lld us, %ld over 20 ms\n",
	      lf_size >> 10, reads, lf_ns / 1000000, calls, sum / calls / 1000, longest / 1000,
	      over);
      if (res != NULL)
	printf ("WRONG: %ld bad reads\n", (long) res), bad++;
      if (longest > 200000000LL)
	printf ("WRONG: core 0 was kept waiting\n"), bad++;
      if (reads < 20)
	printf ("WRONG: the worker hardly read\n"), bad++;
    }
  close (lf_fd);
  remove (lr_name);
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad != 0;
}

/* 2026: register integrity on core 0 while workers send SWIs (riscos-mesa,
   16 Dec: 0 A.D.'s main thread on core 0 had r2 replaced by r10's value
   between two register-only instructions, with its task pool on the
   workers).  Core-0 threads (the main thread too), switched by UnixLib's
   ticker, run an ARM loop that keeps r0-r12 in a known relation and checks
   it at every step; aux threads meanwhile send SWIs to core 0 (getenv:
   OS_ReadVarVal; lseek + read: OS_Args, OS_GBPB) as fast as they can.
   Any register changed behind the code's back is caught, with all 13.  */
extern int rc_spin (void);
unsigned int rc_regs[13];
__asm__ (".text\n"
	 ".arm\n"
	 ".align 2\n"
	 ".global rc_spin\n"
	 ".type rc_spin, %function\n"
	 "rc_spin:\n\t"
	 "push {r4-r11, lr}\n\t"
	 "mov r0, #0\n\t"
	 "mov r1, #0x01000000\n\t"
	 "mov r2, #0x02000000\n\t"
	 "mov r3, #0x03000000\n\t"
	 "mov r4, #0x04000000\n\t"
	 "mov r5, #0x05000000\n\t"
	 "mov r6, #0x06000000\n\t"
	 "mov r7, #0x07000000\n\t"
	 "mov r8, #0x08000000\n\t"
	 "mov r9, #0x09000000\n\t"
	 "mov r10, #0x0a000000\n\t"
	 "mov r11, #0x0b000000\n\t"
	 "mov r12, #0x0c000000\n"
	 "1:\n\t"
	 "eor lr, r1, r0\n\tcmp lr, #0x01000000\n\tbne 9f\n\t"
	 "eor lr, r2, r0\n\tcmp lr, #0x02000000\n\tbne 9f\n\t"
	 "eor lr, r3, r0\n\tcmp lr, #0x03000000\n\tbne 9f\n\t"
	 "eor lr, r4, r0\n\tcmp lr, #0x04000000\n\tbne 9f\n\t"
	 "eor lr, r5, r0\n\tcmp lr, #0x05000000\n\tbne 9f\n\t"
	 "eor lr, r6, r0\n\tcmp lr, #0x06000000\n\tbne 9f\n\t"
	 "eor lr, r7, r0\n\tcmp lr, #0x07000000\n\tbne 9f\n\t"
	 "eor lr, r8, r0\n\tcmp lr, #0x08000000\n\tbne 9f\n\t"
	 "eor lr, r9, r0\n\tcmp lr, #0x09000000\n\tbne 9f\n\t"
	 "eor lr, r10, r0\n\tcmp lr, #0x0a000000\n\tbne 9f\n\t"
	 "eor lr, r11, r0\n\tcmp lr, #0x0b000000\n\tbne 9f\n\t"
	 "eor lr, r12, r0\n\tcmp lr, #0x0c000000\n\tbne 9f\n\t"
	 "add r0, r0, #1\n\tadd r1, r1, #1\n\tadd r2, r2, #1\n\t"
	 "add r3, r3, #1\n\tadd r4, r4, #1\n\tadd r5, r5, #1\n\t"
	 "add r6, r6, #1\n\tadd r7, r7, #1\n\tadd r8, r8, #1\n\t"
	 "add r9, r9, #1\n\tadd r10, r10, #1\n\tadd r11, r11, #1\n\t"
	 "add r12, r12, #1\n\t"
	 "tst r0, #0x100000\n\t"
	 "beq 1b\n\t"
	 "mov r0, #0\n\t"
	 "pop {r4-r11, pc}\n"
	 "9:\n\t"
	 "ldr lr, =rc_regs\n\t"
	 "stmia lr, {r0-r12}\n\t"
	 "mov r0, #1\n\t"
	 "pop {r4-r11, pc}\n\t"
	 ".ltorg\n"
	 ".size rc_spin, .-rc_spin\n");

/* The same loop for 32K steps (about 10 ms): the Wimp variant polls
   between calls, as a game's main loop does each frame.  */
extern int rc_spin_short (void);
__asm__ (".text\n"
	 ".arm\n"
	 ".align 2\n"
	 ".global rc_spin_short\n"
	 ".type rc_spin_short, %function\n"
	 "rc_spin_short:\n\t"
	 "push {r4-r11, lr}\n\t"
	 "mov r0, #0\n\t"
	 "mov r1, #0x01000000\n\tmov r2, #0x02000000\n\tmov r3, #0x03000000\n\t"
	 "mov r4, #0x04000000\n\tmov r5, #0x05000000\n\tmov r6, #0x06000000\n\t"
	 "mov r7, #0x07000000\n\tmov r8, #0x08000000\n\tmov r9, #0x09000000\n\t"
	 "mov r10, #0x0a000000\n\tmov r11, #0x0b000000\n\tmov r12, #0x0c000000\n"
	 "1:\n\t"
	 "eor lr, r1, r0\n\tcmp lr, #0x01000000\n\tbne 9f\n\t"
	 "eor lr, r2, r0\n\tcmp lr, #0x02000000\n\tbne 9f\n\t"
	 "eor lr, r3, r0\n\tcmp lr, #0x03000000\n\tbne 9f\n\t"
	 "eor lr, r4, r0\n\tcmp lr, #0x04000000\n\tbne 9f\n\t"
	 "eor lr, r5, r0\n\tcmp lr, #0x05000000\n\tbne 9f\n\t"
	 "eor lr, r6, r0\n\tcmp lr, #0x06000000\n\tbne 9f\n\t"
	 "eor lr, r7, r0\n\tcmp lr, #0x07000000\n\tbne 9f\n\t"
	 "eor lr, r8, r0\n\tcmp lr, #0x08000000\n\tbne 9f\n\t"
	 "eor lr, r9, r0\n\tcmp lr, #0x09000000\n\tbne 9f\n\t"
	 "eor lr, r10, r0\n\tcmp lr, #0x0a000000\n\tbne 9f\n\t"
	 "eor lr, r11, r0\n\tcmp lr, #0x0b000000\n\tbne 9f\n\t"
	 "eor lr, r12, r0\n\tcmp lr, #0x0c000000\n\tbne 9f\n\t"
	 "add r0, r0, #1\n\tadd r1, r1, #1\n\tadd r2, r2, #1\n\t"
	 "add r3, r3, #1\n\tadd r4, r4, #1\n\tadd r5, r5, #1\n\t"
	 "add r6, r6, #1\n\tadd r7, r7, #1\n\tadd r8, r8, #1\n\t"
	 "add r9, r9, #1\n\tadd r10, r10, #1\n\tadd r11, r11, #1\n\t"
	 "add r12, r12, #1\n\t"
	 "tst r0, #0x8000\n\t"
	 "beq 1b\n\t"
	 "mov r0, #0\n\t"
	 "pop {r4-r11, pc}\n"
	 "9:\n\t"
	 "ldr lr, =rc_regs\n\t"
	 "stmia lr, {r0-r12}\n\t"
	 "mov r0, #1\n\t"
	 "pop {r4-r11, pc}\n\t"
	 ".ltorg\n"
	 ".size rc_spin_short, .-rc_spin_short\n");

static volatile int rc_stop, rc_bad;
static volatile long rc_swis;
static const char *rc_name = "<Wimp$ScrapDir>.ULRegCheck";

static void
rc_report (const char *who)
{
  if (rc_bad++ < 3)
    {
      printf ("WRONG (%s): registers r0-r12:", who);
      for (int i = 0; i < 13; i++)
	printf (" %08X", rc_regs[i]);
      printf ("\n");
      for (int i = 1; i < 13; i++)
	if ((rc_regs[i] ^ rc_regs[0]) != (unsigned) i << 24)
	  {
	    unsigned want = rc_regs[0] | ((unsigned) i << 24);
	    int from = -1;
	    for (int j = 0; j < 13; j++)
	      if (j != i && rc_regs[i] == rc_regs[j])
		from = j;
	    printf ("  r%d is %08X, should be %08X%s", i, rc_regs[i], want,
		    from >= 0 ? " (another register's value: r" : "");
	    if (from >= 0)
	      printf ("%d)", from);
	    printf ("\n");
	  }
    }
}

static void *
rc_core0 (void *arg)
{
  long n = 0;
  while (!rc_stop)
    {
      if (rc_spin () != 0)
	rc_report ((const char *) arg);
      n++;
    }
  return (void *) n;
}

static void *
rc_sender (void *arg)
{
  (void) arg;
  long n = 0;
  int fd = open (rc_name, O_RDONLY);
  char buf[256];
  while (!rc_stop)
    {
      if (getenv ("Wimp$ScrapDir") == NULL)
	n += 0;
      if (fd >= 0)
	{
	  lseek (fd, (n * 97) % 3000, SEEK_SET);
	  (void) read (fd, buf, sizeof buf);
	}
      n++;
    }
  if (fd >= 0)
    close (fd);
  __atomic_add_fetch (&rc_swis, n, __ATOMIC_RELAXED);
  return NULL;
}

static int rc_wimp;

static int
regcheck_mode (int seconds)
{
  setvbuf (stdout, NULL, _IONBF, 0);
  printf ("regcheck: start\n");
  FILE *f = fopen (rc_name, "wb");
  if (f)
    {
      for (int i = 0; i < 4096; i++)
	fputc (i & 255, f);
      fclose (f);
    }
  pthread_attr_t c0;
  pthread_attr_init (&c0);
  pthread_attr_setmwc_np (&c0, 0);
  pthread_t c[3], w[3];
  static const char *names[3] = { "core-0 thread 1", "core-0 thread 2",
				  "core-0 thread 3" };
  int nc = 0, nw = 0;
  for (int i = 0; i < 3; i++)
    if (pthread_create (&c[nc], &c0, rc_core0, (void *) names[i]) == 0)
      nc++;
  for (int i = 0; i < 3; i++)
    if (make (&w[nw], rc_sender, NULL) == 0)
      nw++;
  printf ("regcheck: %d core-0 threads and %d senders made\n", nc, nw);
  long main_n = 0, polls = 0;
  int task = 0;
  /* (regcheck wimp) The main thread is a Wimp task that polls between
     short bursts, as 0 A.D.'s does each frame: MWC then serves the
     workers' SWIs in this task's turns, and doorbells come while core 0
     runs the main thread in USR mode between polls.  */
  if (rc_wimp
      && _swix (0x400C0, _INR (0, 3) | _OUT (1), 310, 0x4B534154,
		"ULRegCheck", 0, &task) != NULL)
    {
      printf ("regcheck: Wimp_Initialise failed\n");
      task = 0;
    }
  long long t0 = now_ns ();
  while (now_ns () - t0 < (long long) seconds * 1000000000LL)
    {
      if (task)
	{
	  int block[64];
	  int reason = 0;
	  for (int k = 0; k < 4; k++)
	    {
	      if (rc_spin_short () != 0)
		rc_report ("main thread (Wimp)");
	      main_n++;
	    }
	  /* Wimp_Poll, null events wanted.  */
	  if (_swix (0x400C7, _INR (0, 1) | _OUT (0), 0, block, &reason)
	      == NULL)
	    polls++;
	}
      else
	{
	  if (rc_spin () != 0)
	    rc_report ("main thread");
	  main_n++;
	}
    }
  if (task)
    {
      printf ("regcheck: %ld Wimp_Polls; main loops are 32K steps\n", polls);
      _swix (0x400DD, _INR (0, 1), task, 0x4B534154);	/* Wimp_CloseDown */
    }
  rc_stop = 1;
  printf ("regcheck: stopping (main did %ld loops)\n", main_n);
  long cn[3] = { 0, 0, 0 };
  for (int i = 0; i < nc; i++)
    {
      void *r;
      pthread_join (c[i], &r);
      cn[i] = (long) r;
    }
  for (int i = 0; i < nw; i++)
    pthread_join (w[i], NULL);
  remove (rc_name);
  printf ("regcheck: %d s, %d core-0 threads + main, %d senders; loops of"
	  " 1M steps: main %ld, threads %ld %ld %ld; sender rounds %ld"
	  " (each getenv + lseek + read); %d wrong\n", seconds, nc, nw, main_n,
	  cn[0], cn[1], cn[2], (long) rc_swis, rc_bad);
  printf ("%s\n", rc_bad || nc != 3 || nw != 3 ? "FAIL" : "PASS");
  return rc_bad != 0;
}

/* 2026 (P126): UnixLib$CtxCheck must catch a switched-out thread's saved
   registers being written.  A core-0 thread spins in rc_spin; while it is
   switched out the main thread copies its saved r10 into its saved r2
   (what 0 A.D.'s M5b looked like).  With UnixLib$CtxCheck 1 the program
   must stop (abort) with <Wimp$ScrapDir>.ULCtxCheck naming r2; without
   it, rc_spin reports the wrong r2 and the test says so.  The save area
   pointer is the thread's second word (__PTHREAD_CONTEXT_OFFSET).  */
static void *
cc_spin (void *arg)
{
  (void) arg;
  for (;;)
    if (rc_spin () != 0)
      {
	rc_report ("ctxcorrupt thread");
	return (void *) 1;
      }
}

static int
ctxcorrupt_mode (void)
{
  setvbuf (stdout, NULL, _IONBF, 0);
  pthread_attr_t c0;
  pthread_attr_init (&c0);
  pthread_attr_setmwc_np (&c0, 0);
  pthread_t t;
  if (pthread_create (&t, &c0, cc_spin, NULL) != 0)
    {
      printf ("WRONG: thread not made\nFAIL\n");
      return 1;
    }
  usleep (200000);			/* it runs, and is switched out */
  int *ctx = ((int **) t)[1];
  printf ("ctxcorrupt: the thread's saved r2 %08X, r10 %08X; r2 := r10\n",
	  (unsigned) ctx[2], (unsigned) ctx[10]);
  ctx[2] = ctx[10];
  usleep (500000);			/* it runs again */
  printf ("ctxcorrupt: still running: UnixLib$CtxCheck didn't stop it\n");
  printf ("%s\n", rc_bad ? "(rc_spin saw the wrong r2)" : "");
  return 1;
}

/* 2026 (P128): UnixLib$CtxCheck's callback-block check must catch the
   block being written between the kernel writing it and UnixLib using
   it.  A thread on another core keeps writing &DEADBEEF into the block's
   r2 slot while core-0 threads spin in rc_spin and the ticker switches
   them.  With UnixLib$CtxCheck 1 the program must stop with
   <Wimp$ScrapDir>.ULCtxCheck naming the callback block and r2 (or a
   save area, if the write lands later).  The block's address is
   __ul_global.pthread_callevery_rma (offset 112, GBL_PTH_CALLEVERY_RMA).  */
extern char __ul_global[];
static volatile int cb_stop;

static void *
cb_writer (void *arg)
{
  volatile unsigned int *block = arg;
  while (!cb_stop)
    block[2] = 0xDEADBEEFu;
  return NULL;
}

static int
cbcorrupt_mode (void)
{
  setvbuf (stdout, NULL, _IONBF, 0);
  volatile unsigned int *block = *(volatile unsigned int **) (__ul_global + 112);
  pthread_attr_t c0;
  pthread_attr_init (&c0);
  pthread_attr_setmwc_np (&c0, 0);
  pthread_t t, w;
  if (pthread_create (&t, &c0, cc_spin, NULL) != 0
      || make (&w, cb_writer, (void *) block) != 0)
    {
      printf ("WRONG: threads not made\nFAIL\n");
      return 1;
    }
  printf ("cbcorrupt: block %p; a thread on another core writes its r2\n",
	  (void *) block);
  long n = 0;
  long long t0 = now_ns ();
  while (now_ns () - t0 < 10000000000LL)
    {
      if (rc_spin () != 0)
	rc_report ("cbcorrupt main");
      n++;
    }
  cb_stop = 1;
  printf ("cbcorrupt: 10 s and not stopped (main %ld loops, %d wrong seen):"
	  " UnixLib$CtxCheck didn't catch it\n", n, rc_bad);
  return 1;
}

/* 2026 (P118): an aux thread making a thread with an attribute asking
   for core 0: it is an aux thread all the same (as before), and with
   UnixLib$MWCTrace set the trace says so.  */
extern int __ul_mwc_aux_self (void);
static void *
c0a_child (void *arg)
{
  (void) arg;
  return __ul_mwc_aux_self () ? (void *) 1 : (void *) 2;
}

static void *
c0a_parent (void *arg)
{
  (void) arg;
  pthread_attr_t a;
  pthread_attr_init (&a);
  pthread_attr_setmwc_np (&a, 0);
  pthread_t t;
  void *r = NULL;
  if (pthread_create (&t, &a, c0a_child, NULL) != 0)
    return (void *) 3;
  pthread_join (t, &r);
  return r;
}

static int
core0fromaux_mode (void)
{
  pthread_t t;
  void *r = NULL;
  make (&t, c0a_parent, NULL);
  pthread_join (t, &r);
  printf ("core0fromaux: the child of an aux thread asking for core 0 is %s"
	  " (c0a_child at %p)\n", r == (void *) 1 ? "an aux thread"
	  : r == (void *) 2 ? "a core-0 thread" : "not made", (void *) c0a_child);
  int bad = r != (void *) 1;
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}

static int
mapahead_mode (void)
{
  int bad = 0;
  unsigned int v0[8], v1[8];
  void *probe = mmap (NULL, 4096, PROT_READ | PROT_WRITE,
		      MAP_PRIVATE | MAP_ANON, -1, 0);
  if (probe == MAP_FAILED || !__pmp_stats (v0))
    {
      printf ("WRONG: no own mmap area\nFAIL\n");
      return 1;
    }
  munmap (probe, 4096);
  const char *ah = getenv ("UnixLib$MMapAhead");
  for (int k = 0; k < 2; k++)
    {
      __pmp_stats (v0);
      unsigned a0 = __pmp_stats_ahead ();
      long long t0 = now_ns ();
      void *res;
      if (k == 0)
	res = ah_maps (NULL);
      else
	{
	  pthread_t t;
	  make (&t, ah_maps, NULL);
	  pthread_join (t, &res);
	}
      long long t1 = now_ns ();
      __pmp_stats (v1);
      unsigned a1 = __pmp_stats_ahead ();
      printf ("mapahead (UnixLib$MMapAhead %s) on %s: %lld ms, maps %u (from"
	      " the cache %u), SWIs %u, pages taken %u (ahead %u) given back"
	      " %u, cached now %u KB; %ld wrong\n",
	      ah ? ah : "unset", k ? "another core" : "this core",
	      (t1 - t0) / 1000000, v1[0] - v0[0], v1[2] - v0[2],
	      v1[5] - v0[5], v1[3] - v0[3], a1 - a0, v1[4] - v0[4],
	      v1[6] * 4, (long) res);
      if (res != NULL)
	bad++;
    }
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}

static int
mapcache_mode (void)
{
  int bad = 0;
  unsigned int v0[8], v1[8];
  const char *c = getenv ("UnixLib$MMapCache");
  mc_cache_on = !(c && c[0] == '0');

  /* Direct mmap: reused pages come back zeroed, whatever protection.  */
  size_t n = 1u << 20;
  char *p = mmap (NULL, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
  if (p == MAP_FAILED || !__pmp_stats (v0))
    {
      printf ("WRONG: no own mmap area (mmap %p)\nFAIL\n", p);
      return 1;
    }
  memset (p, 0xAA, n);
  munmap (p, n);
  char *q = mmap (NULL, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
  int nz = 0;
  for (size_t i = 0; q != MAP_FAILED && i < n; i += 512)
    nz += q[i] != 0;
  __pmp_stats (v1);
  printf ("mapcache: 1 MB mapped, filled, unmapped and mapped again: %s,"
	  " %d of %u samples not zero, from the cache %u, SWIs %u\n",
	  q == p ? "same place" : "elsewhere", nz, (unsigned) (n / 512),
	  v1[2] - v0[2], v1[5] - v0[5]);
  if (q == MAP_FAILED || nz)
    bad++;
  if (mc_cache_on && (v1[2] - v0[2] != 1 || v1[5] != v0[5]))
    printf ("WRONG: not from the cache\n"), bad++;
  munmap (q, n);
  char *r = mmap (NULL, n, PROT_READ, MAP_PRIVATE | MAP_ANON, -1, 0);
  nz = 0;
  for (size_t i = 0; r != MAP_FAILED && i < n; i += 512)
    nz += r[i] != 0;
  if (r == MAP_FAILED || nz)
    printf ("WRONG: read-only mapping of cached pages: %d not zero\n", nz),
      bad++;
  munmap (r, n);

  /* malloc's large blocks (W42), on this core and on another.  */
  for (int k = 0; k < 2; k++)
    {
      __pmp_stats (v0);
      long long t0 = now_ns ();
      void *res;
      if (k == 0)
	res = mc_churn (NULL);
      else
	{
	  pthread_t t;
	  make (&t, mc_churn, (void *) 1);
	  pthread_join (t, &res);
	}
      long long t1 = now_ns ();
      __pmp_stats (v1);
      printf ("mapcache: 2000 malloc/free pairs of 100 KB-2 MB on %s: %lld ms,"
	      " maps %u (from the cache %u), SWIs %u (%.2f a pair), pages taken"
	      " %u given back %u, cached now %u KB; %ld wrong\n",
	      k ? "another core" : "this core", (t1 - t0) / 1000000,
	      v1[0] - v0[0], v1[2] - v0[2], v1[5] - v0[5],
	      (v1[5] - v0[5]) / 2000.0, v1[3] - v0[3], v1[4] - v0[4],
	      v1[6] * 4, (long) res);
      if (res != NULL || v1[0] - v0[0] < 1000)
	bad++;
      if (mc_cache_on && v1[5] - v0[5] > 400)
	printf ("WRONG: too many SWIs with the cache on\n"), bad++;
    }
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad != 0;
}

/* ---- (P58) UnixLib$Profile ------------------------------------------ */

#include <dirent.h>

/* Two threads on this core spin here for a second: the ticker switches
   between them, and each switch is a sample.  */
static volatile unsigned prof_sink;
__attribute__ ((noinline)) static void *
prof_busy (void *arg)
{
  long long end = now_ns () + 1000000000LL;
  unsigned x = (unsigned) (long) arg;
  while (now_ns () < end)
    for (int i = 0; i < 10000; i++)
      x = x * 1103515245u + 12345u;
  prof_sink = x;
  return NULL;
}

/* "profile": spin, then exit through _exit (W43: the profile is written
   however the program ends).  "profcheck DIR PREFIX": the newest file
   DIR/PREFIX<pid> has a total and its heaviest line is in prof_busy.  */
static int
profile_mode (int argc, char **argv)
{
  if (strcmp (argv[1], "profile") == 0)
    {
      pthread_t t;
      pthread_create (&t, NULL, prof_busy, (void *) 1);	/* this core */
      prof_busy ((void *) 2);
      pthread_join (t, NULL);
      printf ("profile: spun 1 s in two threads on this core; _exit\n");
      fflush (stdout);
      _exit (0);
    }
  if (argc < 4)
    return 1;
  DIR *d = opendir (argv[2]);
  struct dirent *e;
  char best[300] = "";
  while (d && (e = readdir (d)) != NULL)
    if (strncmp (e->d_name, argv[3], strlen (argv[3])) == 0)
      snprintf (best, sizeof best, "%s.%s", argv[2], e->d_name);
  if (d)
    closedir (d);
  FILE *f = best[0] ? fopen (best, "r") : NULL;
  unsigned ref = 0, total = 0, dropped = 0, lines = 0, hw = 0, hpc = 0;
  char line[200];
  while (f && fgets (line, sizeof line, f))
    {
      unsigned pc, lr, w, c;
      if (sscanf (line, "ref %x", &ref) == 1
	  || sscanf (line, "total %u dropped %u", &total, &dropped) == 2)
	continue;
      if (sscanf (line, "%x %x %u %u", &pc, &lr, &w, &c) == 4)
	{
	  lines++;
	  if (w > hw)
	    hw = w, hpc = pc;
	}
    }
  if (f)
    fclose (f);
  remove (best);
  /* (within 512 bytes of its start: the compiler may put prof_busy_end
     anywhere)  */
  int in = hpc - (unsigned) prof_busy < 512;
  /* (the spin calls now_ns: its time counts as prof_busy's callee, and
     may be the heaviest; accept that too)  */
  int in2 = hpc >= (unsigned) now_ns && hpc < (unsigned) now_ns + 512;
  printf ("profcheck: %s: total %u cs, dropped %u, %u lines, heaviest %u cs"
	  " at &%08X (%s)\n", best[0] ? best : "no file", total, dropped,
	  lines, hw, hpc, in ? "in prof_busy" : in2 ? "in now_ns" : "elsewhere");
  int ok = best[0] && total >= 50 && lines > 0 && (in || in2);
  printf ("%s\n", ok ? "PASS" : "FAIL");
  return !ok;
}

/* ---- (P39) aux threads' malloc caches -------------------------------- */

#define TC_THREADS 4
#define TC_BLOCKS 2000
static unsigned char *tc_pass[TC_THREADS][TC_BLOCKS];
static size_t tc_pass_len[TC_THREADS][TC_BLOCKS];
static volatile int tc_bad;
static volatile int tc_arrived;
static int tc_core0;		/* (P62) tcache0: threads on this core */

static void
tc_fill (unsigned char *p, size_t n, unsigned int seed)
{
  for (size_t i = 0; i < n; i++)
    p[i] = (unsigned char) (seed + i * 7);
}

static int
tc_check (const unsigned char *p, size_t n, unsigned int seed)
{
  for (size_t i = 0; i < n; i++)
    if (p[i] != (unsigned char) (seed + i * 7))
      return 0;
  return 1;
}

static void *
tc_worker (void *arg)
{
  int me = (int) (intptr_t) arg, bad = 0;
  unsigned int r = 12345 + me * 777;
  unsigned char *mine[64];
  size_t mylen[64];
  int nmine = 0;

  for (int i = 0; i < TC_BLOCKS; i++)
    {
      r = r * 1103515245 + 12345;
      /* (P40) one in four up to 20 KB.  */
      size_t n = ((r >> 20) & 3) == 0 ? 1 + (r >> 8) % 20000
				      : 1 + (r >> 8) % 600;
      unsigned char *p;
      if ((r & 7) == 0)
	{
	  p = calloc (1, n);
	  if (p)
	    for (size_t k = 0; k < n; k++)
	      if (p[k])
		{
		  bad++;
		  break;
		}
	}
      else
	p = malloc (n);
      if (p == NULL)
	{
	  bad++;
	  continue;
	}
      tc_fill (p, n, (unsigned int) n + me);
      if ((r >> 4) % 3 == 0)
	{
	  tc_pass[me][i] = p;	/* for the next thread */
	  tc_pass_len[me][i] = n;
	  continue;
	}
      if (nmine == 64)
	{
	  int k = (r >> 12) % 64;
	  if (!tc_check (mine[k], mylen[k], (unsigned int) mylen[k] + me))
	    bad++;
	  if ((r >> 3) & 1)
	    {
	      size_t m = 1 + (r >> 16) % (((r >> 22) & 1) ? 18000 : 700);
	      unsigned char *q = realloc (mine[k], m);
	      if (q == NULL)
		bad++;
	      else
		{
		  size_t keep = m < mylen[k] ? m : mylen[k];
		  if (!tc_check (q, keep, (unsigned int) mylen[k] + me))
		    bad++;
		  free (q);
		}
	    }
	  else
	    free (mine[k]);
	  mine[k] = mine[--nmine];
	  mylen[k] = mylen[nmine];
	}
      mine[nmine] = p;
      mylen[nmine++] = n;
    }
  __atomic_fetch_add (&tc_arrived, 1, __ATOMIC_SEQ_CST);
  while (__atomic_load_n (&tc_arrived, __ATOMIC_SEQ_CST) < TC_THREADS)
    sched_yield ();
  int from = (me + TC_THREADS - 1) % TC_THREADS;
  for (int i = 0; i < TC_BLOCKS; i++)
    if (tc_pass[from][i])
      {
	if (!tc_check (tc_pass[from][i], tc_pass_len[from][i],
		       (unsigned int) tc_pass_len[from][i] + from))
	  bad++;
	free (tc_pass[from][i]);
	tc_pass[from][i] = NULL;
      }
  for (int k = 0; k < nmine; k++)
    {
      if (!tc_check (mine[k], mylen[k], (unsigned int) mylen[k] + me))
	bad++;
      free (mine[k]);
    }
  if (tp () == NULL && mwc && !tc_core0)
    bad += 1000;		/* not on another core */
  __atomic_fetch_add (&tc_bad, bad, __ATOMIC_SEQ_CST);
  return NULL;
}

static int
tcache_mode (int core0)
{
  long long t0 = now_ns ();
  tc_core0 = core0;
  for (int round = 0; round < 3; round++)
    {
      pthread_t t[TC_THREADS];
      tc_arrived = 0;
      for (int i = 0; i < TC_THREADS; i++)
	if ((core0 ? pthread_create (&t[i], NULL, tc_worker,
				     (void *) (intptr_t) i)
		   : make (&t[i], tc_worker, (void *) (intptr_t) i)) != 0)
	  tc_bad++;
      for (int i = 0; i < TC_THREADS; i++)
	pthread_join (t[i], NULL);
    }
  /* Core 0 still allocates and frees normally afterwards.  */
  for (int i = 0; i < 1000; i++)
    {
      void *p = malloc (1 + i % 500);
      if (p == NULL)
	tc_bad++;
      free (p);
    }
  printf ("tcache%s: 3 rounds of %d threads x %d blocks in %lld ms, %d wrong\n%s\n",
	  core0 ? " (threads on this core)" : "", TC_THREADS, TC_BLOCKS, (now_ns () - t0) / 1000000, tc_bad,
	  tc_bad ? "FAIL" : "PASS");
  return tc_bad != 0;
}

/* ---- (P62) core 0's malloc cache ------------------------------------ */

/* Strada's measurement (7 Dec): 1,000,000 free/malloc pairs, 64 blocks
   live, random sizes, each block written and checked.  */
static void *
pairs (void *arg)
{
  int big = (int) (intptr_t) arg;
  void *live[64] = { 0 };
  size_t len[64] = { 0 };
  unsigned int r = 99991;
  long bad = 0;
  for (int n = 0; n < 1000000; n++)
    {
      int i = n & 63;
      if (live[i])
	{
	  if (((unsigned char *) live[i])[len[i] - 1] != (unsigned char) len[i])
	    bad++;
	  free (live[i]);
	}
      r = r * 1103515245u + 12345u;
      len[i] = big ? 1024 + (r >> 8) % 7169 : 16 + (r >> 8) % 497;
      live[i] = malloc (len[i]);
      if (live[i] == NULL)
	bad++;
      else
	((unsigned char *) live[i])[len[i] - 1] = (unsigned char) len[i];
    }
  for (int i = 0; i < 64; i++)
    free (live[i]);
  return (void *) bad;
}

static long long
time_pairs (int where, int big, long *bad)
{
  long long t0 = now_ns ();
  void *r = NULL;
  if (where == 0)
    r = pairs ((void *) (intptr_t) big);
  else
    {
      pthread_t t;
      if (where == 1)
	make (&t, pairs, (void *) (intptr_t) big);
      else
	pthread_create (&t, NULL, pairs, (void *) (intptr_t) big);
      pthread_join (t, &r);
    }
  *bad += (long) r;
  return (now_ns () - t0) / 1000000;
}

/* ---- (P74) mutexes without the big lock ------------------------------ */

static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t mx_cond = PTHREAD_COND_INITIALIZER;
static long mx_count, mx_bad;
static volatile int mx_inside;

static long long
mx_uncontended (void)
{
  long long t0 = now_ns ();
  for (int i = 0; i < 1000000; i++)
    {
      pthread_mutex_lock (&mx);
      pthread_mutex_unlock (&mx);
    }
  return (now_ns () - t0) / 1000000;	/* ns a pair */
}

static void *
mx_cost_thread (void *arg)
{
  (void) arg;
  return (void *) (long) mx_uncontended ();
}

static void *
mx_worker (void *arg)
{
  int n = (int) (intptr_t) arg;
  for (int i = 0; i < n; i++)
    {
      pthread_mutex_lock (&mx);
      if (mx_inside++ != 0)
	mx_bad++;
      long c = mx_count;
      if ((i & 1023) == 0)
	sched_yield ();
      mx_count = c + 1;
      mx_inside--;
      if ((i & 255) == 0)
	pthread_cond_broadcast (&mx_cond);
      pthread_mutex_unlock (&mx);
    }
  return NULL;
}

static int
mutexes_mode (void)
{
  long long c0 = mx_uncontended ();
  pthread_t t;
  void *r;
  make (&t, mx_cost_thread, NULL);
  pthread_join (t, &r);
  printf ("mutexes: uncontended lock + unlock: %lld ns on core 0, %ld ns on"
	  " another core\n", c0, (long) r);
  /* 3 aux threads and 2 core-0 threads (the main one too), with
     condition broadcasts under the mutex.  */
  pthread_t w[4];
  const int n = 100000;
  long long t0 = now_ns ();
  for (int i = 0; i < 3; i++)
    make (&w[i], mx_worker, (void *) (intptr_t) n);
  pthread_create (&w[3], NULL, mx_worker, (void *) (intptr_t) n);
  mx_worker ((void *) (intptr_t) n);
  for (int i = 0; i < 4; i++)
    pthread_join (w[i], NULL);
  long want = 5L * n;
  int bad = mx_count != want || mx_bad != 0 || mx.owner != NULL
	    || mx.waiting != NULL;
  printf ("mutexes: 3 aux threads and 2 on this core x %d: %ld of %ld,"
	  " %ld times two inside, in %lld ms\n%s\n", n, mx_count, want, mx_bad,
	  (now_ns () - t0) / 1000000, bad ? "FAIL" : "PASS");
  return bad;
}

/* ---- (P178) joining a thread as it ends ------------------------------- */

/* pthread_exit calls this (when a program has it; it's libgcc's, for an old
   way of doing alloca) with switching on, between its look for a joiner and
   the thread's end: David Sharp's gap.  Letting the joiner run here makes
   the join land in the gap every time, with or without MWC.  */
static volatile int ft_stop;
static unsigned int ft_start;
static volatile int jg_gap, jg_gaps, jg_at;
static pthread_t jg_t, jg_main;

void
__gcc_alloca_thread_free_all (void)
{
  if (!jg_gap)
    return;
  jg_gaps++;
  for (int i = 0; i < 5; i++)
    sched_yield ();
}

static void
jg_check_time (const char *what)
{
  unsigned int t;
  static unsigned int last;
  _swix (OS_ReadMonotonicTime, _OUT(0), &t);
  /* Something else had the machine, not this program: start again.  */
  if (last != 0 && t - last > 50)
    {
      printf ("(%s: this program had no turn for %u cs)\n", what, t - last);
      _swix (OS_ReadMonotonicTime, _OUT(0), &t);
      ft_start = t;
    }
  last = t;
  /* (Signed: this thread may have been left out since it read T, and
     ft_start be newer.  Unsigned, that was a hang that never happened:
     Pi 4, 23 and 25 Dec 2026.)  */
  if ((int) (t - ft_start) < 500)
    return;
  char m[240];
  /* (Words of UnixLib's own thread record: next, state, ret ...; the
     states are in incl-local/pthread.h.)  */
  const volatile unsigned int *a = (void *) jg_t, *b = (void *) jg_main;
  int n = snprintf (m, sizeof m, "WRONG: %s: the joiner was never woken"
		    " (join %d; thread %x: %x %x %x; joiner %x: %x %x %x)\n"
		    "FAIL\n", what, jg_at, (unsigned) a, a ? a[69] : 0,
		    a ? a[70] : 0, a ? a[71] : 0, (unsigned) b, b ? b[69] : 0,
		    b ? b[70] : 0, b ? b[71] : 0);
  write (1, m, n);
  /* Not OS_Exit from here: on another core it's passed to core 0 and ends
     whichever program that is running (it was RDPServer, 23 Dec).  */
  _exit (1);
}

static void *
jg_watch (void *arg)
{
  while (!ft_stop)
    {
      jg_check_time (arg);
      sched_yield ();
    }
  return NULL;
}

static void *
jg_end (void *arg)
{
  return arg;
}

/* joingap: joins that land in the gap, and joins of threads that have just
   ended, whose nodes must be freed (each was lost).  */
static int
joingap_mode (void)
{
  int bad = 0;
  pthread_attr_t c0;
  pthread_attr_init (&c0);
  pthread_attr_setmwc_np (&c0, 0);
  pthread_t w, t;
  setvbuf (stdout, NULL, _IONBF, 0);
  _swix (OS_ReadMonotonicTime, _OUT(0), &ft_start);
  jg_main = pthread_self ();
  pthread_create (&w, &c0, jg_watch, "joingap");
  jg_gap = 1;
  for (int i = 1; i <= 200; i++)
    {
      void *r = NULL;
      int before = jg_gaps;
      pthread_create (&t, &c0, jg_end, (void *) i);
      while (jg_gaps == before)	/* it's in the gap now */
	sched_yield ();
      int e = pthread_join (t, &r);
      bad += e != 0 || r != (void *) i;
      _swix (OS_ReadMonotonicTime, _OUT(0), &ft_start);
    }
  jg_gap = 0;
  printf ("joingap: 200 joins in the gap, %d wrong\n", bad);
  int used[2], n = 2000, lost;
  for (int k = 0; k < 2; k++)
    {
      for (int i = 0; i < n; i++)
	{
	  void *r = NULL;
	  pthread_create (&t, &c0, jg_end, (void *) (i + 1));
	  jg_t = t;
	  jg_at = k * 10000 + i;
	  for (int y = 0; y < i % 6; y++)
	    sched_yield ();
	  bad += pthread_join (t, &r) != 0 || r != (void *) (i + 1);
	  _swix (OS_ReadMonotonicTime, _OUT(0), &ft_start);
	}
      for (int y = 0; y < 10; y++)
	sched_yield ();
      _swix (OS_ReadMonotonicTime, _OUT(0), &ft_start);
      used[k] = mallinfo ().uordblks;
    }
  lost = used[1] - used[0];
  printf ("joingap: %d more joins at different moments: %d wrong, %d bytes"
	  " more in use after\n", n, bad, lost);
  bad += lost > 4096;
  ft_stop = 1;
  pthread_join (w, NULL);
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad != 0;
}

/* mainjoin N: the main thread ends with pthread_exit while others run on,
   and is joined: 0 after it has gone, by a core-0 thread; 1 the same, by a
   thread on another core; 2 in the gap.  */
static pthread_t mj_main;

static void *
mj_joiner (void *arg)
{
  int how = (int) arg;
  void *r = NULL;
  if (how == 2)
    while (!jg_gaps)
      sched_yield ();
  else
    usleep (300000);
  int e = pthread_join (mj_main, &r);
  int e2 = pthread_join (mj_main, NULL);	/* only once */
  int bad = e != 0 || r != (void *) 42 || e2 != EINVAL;
  printf ("mainjoin %d: pthread_join gave %d, value %d; again %d\n%s\n", how,
	  e, (int) r, e2, bad ? "FAIL" : "PASS");
  ft_stop = 1;
  return NULL;
}

static int
mainjoin_mode (int how)
{
  pthread_attr_t c0;
  pthread_attr_init (&c0);
  pthread_attr_setmwc_np (&c0, 0);
  pthread_t a, b;
  setvbuf (stdout, NULL, _IONBF, 0);
  mj_main = pthread_self ();
  _swix (OS_ReadMonotonicTime, _OUT(0), &ft_start);
  make (&a, jg_watch, "mainjoin");
  if (how == 1)
    make (&b, mj_joiner, (void *) how);
  else
    pthread_create (&b, &c0, mj_joiner, (void *) how);
  jg_gap = how == 2;
  pthread_exit ((void *) 42);
}

/* ---- (P176) locks of all zeros --------------------------------------- */

#define ZL_ROUNDS 20000
#define ZL_THREADS 4
static pthread_mutex_t *zl_m;		/* calloced, never initialised */
static pthread_rwlock_t *zl_r;
static int *zl_mc, *zl_rc, *zl_arrived;
static int zl_err;

static void *
zl_worker (void *arg)
{
  (void) arg;
  for (int i = 0; i < ZL_ROUNDS; i++)
    {
      /* All the threads' first use of lock I at the same moment.  */
      __atomic_fetch_add (&zl_arrived[i], 1, __ATOMIC_ACQ_REL);
      for (int n = 1; __atomic_load_n (&zl_arrived[i], __ATOMIC_ACQUIRE)
	   < ZL_THREADS; n++)
	if (n % 2000 == 0)
	  sched_yield ();	/* fewer cores than threads */
      int e = pthread_mutex_lock (&zl_m[i]) != 0;
      int c = zl_mc[i];
      for (volatile int k = 0; k < 20; k++)
	;
      zl_mc[i] = c + 1;
      e += pthread_mutex_unlock (&zl_m[i]) != 0;
      e += pthread_rwlock_wrlock (&zl_r[i]) != 0;
      c = zl_rc[i];
      for (volatile int k = 0; k < 20; k++)
	;
      zl_rc[i] = c + 1;
      e += pthread_rwlock_unlock (&zl_r[i]) != 0;
      if (e)
	__atomic_fetch_add (&zl_err, e, __ATOMIC_RELAXED);
    }
  return NULL;
}

static int
zerolock_mode (void)
{
  zl_m = calloc (ZL_ROUNDS, sizeof (*zl_m));
  zl_r = calloc (ZL_ROUNDS, sizeof (*zl_r));
  zl_mc = calloc (ZL_ROUNDS, sizeof (int));
  zl_rc = calloc (ZL_ROUNDS, sizeof (int));
  zl_arrived = calloc (ZL_ROUNDS, sizeof (int));
  if (!zl_m || !zl_r || !zl_mc || !zl_rc || !zl_arrived)
    {
      printf ("no memory\nFAIL\n");
      return 1;
    }
  long long t0 = now_ns ();
  pthread_t t[ZL_THREADS - 1];
  for (int i = 0; i < ZL_THREADS - 1; i++)
    make (&t[i], zl_worker, NULL);
  zl_worker (NULL);
  for (int i = 0; i < ZL_THREADS - 1; i++)
    pthread_join (t[i], NULL);
  int wrong = 0;
  for (int i = 0; i < ZL_ROUNDS; i++)
    wrong += zl_mc[i] != ZL_THREADS || zl_rc[i] != ZL_THREADS
	     || zl_m[i].owner != NULL || zl_m[i].waiting != NULL
	     || zl_r[i].owner != NULL || zl_r[i].waiting != NULL;
  int bad = wrong != 0 || zl_err != 0;
  printf ("zerolock: 3 aux threads and this one, first use of %d mutexes and"
	  " %d rwlocks at once: %d wrong, %d errors, %lld ms\n%s\n", ZL_ROUNDS,
	  ZL_ROUNDS, wrong, zl_err, (now_ns () - t0) / 1000000,
	  bad ? "FAIL" : "PASS");
  return bad;
}

/* ---- (P72) core 0 reads the counter for CLOCK_MONOTONIC ------------- */

static volatile int pp_turn;		/* 0: main's turn, 1: the worker's */
static volatile long long pp_last;
static volatile int pp_back, pp_rounds;

static long long
mono_ns (void)
{
  struct timespec t;
  clock_gettime (CLOCK_MONOTONIC, &t);
  return (long long) t.tv_sec * 1000000000LL + t.tv_nsec;
}

static void *
pp_worker (void *arg)
{
  (void) arg;
  for (int i = 0; i < pp_rounds; i++)
    {
      while (__atomic_load_n (&pp_turn, __ATOMIC_ACQUIRE) != 1)
	;
      long long t = mono_ns ();
      if (t < pp_last)
	pp_back++;
      pp_last = t;
      __atomic_store_n (&pp_turn, 0, __ATOMIC_RELEASE);
    }
  return NULL;
}

static int
clock0_mode (void)
{
  long long t0 = mono_ns ();	/* (looks for MWC, and anchors) */
  printf ("clock0: MWC interface level %u\n", __ul_mwc.level);
  long long a = mono_ns ();
  for (int i = 0; i < 100000; i++)
    (void) mono_ns ();
  long long b = mono_ns ();
  printf ("clock0: CLOCK_MONOTONIC on core 0: %lld ns a read\n", (b - a) / 100000);

  /* Against clock () over 500 ms (a core-0 busy wait).  */
  clock_t c1 = clock ();
  a = mono_ns ();
  while (mono_ns () - a < 500000000LL)
    ;
  clock_t c2 = clock ();
  printf ("clock0: 500 ms of CLOCK_MONOTONIC, clock () moved %ld cs\n",
	  (long) (c2 - c1));
  int bad = c2 - c1 < 49 || c2 - c1 > 51;

  /* Never backwards between the cores: main and a worker read in turn.  */
  pthread_t t;
  pp_rounds = 20000;
  pp_last = mono_ns ();
  make (&t, pp_worker, NULL);
  for (int i = 0; i < pp_rounds; i++)
    {
      long long x = mono_ns ();
      if (x < pp_last)
	pp_back++;
      pp_last = x;
      __atomic_store_n (&pp_turn, 1, __ATOMIC_RELEASE);
      while (__atomic_load_n (&pp_turn, __ATOMIC_ACQUIRE) != 0)
	;
    }
  pthread_join (t, NULL);
  long long x = mono_ns ();
  printf ("clock0: %d reads in turn on core 0 and another core: %d went"
	  " backwards\n", 2 * pp_rounds, pp_back);
  bad += pp_back != 0 || x < pp_last || x < t0;
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad != 0;
}

/* ---- (P68) spin locks across cores ----------------------------------- */

static pthread_spinlock_t sp_lock;
static volatile long sp_counter;

static void *
sp_worker (void *arg)
{
  int n = (int) (intptr_t) arg;
  for (int i = 0; i < n; i++)
    {
      pthread_spin_lock (&sp_lock);
      long c = sp_counter;
      for (volatile int k = 0; k < 3; k++)
	;
      sp_counter = c + 1;
      pthread_spin_unlock (&sp_lock);
    }
  return NULL;
}

static int
spinlock_mode (void)
{
  pthread_t t[4];
  const int n = 200000;
  pthread_spin_init (&sp_lock, PTHREAD_PROCESS_PRIVATE);
  long long t0 = now_ns ();
  for (int i = 0; i < 3; i++)
    make (&t[i], sp_worker, (void *) (intptr_t) n);
  pthread_create (&t[3], NULL, sp_worker, (void *) (intptr_t) n);
  sp_worker ((void *) (intptr_t) n);
  for (int i = 0; i < 4; i++)
    pthread_join (t[i], NULL);
  long want = 5L * n;
  printf ("spinlock: 3 aux threads, 2 threads on this core x %d: %ld of %ld"
	  " in %lld ms\n%s\n", n, sp_counter, want, (now_ns () - t0) / 1000000,
	  sp_counter == want ? "PASS" : "FAIL");
  return sp_counter != want;
}

static int
mallocs0_mode (void)
{
  long bad = 0;
  for (int big = 0; big < 2; big++)
    {
      long long m1 = time_pairs (0, big, &bad);
      long long w = time_pairs (1, big, &bad);
      long long m2 = time_pairs (0, big, &bad);
      long long c0 = time_pairs (2, big, &bad);
      printf ("mallocs0: 1,000,000 pairs of %s: main thread %lld ms, a thread"
	      " on another core %lld ms, main thread again %lld ms, another"
	      " thread on this core %lld ms\n", big ? "1-8 KB" : "16-512 bytes",
	      m1, w, m2, c0);
    }
  printf ("%ld wrong\n%s\n", bad, bad ? "FAIL" : "PASS");
  return bad != 0;
}

/* ---- (P43) bursts of frees ------------------------------------------- */

#define BURST_BLOCKS 2000
static volatile int burst_bad;

static void *
burst_worker (void *arg)
{
  unsigned int r = 777 + (unsigned int) (intptr_t) arg * 9173;
  unsigned char **b = malloc (BURST_BLOCKS * sizeof (*b));
  int bad = 0;
  if (b == NULL)
    {
      __atomic_fetch_add (&burst_bad, 1, __ATOMIC_SEQ_CST);
      return NULL;
    }
  for (int round = 0; round < 50; round++)
    {
      for (int i = 0; i < BURST_BLOCKS; i++)
	{
	  r = r * 1103515245 + 12345;
	  size_t n = (r & 3) ? 8 + ((r >> 8) % 120) : (size_t) 24 << ((r >> 16) % 8);
	  b[i] = malloc (n);
	  if (b[i] == NULL)
	    {
	      bad++;
	      continue;
	    }
	  b[i][0] = (unsigned char) i;
	  b[i][n - 1] = (unsigned char) (i >> 3);
	  b[i][1 < n ? 1 : 0] = (unsigned char) i;
	}
      for (int i = 0; i < BURST_BLOCKS; i++)
	if (b[i])
	  {
	    if (b[i][0] != (unsigned char) i)
	      bad++;
	    free (b[i]);
	  }
    }
  free (b);
  if (tp () == NULL && mwc)
    bad += 1000;
  __atomic_fetch_add (&burst_bad, bad, __ATOMIC_SEQ_CST);
  return NULL;
}

static int
bursts_mode (void)
{
  long long t0 = now_ns ();
  pthread_t t[4];
  for (int i = 0; i < 4; i++)
    if (make (&t[i], burst_worker, (void *) (intptr_t) i) != 0)
      burst_bad++;
  for (int i = 0; i < 4; i++)
    pthread_join (t[i], NULL);
  printf ("bursts: 4 threads x 50 x %d blocks in %lld ms, %d wrong\n%s\n",
	  BURST_BLOCKS, (now_ns () - t0) / 1000000, burst_bad,
	  burst_bad ? "FAIL" : "PASS");
  return burst_bad != 0;
}

/* ---- (P44) select and poll waits on an aux thread -------------------- */

static void *
selwait_worker (void *arg)
{
  long *res = arg;
  int s = socket (AF_INET, SOCK_DGRAM, 0);
  if (s < 0)
    {
      res[0] = -1;
      return NULL;
    }
  fd_set r;
  FD_ZERO (&r);
  FD_SET (s, &r);
  struct timeval tv = { 0, 300000 };
  unsigned int s0 = fwd_swis ();
  long long t0 = now_ns ();
  int n = select (s + 1, &r, NULL, NULL, &tv);
  res[0] = n;
  res[1] = (long) ((now_ns () - t0) / 1000000);
  res[2] = (long) (fwd_swis () - s0);
  struct pollfd pf = { s, POLLIN, 0 };
  s0 = fwd_swis ();
  t0 = now_ns ();
  res[3] = poll (&pf, 1, 300);
  res[4] = (long) ((now_ns () - t0) / 1000000);
  res[5] = (long) (fwd_swis () - s0);
  res[6] = tp () != NULL || !mwc;
  close (s);
  return NULL;
}

static int
selwait_mode (void)
{
  long res[7] = { 0 };
  pthread_t t;
  if (make (&t, selwait_worker, res) != 0)
    return 1;
  pthread_join (t, NULL);
  printf ("selwait: select -> %ld in %ld ms, %ld SWIs to core 0; "
	  "poll -> %ld in %ld ms, %ld SWIs\n",
	  res[0], res[1], res[2], res[3], res[4], res[5]);
  int bad = res[0] != 0 || res[3] != 0 || !res[6]
	    || res[1] < 280 || res[1] > 400 || res[4] < 280 || res[4] > 400;
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}

/* ---- (P45) a waiting child of an aux thread -------------------------- */

static pthread_mutex_t nw_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t nw_c = PTHREAD_COND_INITIALIZER;
static int nw_flag;
static long long nw_woke_ms;
static int nw_make_rc;
static long long nw_base, nw_child_start, nw_slept_ms;

static void *
nw_child (void *arg)
{
  (void) arg;
  long long t0 = now_ns ();
  nw_child_start = (t0 - nw_base) / 1000000;
  pthread_mutex_lock (&nw_m);
  while (!nw_flag)
    pthread_cond_wait (&nw_c, &nw_m);
  pthread_mutex_unlock (&nw_m);
  nw_woke_ms = (now_ns () - t0) / 1000000;
  return (void *) (intptr_t) (tp () != NULL || !mwc);
}

static void *
nw_parent (void *arg)
{
  (void) arg;
  pthread_t c;
  nw_make_rc = pthread_create (&c, NULL, nw_child, NULL);
  if (nw_make_rc != 0)
    return (void *) 0;
  long long u0 = now_ns ();
  usleep (750000);
  usleep (750000);
  nw_slept_ms = (now_ns () - u0) / 1000000;
  pthread_mutex_lock (&nw_m);
  nw_flag = 1;
  pthread_cond_signal (&nw_c);
  pthread_mutex_unlock (&nw_m);
  void *r = NULL;
  pthread_join (c, &r);
  return r;
}

static int
nestwait_mode (void)
{
  pthread_t p;
  nw_base = now_ns ();
  if (make (&p, nw_parent, NULL) != 0)
    return 1;
  void *r = NULL;
  pthread_join (p, &r);
  int bad = r == NULL || nw_woke_ms < 1400 || nw_woke_ms > 2500;
  printf ("nestwait: the child (made with %d) started at %lld ms and "
	  "woke after %lld ms; the parent's usleep took %lld ms\n%s\n",
	  nw_make_rc, nw_child_start, nw_woke_ms, nw_slept_ms,
	  bad ? "FAIL" : "PASS");
  return bad;
}

/* ---- (P47) the time of day on an aux thread -------------------------- */

static void *
wall_worker (void *arg)
{
  long *res = arg;
  unsigned int s0 = fwd_swis ();
  long long last = 0, maxback = 0;
  long long t0 = now_ns ();
  for (int i = 0; i < 10000; i++)
    {
      struct timespec ts;
      struct timeval tv;
      clock_gettime (CLOCK_REALTIME, &ts);
      long long a = ts.tv_sec * 1000000000LL + ts.tv_nsec;
      gettimeofday (&tv, NULL);
      long long b = tv.tv_sec * 1000000000LL + tv.tv_usec * 1000LL;
      time_t c = time (NULL);
      if (last && last - a > maxback)
	maxback = last - a;
      if (a - b > 50000000LL || b - a > 50000000LL
	  || c < ts.tv_sec - 1 || c > ts.tv_sec + 1)
	res[3]++;
      last = a > b ? a : b;
    }
  res[0] = (long) (fwd_swis () - s0);
  res[1] = (long) ((now_ns () - t0) / 1000000);
  res[2] = (long) (maxback / 1000000);
  struct timespec ts;
  clock_gettime (CLOCK_REALTIME, &ts);
  res[4] = (long) ts.tv_sec;
  res[5] = ts.tv_nsec;
  res[6] = tp () != NULL || !mwc;
  return NULL;
}

static int
walltime_mode (void)
{
  long res[7] = { 0 };
  pthread_t t;
  if (make (&t, wall_worker, res) != 0)
    return 1;
  pthread_join (t, NULL);
  struct timespec ts;
  clock_gettime (CLOCK_REALTIME, &ts);	/* core 0 */
  long long aux = res[4] * 1000000000LL + res[5];
  long long core0 = ts.tv_sec * 1000000000LL + ts.tv_nsec;
  long long diff_ms = (core0 - aux) / 1000000;
  printf ("walltime: 30000 reads in %ld ms, %ld SWIs to core 0, back by at "
	  "most %ld ms, %ld disagreeing; core 0 then read %lld ms later\n",
	  res[1], res[0], res[2], res[3], diff_ms);
  int bad = res[3] != 0 || res[2] > 20 || !res[6] || diff_ms < -50
	    || diff_ms > 200 || (mwc && res[0] > 100);
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}

/* ---- (P77) mmap from several cores; (P76) fprintf, unbuffered -------- */

/* 4 threads each map, fill, protect, MAP_FIXED over and unmap blocks of
   64 KB to 1 MB directly (so the big lock is let go of for the SWIs on
   another core), checking every block's contents at each step.  */
static void *
pmpmt_worker (void *arg)
{
  long bad = 0;
  int id = (int) (long) arg;
  unsigned int seed = 4242 + id;
  for (int n = 0; n < 300; n++)
    {
      seed = seed * 1103515245u + 12345u;
      size_t len = ((16 + (seed >> 8) % 241) * 4096);
      unsigned char *p = mmap (NULL, len, PROT_READ | PROT_WRITE,
			       MAP_PRIVATE | MAP_ANON, -1, 0);
      if (p == MAP_FAILED)
	{
	  bad++;
	  continue;
	}
      unsigned char v = (unsigned char) (id * 64 + n);
      for (size_t i = 0; i < len; i += 509)
	bad += p[i] != 0;
      memset (p, v, len);
      switch (n % 3)
	{
	case 0:			/* contents kept through PROT_NONE */
	  bad += mprotect (p, len, PROT_NONE) != 0;
	  bad += mprotect (p, len, PROT_READ | PROT_WRITE) != 0;
	  for (size_t i = 0; i < len; i += 509)
	    bad += p[i] != v;
	  break;
	case 1:			/* decommit, recommit: zeros */
	  bad += mmap (p, len / 2, PROT_NONE,
		       MAP_FIXED | MAP_PRIVATE | MAP_ANON, -1, 0) != p;
	  bad += mprotect (p, len / 2, PROT_READ | PROT_WRITE) != 0;
	  for (size_t i = 0; i < len / 2; i += 509)
	    bad += p[i] != 0;
	  for (size_t i = len / 2 + 4096; i < len; i += 509)
	    bad += p[i] != v;
	  break;
	default:		/* read/write over read/write: zeros */
	  bad += mmap (p + 4096, len - 4096, PROT_READ | PROT_WRITE,
		       MAP_FIXED | MAP_PRIVATE | MAP_ANON, -1, 0) != p + 4096;
	  for (size_t i = 4096; i < len; i += 509)
	    bad += p[i] != 0;
	  bad += p[100] != v;
	  break;
	}
      bad += munmap (p, len) != 0;
    }
  return (void *) bad;
}

static int
pmpmt_mode (void)
{
  unsigned int v0[8], v1[8];
  pthread_t t[4];
  void *r;
  long bad = 0;
  void *probe = mmap (NULL, 65536, PROT_READ | PROT_WRITE,
		      MAP_PRIVATE | MAP_ANON, -1, 0);
  if (probe == MAP_FAILED || !__pmp_stats (v0))
    {
      printf ("WRONG: no own mmap area\nFAIL\n");
      return 1;
    }
  munmap (probe, 65536);
  __pmp_stats (v0);
  long long t0 = now_ns ();
  for (int i = 0; i < 4; i++)
    if (make (&t[i], pmpmt_worker, (void *) (long) i))
      printf ("WRONG: no thread %d\n", i), bad++;
  for (int i = 0; i < 4; i++)
    {
      pthread_join (t[i], &r);
      bad += (long) r;
    }
  long long t1 = now_ns ();
  __pmp_stats (v1);
  printf ("pmpmt: 4 threads x 300 blocks of 64 KB-1 MB: %lld ms, %ld wrong,"
	  " mmaps %u, from the cache %u, SWIs %u\n", (t1 - t0) / 1000000, bad,
	  v1[0] - v0[0], v1[2] - v0[2], v1[5] - v0[5]);
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad != 0;
}

#define EP_LINES 1500
static FILE *ep_file;

static void *
eprintf_worker (void *arg)
{
  int id = (int) (long) arg;
  for (int n = 0; n < EP_LINES; n++)
    fprintf (ep_file, "T%d L%05d %s|%d|%c%s\n", id, n, "abcdefgh", n * 7,
	     'A' + id, "end");
  return NULL;
}

static int
eprintf_mode (void)
{
  int bad = 0;
  const char *name = "<Wimp$ScrapDir>.ulep";
  ep_file = fopen (name, "w");
  if (!ep_file)
    {
      printf ("WRONG: no file\nFAIL\n");
      return 1;
    }
  setvbuf (ep_file, NULL, _IONBF, 0);
  /* The return value, %n, and output longer than the buffer.  */
  int nn = -1;
  int r1 = fprintf (ep_file, "x%dy%n%sz\n", 12345, &nn, "short");
  char longs[1500];
  memset (longs, 'q', sizeof (longs) - 1);
  longs[sizeof (longs) - 1] = '\0';
  int r2 = fprintf (ep_file, "<%s>%d\n", longs, 7);
  int r3 = fprintf (ep_file, "%s", "");
  if (r1 != 14 || nn != 7 || r2 != 1499 + 4 || r3 != 0)
    printf ("WRONG: fprintf gave %d (n %d), %d, %d\n", r1, nn, r2, r3), bad++;
  pthread_t t[4];
  long long t0 = now_ns ();
  for (int i = 0; i < 4; i++)
    make (&t[i], eprintf_worker, (void *) (long) i);
  for (int i = 0; i < 4; i++)
    pthread_join (t[i], NULL);
  long long t1 = now_ns ();
  fclose (ep_file);

  /* Each thread's lines whole, in order.  */
  FILE *f = fopen (name, "r");
  char line[2000];
  int next[4] = { 0 }, broken = 0;
  if (!f || !fgets (line, sizeof (line), f) || strcmp (line, "x12345yshortz\n")
      || !fgets (line, sizeof (line), f) || strlen (line) != 1499 + 4)
    printf ("WRONG: the first lines\n"), bad++;
  while (f && fgets (line, sizeof (line), f))
    {
      int id, n, m;
      char c, want[100];
      if (sscanf (line, "T%d L%d abcdefgh|%d|%c", &id, &n, &m, &c) != 4
	  || id < 0 || id > 3 || n != next[id] || m != n * 7)
	{
	  broken++;
	  continue;
	}
      snprintf (want, sizeof (want), "T%d L%05d abcdefgh|%d|%cend\n", id, n,
		n * 7, 'A' + id);
      if (strcmp (line, want))
	broken++;
      next[id] = n + 1;
    }
  if (f)
    fclose (f);
  remove (name);
  for (int i = 0; i < 4; i++)
    if (next[i] != EP_LINES)
      bad++;
  bad += broken != 0;
  printf ("eprintf: 4 threads x %d lines to an unbuffered file: %lld ms,"
	  " %d broken, last lines %d %d %d %d\n", EP_LINES,
	  (t1 - t0) / 1000000, broken, next[0], next[1], next[2], next[3]);
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad != 0;
}

/* (P78) Two aux threads act on the same pages at once: both mprotect a
   PROT_NONE range read/write; then one MAP_FIXEDs it PROT_NONE while the
   other mprotects it read/write.  Every call must succeed, and the range,
   made read/write again, must read as zeros (MAP_FIXED drops contents).
   Multicore's review of P77: a page was left RESERVED while one thread's
   SWIs were made with the lock let go of, so the other could claim it
   too.  */
#define PR_LEN (512 * 1024)
static unsigned char *pr_base;
static volatile int pr_phase[2];
static volatile long pr_bad[2];

static void
pr_meet (int id, int round)
{
  pr_phase[id] = round;
  while (pr_phase[!id] < round)
    sched_yield ();
}

static void *
pmprace_worker (void *arg)
{
  int id = (int) (long) arg;
  int round = 0;
  for (int n = 0; n < 200; n++)
    {
      pr_meet (id, ++round);
      if (mprotect (pr_base, PR_LEN, PROT_READ | PROT_WRITE))
	pr_bad[id]++;
      pr_meet (id, ++round);
      if (id == 0)
	{
	  for (size_t i = 0; i < PR_LEN; i += 1021)
	    pr_bad[id] += pr_base[i] != 0;
	  memset (pr_base, 0x5C, PR_LEN);
	}
      pr_meet (id, ++round);
      if (id == 0)
	{
	  if (mmap (pr_base, PR_LEN, PROT_NONE,
		    MAP_FIXED | MAP_PRIVATE | MAP_ANON, -1, 0) != pr_base)
	    pr_bad[id]++;
	}
      else if (mprotect (pr_base, PR_LEN, PROT_READ | PROT_WRITE))
	pr_bad[id]++;
      pr_meet (id, ++round);
      if (id == 0)
	{
	  if (mprotect (pr_base, PR_LEN, PROT_READ | PROT_WRITE))
	    pr_bad[id]++;
	  for (size_t i = 0; i < PR_LEN; i += 1021)
	    pr_bad[id] += pr_base[i] != 0;
	  if (mmap (pr_base, PR_LEN, PROT_NONE,
		    MAP_FIXED | MAP_PRIVATE | MAP_ANON, -1, 0) != pr_base)
	    pr_bad[id]++;
	}
    }
  return NULL;
}

static int
pmprace_mode (void)
{
  pr_base = mmap (NULL, PR_LEN, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);
  if (pr_base == MAP_FAILED)
    {
      printf ("WRONG: no mapping\nFAIL\n");
      return 1;
    }
  pthread_t t[2];
  long long t0 = now_ns ();
  for (int i = 0; i < 2; i++)
    make (&t[i], pmprace_worker, (void *) (long) i);
  for (int i = 0; i < 2; i++)
    pthread_join (t[i], NULL);
  long long t1 = now_ns ();
  extern char __pmp_mmap_error[];
  printf ("pmprace: 2 aux threads x 200 rounds on the same 512 KB: %lld ms,"
	  " wrong %ld and %ld%s%s\n", (t1 - t0) / 1000000, pr_bad[0],
	  pr_bad[1], __pmp_mmap_error[0] ? "; last error: " : "",
	  __pmp_mmap_error);
  int bad = pr_bad[0] || pr_bad[1];
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}

/* (P129) The cache's trim on an aux thread let the lock go between
   batches of pages it gave back, and another thread's new mapping could
   take the later batches' cached pages meanwhile; they were then given
   back from under it (0 A.D. on the ARMX6).  */
#include <setjmp.h>
#include <signal.h>
#define TR_AUX (1536u * 4096u)	/* 6 MB */
#define TR_C0 (1200u * 4096u)	/* 4.7 MB */
static volatile int tr_stop;
static volatile long tr_aux_rounds, tr_aux_bad;
static sigjmp_buf tr_jmp;
static volatile unsigned int tr_fault_addr;

static void
tr_segv (int sig, siginfo_t *si, void *uc)
{
  (void) sig;
  (void) uc;
  tr_fault_addr = (unsigned int) si->si_addr;
  siglongjmp (tr_jmp, 1);
}

static void *
trimrace_worker (void *arg)
{
  (void) arg;
  while (!tr_stop)
    {
      unsigned char *p = mmap (NULL, TR_AUX, PROT_READ | PROT_WRITE,
			       MAP_PRIVATE | MAP_ANON, -1, 0);
      if (p == MAP_FAILED)
	{
	  tr_aux_bad++;
	  continue;
	}
      for (size_t i = 0; i < TR_AUX; i += 4096)
	p[i] = 1;
      /* mremap's shrink is the call whose own hold is its only one
	 (munmap's PTHREAD_UNSAFE is a second), so its trim lets the
	 lock go.  */
      void *k = mremap (p, TR_AUX, 4096, 0);
      if (k != p)
	tr_aux_bad++;
      munmap (p, 4096);
      tr_aux_rounds++;
    }
  return NULL;
}

static int
trimrace_mode (int argc, char **argv)
{
  int rounds = argc > 2 ? atoi (argv[2]) : 600;
  const char *c = getenv ("UnixLib$MMapCache");
  printf ("trimrace: UnixLib$MMapCache %s, %d rounds\n", c ? c : "(unset)",
	  rounds);
  struct sigaction sa, old;
  memset (&sa, 0, sizeof (sa));
  sa.sa_sigaction = tr_segv;
  sa.sa_flags = SA_SIGINFO;
  sigaction (SIGSEGV, &sa, &old);
  pthread_t t;
  make (&t, trimrace_worker, NULL);
  volatile long faults = 0, nonzero = 0, failed = 0;
  volatile unsigned int first_fault = 0;
  long long t0 = now_ns ();
  for (int r = 0; r < rounds; r++)
    {
      unsigned char *volatile q = mmap (NULL, TR_C0, PROT_READ | PROT_WRITE,
			       MAP_PRIVATE | MAP_ANON, -1, 0);
      if (q == MAP_FAILED)
	{
	  failed++;
	  continue;
	}
      static volatile size_t i;
      i = 0;
      if (sigsetjmp (tr_jmp, 1))
	{
	  if (!faults++)
	    first_fault = tr_fault_addr;
	  i += 4096;
	}
      for (; i < TR_C0; i += 4096)
	{
	  nonzero += q[i] != 0;
	  q[i] = 2;
	}
      munmap (q, TR_C0);
    }
  long long t1 = now_ns ();
  tr_stop = 1;
  pthread_join (t, NULL);
  sigaction (SIGSEGV, &old, NULL);
  printf ("trimrace: %d rounds here, %ld on the aux thread, %lld ms;"
	  " faults %ld (first at &%08X), not zeroed %ld, mmap failed %ld/%ld\n",
	  rounds, tr_aux_rounds, (t1 - t0) / 1000000, faults, first_fault,
	  nonzero, failed, tr_aux_bad);
  int bad = faults || nonzero || failed || tr_aux_bad;
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}

/* (P130) A fatal SIGSEGV's report says where the data address is.  */
static int
fatalmap_mode (void)
{
  volatile char *p = mmap (NULL, 3 * 4096, PROT_READ | PROT_WRITE,
			   MAP_PRIVATE | MAP_ANON, -1, 0);
  if (p == MAP_FAILED || mprotect ((char *) p + 4096, 4096, PROT_NONE))
    {
      printf ("WRONG: no mapping\nFAIL\n");
      return 1;
    }
  printf ("fatalmap: writing to &%08X (PROT_NONE); the report should say"
	  " so\n", (unsigned int) (p + 4096 + 12));
  fflush (stdout);
  p[4096 + 12] = 1;
  printf ("WRONG: no fault\nFAIL\n");
  return 1;
}

/* (P132) UnixLib$TickerSolo.  */
extern unsigned int __pthread_ticker_state (int *running, int *held);
static volatile int ts_stop;
static volatile unsigned long ts_aux_work[2], ts_c0_work;
static pthread_mutex_t ts_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t ts_c = PTHREAD_COND_INITIALIZER;
static volatile int ts_flag;

static void *
ts_aux (void *arg)
{
  int id = (int) (long) arg;
  while (!ts_stop)
    {
      ts_aux_work[id]++;
      if (id == 1 && ts_flag == 1)
	{
	  struct timespec d = { 0, 200000000 };
	  nanosleep (&d, NULL);
	  pthread_mutex_lock (&ts_m);
	  ts_flag = 2;
	  pthread_cond_signal (&ts_c);
	  pthread_mutex_unlock (&ts_m);
	}
    }
  return NULL;
}

static void *
ts_core0 (void *arg)
{
  long long end = now_ns () + 1000000000LL;
  (void) arg;
  while (now_ns () < end)
    ts_c0_work++;
  return NULL;
}

/* The ticker's counters (pthread/ticker.c), sampled every 20 ms while
   ts_spin spins, printed for a phase that fails.  */
extern void __pthread_ticker_debug (unsigned int *v);
#define TS_SAMPLES 160
static unsigned int ts_trace[TS_SAMPLES][23];
static int ts_ntrace;

static void
ts_print_trace (const char *what)
{
  static const char *names[23] = { "ms", "tick", "frgn", "pre", "post",
    "psw", "poll", "pend", "work", "cbsem", "on", "sw", "rc", "rce",
    "held/flt", "cb", "cbquick", "cbskip", "quickpc", "skipwork",
    "skipcbsem", "skippc", "holdcb" };
  printf ("tickersolo: trace of '%s' (%d samples):\n ", what, ts_ntrace);
  for (int j = 0; j < 23; j++)
    printf (" %s", names[j]);
  printf ("\n");
  for (int i = 0; i < ts_ntrace; i++)
    {
      printf (" ");
      for (int j = 0; j < 23; j++)
	printf (j == 14 || j == 18 || j == 21 ? " %x" : " %u", ts_trace[i][j]);
      printf ("\n");
    }
}

/* Spin for MS milliseconds; returns the ticker calls meanwhile.  */
static unsigned int
ts_spin (int ms, int *running, int *held, unsigned long *loops)
{
  int r, h;
  unsigned int t0 = __pthread_ticker_state (&r, &h);
  long long start = now_ns ();
  long long end = start + (long long) ms * 1000000;
  long long next = start;
  unsigned long n = 0;
  ts_ntrace = 0;
  for (;;)
    {
      long long now = now_ns ();
      if (now >= next && ts_ntrace < TS_SAMPLES)
	{
	  ts_trace[ts_ntrace][0] = (unsigned int) ((now - start) / 1000000);
	  __pthread_ticker_debug (&ts_trace[ts_ntrace][1]);
	  ts_ntrace++;
	  next = now + 20000000;
	}
      if (now >= end)
	break;
      n++;
    }
  unsigned int t1 = __pthread_ticker_state (running, held);
  *loops = n;
  return t1 - t0;
}

static int
tickersolo_mode (void)
{
  const char *v = getenv ("UnixLib$TickerSolo");
  int bad = 0, r, h;
  unsigned long n;
  printf ("tickersolo: UnixLib$TickerSolo %s\n", v ? v : "(unset)");
  pthread_t a[2], c;
  for (int i = 0; i < 2; i++)
    make (&a[i], ts_aux, (void *) (long) i);
  /* Long enough for the switcher's recheck (every 64 switches).  */
  unsigned int k = ts_spin (2000, &r, &h, &n);
  printf ("tickersolo: main alone on core 0, first 2 s: %u ticks, running %d,"
	  " held %d\n", k, r, h);
  k = ts_spin (1000, &r, &h, &n);
  printf ("tickersolo: main alone on core 0, next 1 s: %u ticks, running %d,"
	  " held %d\n", k, r, h);
  if (k > 2 || r || !h)
    {
      printf ("WRONG: the ticker should be off\n");
      ts_print_trace ("main alone, next 1 s");
      bad++;
    }
  pthread_attr_t c0;
  pthread_attr_init (&c0);
  pthread_attr_setmwc_np (&c0, 0);
  if (pthread_create (&c, &c0, ts_core0, NULL) != 0)
    {
      printf ("WRONG: no core-0 thread\nFAIL\n");
      return 1;
    }
  k = ts_spin (500, &r, &h, &n);
  printf ("tickersolo: with a second core-0 thread, 0.5 s: %u ticks,"
	  " running %d, held %d; main %lu loops, the other %lu\n", k, r, h, n,
	  ts_c0_work);
  {
    /* The longest stretch of samples with ticks but no switch (P161:
       a switch can come from a release of the hold, not a callback).  */
    unsigned int worst = 0;
    int from = 0;
    for (int i = 1; i < ts_ntrace; i++)
      {
	if (ts_trace[i][11] != ts_trace[from][11])
	  from = i;
	else if (ts_trace[i][1] - ts_trace[from][1] >= 3
		 && ts_trace[i][0] - ts_trace[from][0] > worst)
	  worst = ts_trace[i][0] - ts_trace[from][0];
      }
    printf ("tickersolo: second core-0 thread: longest stretch of ticks with"
	    " no switch %u ms\n", worst);
    if (worst >= 100 && !(k < 5 || !r || h || n == 0 || ts_c0_work == 0))
      ts_print_trace ("with a second core-0 thread (passed)");
  }
  if (k < 5 || !r || h || n == 0 || ts_c0_work == 0)
    {
      printf ("WRONG: the ticker should run, and both threads progress\n");
      ts_print_trace ("with a second core-0 thread");
      bad++;
    }
  pthread_join (c, NULL);
  k = ts_spin (1000, &r, &h, &n);
  printf ("tickersolo: that thread ended, 1 s: %u ticks, running %d, held %d\n",
	  k, r, h);
  if (k > 2 || r || !h)
    {
      printf ("WRONG: the ticker should be off again\n");
      ts_print_trace ("that thread ended");
      bad++;
    }
  long long t0 = now_ns ();
  pthread_mutex_lock (&ts_m);
  ts_flag = 1;
  while (ts_flag != 2)
    pthread_cond_wait (&ts_c, &ts_m);
  pthread_mutex_unlock (&ts_m);
  printf ("tickersolo: a condition wait woken by an aux thread: %lld ms\n",
	  (now_ns () - t0) / 1000000);
  ts_stop = 1;
  for (int i = 0; i < 2; i++)
    pthread_join (a[i], NULL);
  printf ("tickersolo: aux work %lu and %lu\n", ts_aux_work[0], ts_aux_work[1]);
  if (!ts_aux_work[0] || !ts_aux_work[1])
    bad++;
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad != 0;
}


/* cbgap [aux]: two core-0 threads (main and one more) spin for 4 s with
   the ticker running; AUX (0-3) threads spin on other cores meanwhile.
   Main samples the callback count every 10 ms: the longest stretch with
   3 or more ticks and no callback, and how many stretches of 100 ms or
   more.  A diagnosis aid (no PASS/FAIL beyond the threads progressing).  */
static volatile int cg_stop;
static volatile unsigned long cg_aux_work[3], cg_c0_work;

static void *
cg_aux (void *arg)
{
  int id = (int) (long) arg;
  while (!cg_stop)
    cg_aux_work[id]++;
  return NULL;
}

static void *
cg_core0 (void *arg)
{
  (void) arg;
  while (!cg_stop)
    cg_c0_work++;
  return NULL;
}

/* cbgap N plain: main reads no clock and makes no SWI: it spins until
   200 ticks have passed, reading the counters every 4096 loops.  */
extern int __ul_mwc_core0_counter (uint64_t *ticks);
static int cg_how;	/* 0 nothing, 1 the counter, 2 OS_ReadMonotonicTime,
			   3 clock_gettime (CLOCK_MONOTONIC) */
static volatile unsigned int cg_sink;

static int
cbgap_plain (int naux)
{
  pthread_t a[3], c;
  if (naux < 0 || naux > 3)
    naux = 0;
  for (int i = 0; i < naux; i++)
    make (&a[i], cg_aux, (void *) (long) i);
  pthread_attr_t c0;
  pthread_attr_init (&c0);
  pthread_attr_setmwc_np (&c0, 0);
  if (pthread_create (&c, &c0, cg_core0, NULL) != 0)
    {
      printf ("WRONG: no core-0 thread\nFAIL\n");
      return 1;
    }
  unsigned int v[22];
  __pthread_ticker_debug (v);
  unsigned int t0 = v[0], cb0 = v[14], from_cb = v[10], from_tick = v[0];
  unsigned int sw0 = v[10];
  unsigned int worst = 0, gaps = 0;
  int in_gap = 0;
  unsigned long loops = 0;
  for (;;)
    {
      if (cg_how == 1)
	{
	  uint64_t cc;
	  __ul_mwc_core0_counter (&cc);
	  cg_sink += (unsigned int) cc;
	}
      else if (cg_how == 2)
	{
	  unsigned int cs;
	  _swix (OS_ReadMonotonicTime, _OUT(0), &cs);
	  cg_sink += cs;
	}
      else if (cg_how == 3)
	cg_sink += (unsigned int) now_ns ();
      if ((++loops & (cg_how ? 63 : 4095)) == 0)
	{
	  __pthread_ticker_debug (v);
	  if (v[10] != from_cb)
	    {
	      from_cb = v[10];
	      from_tick = v[0];
	      in_gap = 0;
	    }
	  else
	    {
	      if (v[0] - from_tick > worst)
		worst = v[0] - from_tick;
	      if (!in_gap && v[0] - from_tick >= 5)
		{
		  gaps++;
		  in_gap = 1;
		}
	    }
	  if (v[0] - t0 >= 200)
	    break;
	}
    }
  cg_stop = 1;
  pthread_join (c, NULL);
  for (int i = 0; i < naux; i++)
    pthread_join (a[i], NULL);
  printf ("cbgap %s: %d aux: ticks %u, callbacks %u, switches %u; longest"
	  " run of ticks with no switch %u, %u runs of 5 or more; main %lu loops, the"
	  " other %lu\n", cg_how == 0 ? "plain" : cg_how == 1 ? "counter"
	  : cg_how == 2 ? "swi" : "clock", naux, v[0] - t0, v[14] - cb0,
	  v[10] - sw0, worst, gaps, loops,
	  cg_c0_work);
  printf ("%s\n", loops && cg_c0_work ? "PASS" : "FAIL");
  return !(loops && cg_c0_work);
}

static int
cbgap_mode (int naux)
{
  pthread_t a[3], c;
  if (naux < 0 || naux > 3)
    naux = 0;
  for (int i = 0; i < naux; i++)
    make (&a[i], cg_aux, (void *) (long) i);
  pthread_attr_t c0;
  pthread_attr_init (&c0);
  pthread_attr_setmwc_np (&c0, 0);
  if (pthread_create (&c, &c0, cg_core0, NULL) != 0)
    {
      printf ("WRONG: no core-0 thread\nFAIL\n");
      return 1;
    }
  unsigned int v[22], from_cb = 0, from_tick = 0, gaps = 0;
  long long start = now_ns (), end = start + 4000000000LL, next = start;
  long long from_t = start, worst = 0, last = start, maxslice = 0;
  unsigned long loops = 0;
  __pthread_ticker_debug (v);
  from_cb = v[10];
  from_tick = v[0];
  unsigned int cb0 = v[14], t0 = v[0], q0 = v[15], s0 = v[16];
  int in_gap = 0;
  for (;;)
    {
      long long now = now_ns ();
      if (now - last > maxslice)
	maxslice = now - last;	/* main was away this long */
      last = now;
      if (now >= next)
	{
	  __pthread_ticker_debug (v);
	  if (v[14] != from_cb)
	    {
	      from_cb = v[10];
	      from_tick = v[0];
	      from_t = now;
	      in_gap = 0;
	    }
	  else if (v[0] - from_tick >= 3)
	    {
	      if (now - from_t > worst)
		worst = now - from_t;
	      if (!in_gap && now - from_t >= 100000000)
		{
		  gaps++;
		  in_gap = 1;
		}
	    }
	  next = now + 10000000;
	}
      if (now >= end)
	break;
      loops++;
    }
  __pthread_ticker_debug (v);
  cg_stop = 1;
  pthread_join (c, NULL);
  for (int i = 0; i < naux; i++)
    pthread_join (a[i], NULL);
  printf ("cbgap: %d aux: 4 s, ticks %u, callbacks %u (returned at once %u,"
	  " skipped %u); longest stretch of ticks with no switch %lld ms,"
	  " %u of 100 ms or more; main away at most %lld ms; main %lu loops,"
	  " the other %lu\n", naux, v[0] - t0, v[14] - cb0, v[15] - q0,
	  v[16] - s0, worst / 1000000, gaps, maxslice / 1000000, loops,
	  cg_c0_work);
  printf ("%s\n", loops && cg_c0_work ? "PASS" : "FAIL");
  return !(loops && cg_c0_work);
}


/* (P162) prio: thread priorities (MWC 1.17, interface level 16).  */
static volatile int pr_stop;
static volatile unsigned long pr_work[16];

static void *
pr_spin (void *arg)
{
  int i = (int) (long) arg;
  while (!pr_stop)
    pr_work[i]++;
  return NULL;
}

static void *
pr_wait (void *arg)
{
  (void) arg;
  while (!pr_stop)
    usleep (1000);
  return NULL;
}

static volatile long long pr_slept;
static volatile int pr_sleep_r, pr_sleep_errno;

static void *
pr_stopper (void *arg)
{
  (void) arg;
  long long t0 = now_ns ();
  struct timespec d = { 1, 0 };
  pr_sleep_r = nanosleep (&d, NULL);	/* (usleep takes under 1 s) */
  pr_sleep_errno = errno;
  pr_slept = now_ns () - t0;
  pr_stop = 1;
  return NULL;
}

extern int __ul_mwc_priority (pthread_t thread, int set, int *prio);

/* MWC's level for T, or 999.  */
static int
pr_level (pthread_t t)
{
  int p = 999;
  return __ul_mwc_priority (t, 0, &p) == 0 ? p : 999;
}

/* (P163) On a worker: nice values fold into MWC's bands.  */
static volatile int pr_nice_res[4];

static void *
pr_nicer (void *arg)
{
  (void) arg;
  pthread_t me = pthread_self ();
  pr_nice_res[0] = setpriority (PRIO_PROCESS, 0, 5) == 0 ? pr_level (me) : 998;
  pr_nice_res[1] = setpriority (PRIO_PROCESS, 0, 15) == 0 ? pr_level (me) : 998;
  /* Negative nice may be refused (EACCES), as before.  */
  pr_nice_res[2] = setpriority (PRIO_PROCESS, 0, -10) == 0 ? pr_level (me) : 997;
  pr_nice_res[3] = setpriority (PRIO_PROCESS, 0, 0) == 0 ? pr_level (me) : 998;
  return NULL;
}

static int
pr_get (pthread_t t)
{
  int pol = -1;
  struct sched_param sp = { 99 };
  if (pthread_getschedparam (t, &pol, &sp) != 0 || pol != SCHED_OTHER)
    return 999;
  return sp.sched_priority;
}

static int
pr_set (pthread_t t, int p)
{
  struct sched_param sp = { p };
  return pthread_setschedparam (t, SCHED_OTHER, &sp);
}

static int
prio_mode (void)
{
  int bad = 0;
  pthread_t me = pthread_self ();
  /* Single-core safe: before the program has a thread on a worker core,
     no priorities, whatever MWC is loaded.  */
  if (sched_get_priority_min (SCHED_OTHER) != 0
      || sched_get_priority_max (SCHED_OTHER) != 0
      || pr_set (me, 1) != EINVAL)
    printf ("WRONG: priorities before any worker thread\n"), bad++;
  {
    struct sched_param f = { 10 };
    if (pthread_setschedparam (me, SCHED_FIFO, &f) != ENOTSUP
	|| sched_get_priority_max (SCHED_FIFO) != 0)
      printf ("WRONG: SCHED_FIFO before any worker thread\n"), bad++;
  }
  /* A worker thread, made now (it waits for pr_stop).  */
  pr_stop = 0;
  pthread_t w;
  if (make (&w, pr_wait, NULL) != 0)
    {
      printf ("WRONG: no worker thread\nFAIL\n");
      return 1;
    }
  int lo = sched_get_priority_min (SCHED_OTHER);
  int hi = sched_get_priority_max (SCHED_OTHER);
  printf ("prio: MWC level %d, %d workers; SCHED_OTHER range %d..%d\n",
	  __ul_mwc.level, __ul_mwc.workers, lo, hi);
  if (__ul_mwc.level < 16 || __ul_mwc.workers < 1)
    {
      /* Single-core safe: nothing changes.  */
      if (lo != 0 || hi != 0)
	printf ("WRONG: range should be 0..0\n"), bad++;
      if (pr_set (me, 0) != 0 || pr_set (me, 1) != EINVAL || pr_get (me) != 0)
	printf ("WRONG: only 0 should be accepted\n"), bad++;
      struct sched_param f = { 10 };
      if (pthread_setschedparam (me, SCHED_FIFO, &f) != ENOTSUP)
	printf ("WRONG: SCHED_FIFO should be ENOTSUP\n"), bad++;
      pthread_attr_t a = aux_attr;
      struct sched_param sp = { 5 };
      pthread_attr_setschedparam (&a, &sp);
      pthread_t t;
      if (pthread_create (&t, &a, pr_wait, NULL) == 0)
	{
	  if (pr_get (t) != 0)
	    printf ("WRONG: a new thread's priority %d, not 0\n", pr_get (t)),
	    bad++;
	  pr_stop = 1;
	  pthread_join (t, NULL);
	}
      pr_stop = 1;
      pthread_join (w, NULL);
      printf ("%s\n", bad ? "FAIL" : "PASS");
      return bad != 0;
    }
  if (lo != -16 || hi != 15)
    printf ("WRONG: range should be -16..15\n"), bad++;

  /* Core 0: accepted and recorded, no effect.  */
  if (pr_set (me, 5) != 0 || pr_get (me) != 5)
    printf ("WRONG: core 0: set 5, got %d\n", pr_get (me)), bad++;
  if (pr_set (me, 16) != EINVAL || pr_set (me, -17) != EINVAL)
    printf ("WRONG: out of range accepted\n"), bad++;
  pr_set (me, 0);

  /* The worker thread: set, read back through MWC.  */
  if (pr_get (w) != 0)
    printf ("WRONG: worker starts at %d\n", pr_get (w)), bad++;
  if (pr_set (w, -3) != 0 || pr_get (w) != -3)
    printf ("WRONG: worker: set -3, got %d\n", pr_get (w)), bad++;
  /* Explicit, through the attribute.  */
  pthread_attr_t a = aux_attr;
  struct sched_param sp = { 4 };
  pthread_attr_setinheritsched (&a, PTHREAD_EXPLICIT_SCHED);
  pthread_attr_setschedparam (&a, &sp);
  pthread_t e;
  if (pthread_create (&e, &a, pr_wait, NULL) != 0 || pr_get (e) != 4)
    printf ("WRONG: explicit 4, got %d\n", pr_get (e)), bad++;
  /* Inherited from the creator (main's recorded 2).  */
  pr_set (me, 2);
  pthread_t h;
  if (make (&h, pr_wait, NULL) != 0 || pr_get (h) != 2)
    printf ("WRONG: inherited 2, got %d\n", pr_get (h)), bad++;
  pr_set (me, 0);

  /* (P163) SCHED_FIFO/SCHED_RR folded into bands; nice too.  */
  if (sched_get_priority_min (SCHED_FIFO) != 1
      || sched_get_priority_max (SCHED_RR) != 99)
    printf ("WRONG: SCHED_FIFO/RR range should be 1..99\n"), bad++;
  {
    struct sched_param f = { 60 };
    int pol = -1;
    struct sched_param g = { 0 };
    if (pthread_setschedparam (w, SCHED_FIFO, &f) != 0
	|| pthread_getschedparam (w, &pol, &g) != 0 || pol != SCHED_FIFO
	|| g.sched_priority != 60 || pr_level (w) != 8)
      printf ("WRONG: worker SCHED_FIFO 60: policy %d, %d, level %d\n", pol,
	      g.sched_priority, pr_level (w)), bad++;
    f.sched_priority = 20;
    if (pthread_setschedparam (w, SCHED_RR, &f) != 0 || pr_level (w) != 4)
      printf ("WRONG: worker SCHED_RR 20: level %d\n", pr_level (w)), bad++;
    f.sched_priority = 0;
    if (pthread_setschedparam (w, SCHED_FIFO, &f) != EINVAL)
      printf ("WRONG: SCHED_FIFO 0 accepted\n"), bad++;
    f.sched_priority = 100;
    if (pthread_setschedparam (w, SCHED_FIFO, &f) != EINVAL)
      printf ("WRONG: SCHED_FIFO 100 accepted\n"), bad++;
    f.sched_priority = 10;
    if (pthread_setschedparam (me, SCHED_FIFO, &f) != 0
	|| pthread_getschedparam (me, &pol, &g) != 0 || pol != SCHED_FIFO
	|| g.sched_priority != 10)
      printf ("WRONG: core 0 SCHED_FIFO 10 not recorded\n"), bad++;
    pr_set (me, 0);
    pr_set (w, 0);
    /* An attribute's 60 (a real-time value) gives +8.  */
    pthread_attr_t r = aux_attr;
    struct sched_param q = { 60 };
    pthread_attr_setschedparam (&r, &q);
    pthread_t rt;
    if (pthread_create (&rt, &r, pr_wait, NULL) != 0 || pr_level (rt) != 8)
      printf ("WRONG: attribute 60: level %d\n", pr_level (rt)), bad++;
    else
      pthread_join ((pr_stop = 1, rt), NULL), pr_stop = 0;
    /* nice on a worker thread.  */
    pthread_t nt;
    if (make (&nt, pr_nicer, NULL) == 0)
      {
	pthread_join (nt, NULL);
	printf ("prio: nice 5 -> %d, 15 -> %d, -10 -> %d (997: refused),"
		" 0 -> %d\n", pr_nice_res[0], pr_nice_res[1], pr_nice_res[2],
		pr_nice_res[3]);
	if (pr_nice_res[0] != -4 || pr_nice_res[1] != -8
	    || (pr_nice_res[2] != 4 && pr_nice_res[2] != 997)
	    || pr_nice_res[3] != 0)
	  printf ("WRONG: nice bands\n"), bad++;
      }
    setpriority (PRIO_PROCESS, 0, 0);
  }

  pr_stop = 1;
  pthread_join (w, NULL);
  pthread_join (e, NULL);
  pthread_join (h, NULL);

  /* Core 0 keeps the round robin: main at 15, another core-0 thread at
     -16, both spinning: neither gets more than three times the other.  */
  pr_set (me, 15);
  pthread_attr_t c0;
  pthread_attr_init (&c0);
  pthread_attr_setmwc_np (&c0, 0);
  sp.sched_priority = -16;
  pthread_attr_setschedparam (&c0, &sp);
  pr_stop = 0;
  pr_work[0] = pr_work[1] = 0;
  pthread_t c, stopper;
  pthread_create (&c, &c0, pr_spin, (void *) 1);
  /* A worker stops them after 1 s (main only spins).  */
  make (&stopper, pr_stopper, NULL);
  while (!pr_stop)
    pr_work[0]++;
  pthread_join (c, NULL);
  pthread_join (stopper, NULL);
  pr_set (me, 0);
  printf ("prio: core 0, main at 15 %lu loops, a thread at -16 %lu"
	  " (the stopper slept %lld ms, nanosleep %d, errno %d)\n",
	  pr_work[0], pr_work[1], pr_slept / 1000000, pr_sleep_r,
	  pr_sleep_errno);
  if (pr_work[0] == 0 || pr_work[1] == 0 || pr_work[0] > 3 * pr_work[1]
      || pr_work[1] > 3 * pr_work[0])
    printf ("WRONG: core 0's turns should stay about equal\n"), bad++;

  /* On the workers: more busy threads than workers, half at 0, half at
     -1: those at 0 should get most of the time (MWC: about 86/14).  */
  int n = __ul_mwc.workers + 1;
  if (n > 8)
    n = 8;
  pthread_t s[16];
  pr_stop = 0;
  for (int i = 0; i < 2 * n; i++)
    {
      pr_work[i] = 0;
      pthread_attr_t b = aux_attr;
      struct sched_param q = { i < n ? 0 : -1 };
      pthread_attr_setschedparam (&b, &q);
      if (pthread_create (&s[i], &b, pr_spin, (void *) (long) i) != 0)
	{
	  printf ("WRONG: thread %d not made\n", i);
	  bad++;
	}
      if (i >= n)
	pr_set (s[i], -1);	/* (as the attribute: set again while it runs) */
    }
  long long t0 = now_ns ();
  struct timespec d2 = { 2, 0 };
  int ur = nanosleep (&d2, NULL);
  long long t1 = now_ns ();
  pr_stop = 1;
  printf ("prio: main slept %lld ms (nanosleep %d)\n", (t1 - t0) / 1000000, ur);
  unsigned long long high = 0, low = 0;
  for (int i = 0; i < 2 * n; i++)
    {
      pthread_join (s[i], NULL);
      if (i < n)
	high += pr_work[i];
      else
	low += pr_work[i];
    }
  unsigned int share = high + low ? (unsigned int) (high * 100 / (high + low))
		       : 0;
  printf ("prio: workers, %d threads at 0 and %d at -1: %u%% / %u%%\n", n, n,
	  share, 100 - share);
  if (share < 70)
    printf ("WRONG: the threads at 0 should get most of the time\n"), bad++;
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad != 0;
}

/* (P79) Octave's gap 23: a pthread_atfork prepare handler that joins a
   thread on another core (as OpenBLAS's does), run by popen's vfork.
   popen held thread switching off across the call, so the join's wait
   aborted ("pthread_yield called with context switching disabled").
   Also two write-mode popens closed in the other order (pclose unlinked
   the wrong entry).  */
static pthread_t pf_worker;
static volatile int pf_stop, pf_prepared, pf_parented;

static void *
pf_spin (void *arg)
{
  (void) arg;
  while (!pf_stop)
    sched_yield ();
  return NULL;
}

static void
pf_prepare (void)
{
  pf_stop = 1;
  pthread_join (pf_worker, NULL);
  pf_prepared++;
}

static void
pf_parent (void)
{
  pf_stop = 0;
  make (&pf_worker, pf_spin, NULL);
  pf_parented++;
}

static int
popenfork_mode (void)
{
  int bad = 0;
  pthread_atfork (pf_prepare, pf_parent, NULL);
  make (&pf_worker, pf_spin, NULL);
  for (int n = 0; n < 3; n++)
    {
      FILE *f = popen ("Echo hello", "r");
      char line[64] = "";
      if (!f || !fgets (line, sizeof (line), f) || strncmp (line, "hello", 5))
	printf ("WRONG: popen %d read \"%s\"\n", n, line), bad++;
      if (f)
	pclose (f);
    }
  if (pf_prepared != 3 || pf_parented != 3)
    printf ("WRONG: handlers ran %d and %d times\n", pf_prepared,
	    pf_parented), bad++;
  FILE *w1 = popen ("Echo one", "w");
  FILE *w2 = popen ("Echo two", "w");
  FILE *w3 = popen ("Echo three", "w");
  if (!w1 || !w2 || !w3)
    printf ("WRONG: write-mode popen\n"), bad++;
  else
    {
      int r2 = pclose (w2), r1 = pclose (w1), r3 = pclose (w3);
      if (r1 == -1 || r2 == -1 || r3 == -1)
	printf ("WRONG: pclose gave %d %d %d\n", r2, r1, r3), bad++;
    }
  pf_stop = 1;
  pthread_join (pf_worker, NULL);
  printf ("popenfork: 3 popens with a prepare handler joining an aux thread;"
	  " handlers %d/%d; 3 write-mode pipes closed out of order\n",
	  pf_prepared, pf_parented);
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}

/* (P80) Octave's gap 24: run with stdout redirected by UnixLib
   (mwcruntest popenfail > file 2>&1).  A popen'd command that fails made
   the kernel close the pipe's handle; __fork_post then reopened it and
   put it under the parent's fd 1, so the rest of the output went into
   the pipe file and the stdout file stayed open after exit.  The file
   must hold the lines a to f, and be closed (the Obey file Types it).  */
static int
popenfail_mode (void)
{
  char line[200];
  printf ("a\n");
  fflush (stdout);
  FILE *f = popen ("nosuchcmd99 x", "r");
  int n = 0;
  while (f && fgets (line, sizeof (line), f))
    n++;
  if (f)
    pclose (f);
  printf ("b (the failing command gave %d lines)\n", n);
  fflush (stdout);
  f = popen ("Echo c", "r");
  if (f && fgets (line, sizeof (line), f))
    printf ("%s", line);
  else
    printf ("WRONG: no c\n");
  if (f)
    pclose (f);
  printf ("d\n");
  fflush (stdout);
  int st = system ("nosuchcmd98");
  printf ("e (system gave %d)\n", st);
  f = popen ("nosuchcmd97", "r");
  if (f)
    pclose (f);
  printf ("f\nPASS if a to f are all here\n");
  return 0;
}

/* (P80) closename NAME: close any RISC OS file handle open on a file
   whose canonical name ends with NAME (to tidy up after a library that
   left one open).  */
static int
closename_mode (const char *name)
{
  int closed = 0;
  for (int h = 1; h < 256; h++)
    {
      char buf[256];
      if (_swix (OS_Args, _INR (0, 2) | _IN (5), 7, h, buf, sizeof (buf)))
	continue;
      size_t lb = strlen (buf), ln = strlen (name);
      if (lb >= ln && !strcmp (buf + lb - ln, name))
	{
	  printf ("closename: handle %d is %s: closed\n", h, buf);
	  _swix (OS_Find, _INR (0, 1), 0, h);
	  closed++;
	}
    }
  printf ("closename: %d closed\n", closed);
  return 0;
}

/* (P81) Octave's gap 24, the case left: commands with their own
   redirection, and fork (not vfork) + exec of a program that doesn't
   exist (Octave's async system).  Run with stdout redirected; the file
   must hold the lines a to f and be closed afterwards.  */
static int
popenfail2_mode (void)
{
  printf ("a\n");
  fflush (stdout);
  int st = system ("nosuchcmd96 1>/dev/null 2>&1");
  printf ("b (system gave %d)\n", st);
  fflush (stdout);
  FILE *f = popen ("nosuchcmd95 1>/dev/null 2>&1", "r");
  if (f)
    pclose (f);
  printf ("c\n");
  fflush (stdout);
  pid_t pid = vfork ();
  if (pid == 0)
    {
      execl ("/bin/sh", "sh", "-c", "nosuchcmd94", (char *) NULL);
      _exit (127);
    }
  if (pid > 0)
    waitpid (pid, &st, 0);
  printf ("d (vfork + exec of /bin/sh)\n");
  fflush (stdout);
  pid = fork ();
  if (pid == 0)
    {
      execl ("/bin/sh", "sh", "-c", "nosuchcmd93", (char *) NULL);
      _exit (127);
    }
  if (pid > 0)
    waitpid (pid, &st, 0);
  printf ("e (fork + exec of /bin/sh: pid %d)\n", (int) pid);
  fflush (stdout);
  pid = fork ();
  if (pid == 0)
    {
      execl ("nosuchprog92", "nosuchprog92", (char *) NULL);
      _exit (127);
    }
  if (pid > 0)
    waitpid (pid, &st, 0);
  printf ("f\nPASS if a to f are all here\n");
  return 0;
}

/* (P82) Octave's gap 20: getrusage and CLOCK_PROCESS_CPUTIME_ID to
   the microsecond (they followed clock (): centiseconds).  2 ms of work
   must show as 1-30 ms in both; both agree with clock () within 30 ms.  */
#include <sys/resource.h>
static long long
ru_us (void)
{
  struct rusage ru;
  getrusage (RUSAGE_SELF, &ru);
  return (long long) ru.ru_utime.tv_sec * 1000000 + ru.ru_utime.tv_usec;
}

static long long
pc_us (void)
{
  struct timespec ts;
  if (clock_gettime (CLOCK_PROCESS_CPUTIME_ID, &ts))
    return -1;
  return (long long) ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

static int
cputime_mode (void)
{
  int bad = 0;
  long long r0 = ru_us (), p0 = pc_us ();
  long long t0 = now_ns ();
  while (now_ns () - t0 < 2000000)
    ;
  long long r1 = ru_us (), p1 = pc_us ();
  long long c = (long long) clock () * (1000000 / CLOCKS_PER_SEC);
  struct timespec res;
  int gr = clock_getres (CLOCK_PROCESS_CPUTIME_ID, &res);
  printf ("cputime: 2 ms of work: getrusage %lld us, CLOCK_PROCESS_CPUTIME_ID"
	  " %lld us (resolution %ld ns); since start %lld us, clock () %lld us\n",
	  r1 - r0, p1 - p0, gr ? -1L : res.tv_nsec, p1, c);
  if (r1 - r0 < 1000 || r1 - r0 > 30000 || p0 < 0 || p1 - p0 < 1000
      || p1 - p0 > 30000 || gr)
    printf ("WRONG: not to the microsecond\n"), bad++;
  if (p1 - c > 30000 || c - p1 > 30000)
    printf ("WRONG: doesn't agree with clock ()\n"), bad++;
  /* Never backwards over 100,000 reads.  */
  long long last = pc_us ();
  for (int i = 0; i < 100000; i++)
    {
      long long v = pc_us ();
      if (v < last)
	{
	  printf ("WRONG: went back %lld us\n", last - v);
	  bad++;
	  break;
	}
      last = v;
    }
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}

/* (P83) Octave's gap 17: a Unix directory named after a suffix ("c",
   "h"): mkdir, a file in it, stat, readdir, then the usual RISC OS-style
   "getopt/c" name still means getopt.c here.  */
#include <dirent.h>
#include <sys/stat.h>
static int
sfixdir_mode (void)
{
  int bad = 0;
  struct stat st;
  const char *base = "/<Wimp$ScrapDir>/ul17x";
  mkdir (base, 0777);
  /* Relative names, as untar and Octave's test kit use them.  */
  if (chdir (base))
    printf ("WRONG: chdir %s\n", base), bad++;
  mkdir ("run", 0777);
  int m = mkdir ("run/c", 0777);
  int s1 = stat ("run/c", &st);
  if (m || s1 || !S_ISDIR (st.st_mode))
    printf ("WRONG: mkdir run/c gave %d, stat %d, dir %d\n", m, s1,
	    s1 ? -1 : S_ISDIR (st.st_mode)), bad++;
  FILE *f = fopen ("run/c/partC.m", "w");
  if (!f || fputs ("x = 1;\n", f) < 0 || fclose (f))
    printf ("WRONG: can't write run/c/partC.m\n"), bad++;
  f = fopen ("run/c/partC.m", "r");
  char line[32] = "";
  if (!f || !fgets (line, sizeof line, f) || strcmp (line, "x = 1;\n"))
    printf ("WRONG: can't read run/c/partC.m back\n"), bad++;
  if (f)
    fclose (f);
  int type = 0;
  _swix (OS_File, _INR (0, 1) | _OUT (0), 17,
	 "<Wimp$ScrapDir>.ul17x.run.c.partC/m", &type);
  if (type != 1)
    printf ("WRONG: not at <Wimp$ScrapDir>.ul17x.run.c.partC/m (type %d)\n",
	    type), bad++;
  /* (P86) "run/c" holds partC/m (a "/" in its name): an ordinary
     directory, so it is listed as "c", and readdir of it gives partC.m.  */
  char seen[200] = "";
  DIR *d = opendir ("run");
  struct dirent *e;
  while (d && (e = readdir (d)))
    if (strcmp (e->d_name, ".") && strcmp (e->d_name, ".."))
      strcat (strcat (seen, " "), e->d_name);
  if (d)
    closedir (d);
  printf ("sfixdir: readdir (\"run\"):%s\n", seen);
  if (strcmp (seen, " c"))
    printf ("WRONG: run should list \"c\"\n"), bad++;
  seen[0] = '\0';
  d = opendir ("run/c");
  while (d && (e = readdir (d)))
    if (strcmp (e->d_name, ".") && strcmp (e->d_name, ".."))
      strcat (strcat (seen, " "), e->d_name);
  if (d)
    closedir (d);
  printf ("sfixdir: readdir (\"run/c\"):%s\n", seen);
  if (strcmp (seen, " partC.m"))
    printf ("WRONG: run/c should list partC.m\n"), bad++;
  /* A real suffix directory (C sources) is listed as before: src/foo.c
     is src.c.foo, and readdir ("src") gives foo.c, not c.  */
  mkdir ("src", 0777);
  f = fopen ("src/foo.c", "w");
  if (f)
    fclose (f);
  type = 0;
  _swix (OS_File, _INR (0, 1) | _OUT (0), 17,
	 "<Wimp$ScrapDir>.ul17x.src.c.foo", &type);
  seen[0] = '\0';
  d = opendir ("src");
  while (d && (e = readdir (d)))
    if (strcmp (e->d_name, ".") && strcmp (e->d_name, ".."))
      strcat (strcat (seen, " "), e->d_name);
  if (d)
    closedir (d);
  printf ("sfixdir: src/foo.c is src.c.foo (type %d); readdir (\"src\"):%s\n",
	  type, seen);
  if (type != 1 || strcmp (seen, " foo.c"))
    printf ("WRONG: a suffix directory isn't listed as before\n"), bad++;
  remove ("src/foo.c");
  rmdir ("src/c");
  rmdir ("src");
  f = fopen ("run/h", "w");	/* a file named after a suffix */
  if (!f || fclose (f) || stat ("run/h", &st) || !S_ISREG (st.st_mode))
    printf ("WRONG: file run/h\n"), bad++;
  remove ("run/h");
  /* RISC OS style (no "getopt" directory): getopt/c is still the RISC OS
     file "getopt/c".  */
  f = fopen ("getopt/c", "w");
  if (f)
    fclose (f);
  type = 0;
  _swix (OS_File, _INR (0, 1) | _OUT (0), 17,
	 "<Wimp$ScrapDir>.ul17x.getopt/c", &type);
  if (!f || type != 1)
    printf ("WRONG: getopt/c isn't the RISC OS file getopt/c any more\n"),
      bad++;
  _swix (OS_File, _INR (0, 1), 6, "<Wimp$ScrapDir>.ul17x.getopt/c");
  remove ("run/c/partC.m");
  rmdir ("run/c");
  rmdir ("run");
  chdir ("/<Wimp$ScrapDir>");
  rmdir (base);
  printf ("sfixdir: run/c made, run/c/partC.m written and read back, a file"
	  " run/h; getopt/c still the RISC OS getopt/c\n");
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}

/* (P84) Octave's gap 20, second half: gettimeofday and CLOCK_REALTIME on
   this core to the microsecond: 20,000 reads give many values, never go
   back, and stay within a centisecond of RISC OS's clock (time ()).  */
static int
todfine_mode (void)
{
  int bad = 0, distinct = 0, back = 0, zero = 0;
  struct timeval tv, prev = { 0, 0 };
  long long t0 = now_ns ();
  for (int i = 0; i < 20000; i++)
    {
      gettimeofday (&tv, NULL);
      if (i && (tv.tv_sec != prev.tv_sec || tv.tv_usec != prev.tv_usec))
	distinct++;
      if (i && (tv.tv_sec < prev.tv_sec
		|| (tv.tv_sec == prev.tv_sec && tv.tv_usec < prev.tv_usec)))
	back++;
      prev = tv;
    }
  long long t1 = now_ns ();
  /* tic/toc of nothing, 2,000 times.  */
  for (int i = 0; i < 2000; i++)
    {
      struct timespec a, b;
      clock_gettime (CLOCK_REALTIME, &a);
      clock_gettime (CLOCK_REALTIME, &b);
      if (a.tv_sec == b.tv_sec && a.tv_nsec == b.tv_nsec)
	zero++;
      if (b.tv_sec < a.tv_sec || (b.tv_sec == a.tv_sec && b.tv_nsec < a.tv_nsec))
	back++;
    }
  time_t now = time (NULL);
  gettimeofday (&tv, NULL);
  long d = (long) (tv.tv_sec - now);
  printf ("todfine: 20,000 gettimeofday on this core in %lld ms: %d changes,"
	  " %d backwards; 2,000 CLOCK_REALTIME pairs: %d equal; against"
	  " time (): %ld s\n", (t1 - t0) / 1000000, distinct, back, zero, d);
  if (distinct < 1000 || back || zero > 1000 || d < 0 || d > 1)
    printf ("WRONG\n"), bad++;
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}

/* (P85) Octave's gap 26: hidden files named like a suffix (".h", ".c"):
   written and read back, and no directory "h" made.  */

/* (P93) The OpenJDK port's item 4: statvfs/fstatvfs/statfs on a scrap
   directory, and fdopendir on it.  */
#include <sys/statvfs.h>
#include <sys/statfs.h>
static int
statvfs_mode (void)
{
  int bad = 0;
  const char *dir = "/<Wimp$ScrapDir>/ulsv";
  char path[80];
  mkdir (dir, 0777);
  snprintf (path, sizeof path, "%s/a.txt", dir);
  FILE *f = fopen (path, "w");
  if (f)
    fputs ("a\n", f), fclose (f);
  snprintf (path, sizeof path, "%s/b.txt", dir);
  f = fopen (path, "w");
  if (f)
    fputs ("b\n", f), fclose (f);

  struct statvfs v, w;
  if (statvfs (dir, &v) != 0)
    printf ("WRONG: statvfs: %s\n", strerror (errno)), bad++;
  else
    {
      printf ("statvfs: %lu-byte units, %llu total, %llu free, %llu MB free;"
	      " names %lu\n", v.f_frsize, (unsigned long long) v.f_blocks,
	      (unsigned long long) v.f_bavail,
	      (unsigned long long) v.f_bavail * v.f_frsize >> 20, v.f_namemax);
      if (v.f_frsize == 0 || v.f_blocks == 0 || v.f_bavail > v.f_blocks
	  || v.f_bfree != v.f_bavail)
	printf ("WRONG: statvfs values\n"), bad++;
    }
  int fd = open (path, O_RDONLY);
  if (fd < 0 || fstatvfs (fd, &w) != 0)
    printf ("WRONG: fstatvfs: %s\n", strerror (errno)), bad++;
  else if (w.f_blocks != v.f_blocks || w.f_frsize != v.f_frsize)
    printf ("WRONG: fstatvfs differs from statvfs\n"), bad++;
  if (fd >= 0)
    close (fd);
  struct statfs sf;
  if (statfs (dir, &sf) != 0 || sf.f_blocks != v.f_blocks)
    printf ("WRONG: statfs: %s\n", strerror (errno)), bad++;
  errno = 0;
  if (statvfs ("/<Wimp$ScrapDir>/ulsv-none", &v) != -1 || errno != ENOENT)
    printf ("WRONG: statvfs of a missing file: errno %d\n", errno), bad++;

  /* fdopendir: a stream on a directory fd, which it then owns.  */
  int dfd = open (dir, O_RDONLY);
  DIR *d = dfd >= 0 ? fdopendir (dfd) : NULL;
  if (d == NULL)
    printf ("WRONG: fdopendir: %s\n", strerror (errno)), bad++;
  else
    {
      int seen = 0, n = 0;
      struct dirent *e;
      while ((e = readdir (d)) != NULL)
	{
	  n++;
	  if (strcmp (e->d_name, "a.txt") == 0)
	    seen |= 1;
	  if (strcmp (e->d_name, "b.txt") == 0)
	    seen |= 2;
	}
      printf ("fdopendir: %d entries, a.txt and b.txt %s; dirfd %s\n", n,
	      seen == 3 ? "seen" : "NOT both seen",
	      dirfd (d) == dfd ? "is the fd" : "DIFFERS");
      if (seen != 3 || dirfd (d) != dfd)
	bad++;
      closedir (d);
      if (fcntl (dfd, F_GETFD) != -1)
	printf ("WRONG: closedir left the fd open\n"), bad++;
    }
  fd = open (path, O_RDONLY);
  errno = 0;
  if (fd >= 0 && (fdopendir (fd) != NULL || errno != ENOTDIR))
    printf ("WRONG: fdopendir of a file: errno %d\n", errno), bad++;
  if (fd >= 0)
    close (fd);
  remove (path);
  snprintf (path, sizeof path, "%s/a.txt", dir);
  remove (path);
  rmdir (dir);
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}


/* (P96) posix_spawn: this program spawns itself as "spawnchild", which
   writes a line to its stdout and ends with 42; a file action opens a
   scrap file as the child's stdout.  Then a program that doesn't exist
   (status 127), and the attribute/file-action calls.  */
#include <spawn.h>
static const char *sp_self;

static int
spawnchild_mode (void)
{
  printf ("spawn child: hello from pid %d\n", (int) getpid ());
  fflush (stdout);
  return 42;
}

static int
spawn_mode (void)
{
  int bad = 0;
  const char *out = "/<Wimp$ScrapDir>/ulspawn2";
  if (getenv ("ULSpawnMark"))
    {
      /* (Diagnosis: a mark that this ran, apart from stdout.)  */
      FILE *m = fopen ("/<Wimp$ScrapDir>/ulspawnmk", "a");
      if (m)
	{
	  fprintf (m, "spawn_mode ran, pid %d\n", (int) getpid ());
	  fclose (m);
	}
    }
  remove (out);
  posix_spawn_file_actions_t fa;
  posix_spawnattr_t at;
  posix_spawn_file_actions_init (&fa);
  posix_spawnattr_init (&at);
  if (posix_spawn_file_actions_addopen (&fa, 1, out,
					O_WRONLY | O_CREAT | O_TRUNC, 0644)
      || posix_spawn_file_actions_addclose (&fa, 9)
      || posix_spawn_file_actions_adddup2 (&fa, -1, 2) != EBADF)
    printf ("WRONG: file actions\n"), bad++;
  sigset_t s;
  sigemptyset (&s);
  sigaddset (&s, SIGUSR1);
  posix_spawnattr_setsigdefault (&at, &s);
  short fl;
  if (posix_spawnattr_setflags (&at, POSIX_SPAWN_SETSIGDEF)
      || posix_spawnattr_getflags (&at, &fl) || fl != POSIX_SPAWN_SETSIGDEF
      || posix_spawnattr_setflags (&at, 0x4000) != EINVAL)
    printf ("WRONG: attribute flags\n"), bad++;

  char *argv[] = { (char *) sp_self, (char *) "spawnchild", NULL };
  pid_t pid = -1;
  int r = posix_spawn (&pid, sp_self, &fa, &at, argv, NULL);
  int st = -1;
  pid_t w = r == 0 ? waitpid (pid, &st, 0) : -1;
  printf ("spawn: posix_spawn %d, pid %d, waitpid %d, status %d (exit %d)\n",
	  r, (int) pid, (int) w, st, WIFEXITED (st) ? WEXITSTATUS (st) : -1);
  if (r != 0 || w != pid || !WIFEXITED (st) || WEXITSTATUS (st) != 42)
    printf ("WRONG: the child\n"), bad++;
  char line[80] = "";
  FILE *f = fopen (out, "r");
  if (f)
    {
      if (fgets (line, sizeof line, f) == NULL)
	line[0] = 0;
      fclose (f);
    }
  line[strcspn (line, "\n")] = 0;
  printf ("spawn: the child's stdout went to the file: \"%s\"\n", line);
  if (strncmp (line, "spawn child: hello", 18) != 0)
    printf ("WRONG: the file action\n"), bad++;
  /* This program's own stdout is still where it was.  */
  printf ("spawn: this line is on the parent's stdout\n");

  /* (Not a missing program: RISC OS shows "not found" on the screen.)  */

  /* A file action that fails is posix_spawn's error, and changes
     nothing here.  */
  posix_spawn_file_actions_t fb;
  posix_spawn_file_actions_init (&fb);
  posix_spawn_file_actions_addopen (&fb, 1, "/<Wimp$ScrapDir>/ul-no-dir/x",
				    O_RDONLY, 0);
  r = posix_spawn (&pid, sp_self, &fb, NULL, argv, NULL);
  printf ("spawn: a file action that fails: %d (%s)\n", r, strerror (r));
  if (r != ENOENT)
    printf ("WRONG: a failing file action\n"), bad++;
  posix_spawn_file_actions_destroy (&fb);
  printf ("spawn: and this line is still on the parent's stdout\n");

  posix_spawn_file_actions_destroy (&fa);
  posix_spawnattr_destroy (&at);
  remove (out);
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}


/* (P97) getifaddrs: the interfaces with an IPv4 address.  */
#include <ifaddrs.h>
#include <net/if.h>
#include <arpa/inet.h>
static int
ifaddrs_mode (void)
{
  struct ifaddrs *list;
  if (getifaddrs (&list) != 0)
    {
      printf ("WRONG: getifaddrs: %s\nFAIL\n", strerror (errno));
      return 1;
    }
  int n = 0, bad = 0;
  for (struct ifaddrs *i = list; i; i = i->ifa_next)
    {
      char a[20] = "-", m[20] = "-", b[20] = "-";
      if (i->ifa_addr)
	strcpy (a, inet_ntoa (((struct sockaddr_in *) i->ifa_addr)->sin_addr));
      if (i->ifa_netmask)
	strcpy (m, inet_ntoa (((struct sockaddr_in *) i->ifa_netmask)->sin_addr));
      if (i->ifa_broadaddr)
	strcpy (b, inet_ntoa (((struct sockaddr_in *) i->ifa_broadaddr)->sin_addr));
      printf ("ifaddrs: %-8s %-15s mask %-15s %s %-15s flags &%X%s%s\n",
	      i->ifa_name, a, m,
	      (i->ifa_flags & IFF_POINTOPOINT) ? "dst" : "brd", b,
	      i->ifa_flags, (i->ifa_flags & IFF_UP) ? " up" : "",
	      (i->ifa_flags & IFF_LOOPBACK) ? " loopback" : "");
      if (i->ifa_name == NULL || i->ifa_name[0] == 0 || i->ifa_addr == NULL
	  || i->ifa_addr->sa_family != AF_INET || i->ifa_netmask == NULL)
	bad++;
      n++;
    }
  freeifaddrs (list);
  printf ("ifaddrs: %d interface addresses\n%s\n", n,
	  bad || n == 0 ? "FAIL" : "PASS");
  return bad || n == 0;
}

static int
hiddensfx_mode (void)
{
  int bad = 0;
  struct stat st;
  const char *base = "/<Wimp$ScrapDir>/ul26x";
  mkdir (base, 0777);
  if (chdir (base))
    printf ("WRONG: chdir\n"), bad++;
  FILE *f = fopen (".h", "w");
  if (!f || fputs ("hidden\n", f) < 0 || fclose (f))
    printf ("WRONG: can't write .h\n"), bad++;
  char line[32] = "";
  f = fopen (".h", "r");
  if (!f || !fgets (line, sizeof line, f) || strcmp (line, "hidden\n"))
    printf ("WRONG: can't read .h back\n"), bad++;
  if (f)
    fclose (f);
  if (stat ("h", &st) == 0)
    printf ("WRONG: a \"h\" was made\n"), bad++;
  f = fopen ("h", "w");
  if (!f || fclose (f))
    printf ("WRONG: can't make a file h after .h\n"), bad++;
  int type = 0;
  _swix (OS_File, _INR (0, 1) | _OUT (0), 17, "<Wimp$ScrapDir>.ul26x./h",
	 &type);
  if (type != 1)
    printf ("WRONG: .h isn't the RISC OS file /h (type %d)\n", type), bad++;
  remove (".h");
  remove ("h");
  chdir ("/<Wimp$ScrapDir>");
  rmdir (base);
  printf ("hiddensfx: .h written and read back as RISC OS /h; no directory h"
	  "\n%s\n", bad ? "FAIL" : "PASS");
  return bad;
}

/* (P87, P88) The OpenJDK port: recoverable faults for a JIT.  A load
   from a PROT_NONE page and from NULL, an undefined instruction and a
   jump into a PROT_NONE page, each 10,000 times: the handler (set once,
   with sigaction, SA_SIGINFO) sees the faulting instruction's address as
   arm_pc and the data address as si_addr, sets arm_r0 and moves arm_pc
   on, and the code carries on with that r0 and its condition flags.
   signal () still resets the handler.  */
#include <ucontext.h>
extern char fr_ldr_insn[], fr_udf_insn[];
static volatile int fr_bad, fr_count;
static char *fr_page;
static volatile unsigned long fr_want_addr, fr_want_pc;

static int __attribute__ ((noinline))
fr_load (void *p)
{
  register void *r1 __asm__ ("r1") = p;
  register int r0 __asm__ ("r0") = 0;
  register int r3 __asm__ ("r3") = 0;
  __asm__ volatile ("cmp r1, r1\n\t"		/* Z set */
		    ".global fr_ldr_insn\n"
		    "fr_ldr_insn:\n\t"
		    "ldr r0, [r1, #8]\n\t"
		    "moveq r3, #1\n\t"		/* only if Z survived */
		    : "+r" (r0), "+r" (r3) : "r" (r1) : "cc", "memory");
  return r3 ? r0 : -1;
}

static int __attribute__ ((noinline))
fr_udf (void)
{
  register int r0 __asm__ ("r0") = 0;
  __asm__ volatile (".global fr_udf_insn\n"
		    "fr_udf_insn:\n\t"
		    ".word 0xe7f000f0\n\t"	/* udf #0 */
		    : "+r" (r0) : : "memory");
  return r0;
}

static void
fr_handler (int sig, siginfo_t *si, void *ctx)
{
  struct sigcontext *uc = ctx;
  fr_count++;
  if (sig == SIGSEGV && uc->arm_pc - (unsigned long) fr_page < 4096)
    {
      /* A jump into the page: back to the caller (whatever the pc, so a
	 wrong one can't run on through the page).  */
      if (uc->arm_pc != (unsigned long) fr_page
	  || (unsigned long) si->si_addr != (unsigned long) fr_page)
	{
	  if (fr_bad++ < 3)
	    printf ("WRONG: jump: pc %lx addr %p (want %p)\n", uc->arm_pc,
		    si->si_addr, fr_page);
	}
      uc->arm_r0 = 5;
      uc->arm_pc = uc->arm_lr;
      return;
    }
  if (uc->arm_pc != fr_want_pc
      || (sig == SIGSEGV && (unsigned long) si->si_addr != fr_want_addr)
      || si->si_signo != sig)
    {
      if (fr_bad++ < 3)
	printf ("WRONG: sig %d pc %lx (want %lx) addr %p (want %lx) code %d\n",
		sig, uc->arm_pc, fr_want_pc, si->si_addr, fr_want_addr,
		si->si_code);
    }
  uc->arm_r0 = sig == SIGSEGV ? 42 : 7;
  uc->arm_pc += 4;
}

static volatile int fr_usr1;
static void fr_usr1_handler (int sig) { (void) sig; fr_usr1++; }

static int
faultresume_mode (void)
{
  int bad = 0;
  struct sigaction sa;
  memset (&sa, 0, sizeof sa);
  sa.sa_sigaction = fr_handler;
  sa.sa_flags = SA_SIGINFO;
  sigaction (SIGSEGV, &sa, NULL);
  sigaction (SIGILL, &sa, NULL);
  fr_page = mmap (NULL, 4096, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);
  if (fr_page == MAP_FAILED)
    {
      printf ("WRONG: no page\nFAIL\n");
      return 1;
    }
  struct { const char *what; int n; } r[4];
  long long t0 = now_ns ();
  int ok = 0;
  fr_want_pc = (unsigned long) fr_ldr_insn;
  fr_want_addr = (unsigned long) fr_page + 8;
  for (int i = 0; i < 10000; i++)
    ok += fr_load (fr_page) == 42;
  long long t1 = now_ns ();
  r[0].what = "PROT_NONE load", r[0].n = ok;
  ok = 0;
  fr_want_addr = 8;
  int calls0 = fr_count;
  for (int i = 0; i < 10000; i++)
    ok += fr_load (NULL) == 42;
  r[1].what = "NULL load", r[1].n = ok;
  if (fr_count == calls0)
    {
      /* RISC OS maps the bottom of memory: no fault to catch.  */
      printf ("faultresume: a load from NULL+8 doesn't fault on this machine"
	      " (no handler call): not counted\n");
      r[1].n = 10000;
    }
  ok = 0;
  fr_want_pc = (unsigned long) fr_udf_insn;
  for (int i = 0; i < 10000; i++)
    ok += fr_udf () == 7;
  r[2].what = "udf", r[2].n = ok;
  ok = 0;
  int (*jump) (void) = (int (*) (void)) fr_page;
  for (int i = 0; i < 10000; i++)
    ok += jump () == 5;
  r[3].what = "jump into the page", r[3].n = ok;
  for (int i = 0; i < 4; i++)
    {
      printf ("faultresume: %s: %d of 10000 carried on right\n", r[i].what,
	      r[i].n);
      if (r[i].n != 10000)
	bad++;
    }
  printf ("faultresume: %d handler calls, %d wrong; %lld us a fault\n",
	  fr_count, fr_bad, (t1 - t0) / 10000 / 1000);
  bad += fr_bad != 0;
  struct sigaction old;
  sigaction (SIGSEGV, NULL, &old);
  if (old.sa_sigaction != fr_handler)
    printf ("WRONG: the sigaction handler was reset\n"), bad++;
  /* signal () still resets (SysV, as it always did here).  */
  signal (SIGUSR1, fr_usr1_handler);
  raise (SIGUSR1);
  sigaction (SIGUSR1, NULL, &old);
  if (fr_usr1 != 1 || old.sa_handler != SIG_DFL)
    printf ("WRONG: signal () handler: ran %d, then %s\n", fr_usr1,
	    old.sa_handler == SIG_DFL ? "SIG_DFL" : "kept"), bad++;
  munmap (fr_page, 4096);
  signal (SIGSEGV, SIG_DFL);
  signal (SIGILL, SIG_DFL);
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}

/* (P168, P170, the OpenJDK port) faultthreads: recoverable faults while other
   core-0 threads run, so the ticker is on.  Two threads each make 3,000
   faults the handler carries on from, a third only counts.  Every 16th
   handler call takes over a tick, so a switch is due when it returns.
   r4-r8 must be as they were, and every load must give 42.  With an
   argument, a thread on another core counts too (the big lock is used).
   5.0.3.15 lost the context there: a crash at a tiny pc.  Before P170 a
   thread could also be given the other's registers.  faultone: only the
   first thread faults (P168 alone).  */
static volatile int ft_stop, ft_bad, ft_calls;
static volatile unsigned int ft_spins, ft_aux_spins;
static volatile int ft_done[2];
static unsigned int ft_start;

/* A minute is far too long: say how far each thread got, and end.  */
static void
ft_check_time (const char *who)
{
  unsigned int t;
  _swix (OS_ReadMonotonicTime, _OUT(0), &t);
  if (t - ft_start < 6000)
    return;
  char m[160];
  int n = snprintf (m, sizeof m, "WRONG: stuck (%s): %d and %d faults, %d"
		    " handler calls, counting thread %u, aux %u\nFAIL\n", who,
		    ft_done[0], ft_done[1], ft_calls, ft_spins, ft_aux_spins);
  write (1, m, n);
  _exit (1);
}

static void
ft_handler (int sig, siginfo_t *si, void *ctx)
{
  struct sigcontext *uc = ctx;
  if (sig != SIGSEGV || uc->arm_r1 != (unsigned long) fr_page
      || (unsigned long) si->si_addr != uc->arm_r1 + 8)
    {
      if (ft_bad++ < 5)
	printf ("WRONG: handler: sig %d pc %lx r1 %lx addr %p\n", sig,
		uc->arm_pc, uc->arm_r1, si->si_addr);
      if (sig != SIGSEGV || ft_bad > 50)
	_exit (1);
    }
  if ((++ft_calls & 15) == 0)
    {
      unsigned int t0, t;
      _swix (OS_ReadMonotonicTime, _OUT(0), &t0);
      do
	_swix (OS_ReadMonotonicTime, _OUT(0), &t);
      while (t - t0 < 3);
      ft_check_time ("handler");
    }
  uc->arm_r0 = 42;
  uc->arm_pc += 4;
}

static int __attribute__ ((noinline))
ft_load (unsigned int seed)
{
  register void *r1 __asm__ ("r1") = fr_page;
  register unsigned int r2 __asm__ ("r2") = seed;
  register int r0 __asm__ ("r0") = 0;
  register unsigned int r3 __asm__ ("r3") = 0;
  __asm__ volatile ("add r4, r2, #1\n\t"
		    "add r5, r2, #2\n\t"
		    "add r6, r2, #3\n\t"
		    "add r7, r2, #4\n\t"
		    "add r8, r2, #5\n\t"
		    "cmp r1, r1\n\t"
		    "ldr r0, [r1, #8]\n\t"
		    "movne r0, #0\n\t"
		    "sub r4, r4, r2\n\t"
		    "sub r5, r5, r2\n\t"
		    "sub r6, r6, r2\n\t"
		    "sub r7, r7, r2\n\t"
		    "sub r8, r8, r2\n\t"
		    "orr r3, r4, r5, lsl #4\n\t"
		    "orr r3, r3, r6, lsl #8\n\t"
		    "orr r3, r3, r7, lsl #12\n\t"
		    "orr r3, r3, r8, lsl #16\n\t"
		    : "+r" (r0), "+r" (r3) : "r" (r1), "r" (r2)
		    : "r4", "r5", "r6", "r7", "r8", "cc", "memory");
  return r3 == 0x54321 ? r0 : -1;
}

static void *
ft_faulter (void *arg)
{
  unsigned int seed = (unsigned int) arg;
  int ok = 0;
  for (int i = 0; i < 3000; i++)
    {
      double d = i + 0.5;
      __asm__ volatile ("" : "+w" (d));
      ok += ft_load (seed + i) == 42 && d == i + 0.5;
      ft_done[seed == 0x1000] = i + 1;
    }
  return (void *) ok;
}

static void *
ft_counter (void *arg)
{
  volatile unsigned int *n = arg;
  while (!ft_stop)
    if ((++*n & 0xfffff) == 0 && n == &ft_spins)
      ft_check_time ("counter");
  return NULL;
}

/* cbguard (P183, from Strada): RISC OS calls the guard in the program's RMA
   block for a callback, and the guard goes on to UnixLib's handler only if
   the program is there.  "Not there" is played here by giving the guard a
   word that isn't: switching between core-0 threads must stop, with no harm
   to the thread that runs, and go on again after.  (Offsets in UnixLib's own
   block, struct __pthread_callevery_block.)  */
#define CG_GLOBAL 161
#define CG_SKIPPED 164
#define CG_CODE 165

/* Every register busy, for CS centiseconds: the times round, and 0 in *BAD
   if each gave the same.  */
static unsigned int
cg_work (int cs, int *bad)
{
  unsigned int t0, t, rounds = 0, first = 0;
  double dfirst = 0;
  _swix (OS_ReadMonotonicTime, _OUT(0), &t0);
  do
    {
      unsigned int a = 1, b = 2, c = 3, d = 4, e = 5, f = 6, g = 7, h = 8;
      double x = 1.25, y = 0.5;
      for (int i = 0; i < 20000; i++)
	{
	  a += b ^ (h << 3), b += c * 5, c ^= d + i, d += e >> 2;
	  e += f * 3, f ^= g, g += h + a, h = (h << 7 | h >> 25) + b;
	  x = x * 1.0000001 + y, y = y * 0.999999 + 0.25;
	}
      unsigned int r = a ^ b ^ c ^ d ^ e ^ f ^ g ^ h;
      if (rounds++ == 0)
	first = r, dfirst = x + y;
      else if (r != first || x + y != dfirst)
	++*bad;
      _swix (OS_ReadMonotonicTime, _OUT(0), &t);
    }
  while (t - t0 < (unsigned int) cs);
  return rounds;
}

static int
cbguard_mode (void)
{
  int bad = 0;
  unsigned int handler = 0, *blk = NULL;
  _swix (OS_ChangeEnvironment, _INR(0,3) | _OUTR(1,2), 7, 0, 0, 0, &handler,
	 &blk);
  int in_place = blk != NULL && handler == (unsigned int) (blk + CG_CODE);
  printf ("cbguard: the callback handler is &%X, the block &%X: %s\n", handler,
	  (unsigned int) blk, in_place ? "the guard" : "WRONG: not the guard");
  if (!in_place)
    {
      printf ("FAIL\n");
      return 1;
    }
  pthread_attr_t c0;
  pthread_attr_init (&c0);
  pthread_attr_setmwc_np (&c0, 0);
  pthread_t c;
  static volatile unsigned int spins;
  static unsigned int other = 0x1234;
  pthread_create (&c, &c0, ft_counter, (void *) &spins);
  const unsigned int word = blk[CG_GLOBAL];
  /* An address that isn't there: the first of these RISC OS says so of.  */
  unsigned int nowhere = 0;
  for (unsigned int a = 0x7FFFF000; a > 0x10000000 && !nowhere; a -= 0x1000000)
    {
      int flags;
      _swix (0x3A /* OS_ValidateAddress */, _INR(0,1) | _OUT(_FLAGS), a, a + 4,
	     &flags);
      if (flags & _C)
	nowhere = a;
    }
  static const char *const what[] = { "there", "not there", "another program's",
				      "there again" };
  for (int k = 0; k < 4; k++)
    {
      if (k == 1)
	blk[CG_GLOBAL] = nowhere;
      else if (k == 2)
	blk[CG_GLOBAL] = (unsigned int) &other;
      unsigned int s0 = spins, g0 = blk[CG_SKIPPED];
      int wrong = 0;
      unsigned int n = cg_work (100, &wrong);
      unsigned int s = spins - s0, g = blk[CG_SKIPPED] - g0;
      blk[CG_GLOBAL] = word;
      int here = k == 0 || k == 3;
      int ok = !wrong && (here ? s > 0 && g == 0 : s == 0 && g >= 10);
      printf ("cbguard: %s: the other thread counted %u, %u callbacks turned"
	      " away, %u sums, %d wrong%s\n", what[k], s, g, n, wrong,
	      ok ? "" : ": WRONG");
      bad += !ok;
    }
  ft_stop = 1;
  pthread_join (c, NULL);
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}

static int
faultthreads_mode (int aux, int one)
{
  int bad = 0;
  struct sigaction sa;
  memset (&sa, 0, sizeof sa);
  sa.sa_sigaction = ft_handler;
  sa.sa_flags = SA_SIGINFO;
  sigaction (SIGSEGV, &sa, NULL);
  setvbuf (stdout, NULL, _IONBF, 0);
  fr_page = mmap (NULL, 4096, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);
  if (fr_page == MAP_FAILED)
    {
      printf ("WRONG: no page\nFAIL\n");
      return 1;
    }
  _swix (OS_ReadMonotonicTime, _OUT(0), &ft_start);
  pthread_attr_t c0;
  pthread_attr_init (&c0);
  pthread_attr_setmwc_np (&c0, 0);
  pthread_t a = 0, b, c;
  if (aux && pthread_create (&a, &aux_attr, ft_counter,
			     (void *) &ft_aux_spins) != 0)
    printf ("WRONG: aux thread\n"), bad++, a = 0;
  if ((!one && pthread_create (&b, &c0, ft_faulter, (void *) 0x1000) != 0)
      || pthread_create (&c, &c0, ft_counter, (void *) &ft_spins) != 0)
    {
      printf ("WRONG: threads\nFAIL\n");
      return 1;
    }
  int ok1 = (int) ft_faulter ((void *) 0x100000), ok2 = 0;
  void *r = (void *) 3000;
  if (!one)
    pthread_join (b, &r);
  ok2 = (int) r;
  ft_stop = 1;
  pthread_join (c, NULL);
  if (a)
    pthread_join (a, NULL);
  printf ("faultthreads%s: %d and %d of 3000 carried on right, %d handler"
	  " calls, %d wrong; the counting thread got %s\n",
	  aux ? "mwc" : one ? " (one)" : "",
	  ok1, ok2, ft_calls, ft_bad, ft_spins ? "turns" : "none");
  bad += ok1 != 3000 || ok2 != 3000 || ft_bad || ft_spins == 0
	 || (a && ft_aux_spins == 0);
  signal (SIGSEGV, SIG_DFL);
  munmap (fr_page, 4096);
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}

/* (P177, the OpenJDK port) A SIGSEGV handler that takes a mutex other core-0
   threads are queued for, as HotSpot's may.  handlerlock: the handler only
   takes it when it's free (trylock); letting go of it with a thread still
   on its list used to be the fatal "pthread_yield called with context
   switching disabled".  handlerblock: it waits for it (pthread_mutex_lock),
   which can't work, as no other thread can run until the handler returns:
   must end the program, with a message that says so.  */
static pthread_mutex_t hl_m = PTHREAD_MUTEX_INITIALIZER;
static volatile int hl_block, hl_got, hl_queued, hl_calls;
static volatile unsigned int hl_turns;

static void
hl_handler (int sig, siginfo_t *si, void *ctx)
{
  struct sigcontext *uc = ctx;
  (void) sig, (void) si;
  hl_calls++;
  if ((hl_block ? pthread_mutex_lock (&hl_m) : pthread_mutex_trylock (&hl_m))
      == 0)
    {
      hl_got++;
      hl_queued += hl_m.waiting != NULL;
      pthread_mutex_unlock (&hl_m);
    }
  uc->arm_r0 = 42;
  uc->arm_pc += 4;
}

static void *
hl_user (void *arg)
{
  (void) arg;
  while (!ft_stop)
    {
      pthread_mutex_lock (&hl_m);
      sched_yield ();		/* others queue for it */
      hl_turns++;
      pthread_mutex_unlock (&hl_m);
    }
  return NULL;
}

static int
handlerlock_mode (int block)
{
  struct sigaction sa;
  memset (&sa, 0, sizeof sa);
  sa.sa_sigaction = hl_handler;
  sa.sa_flags = SA_SIGINFO;
  sigaction (SIGSEGV, &sa, NULL);
  setvbuf (stdout, NULL, _IONBF, 0);
  hl_block = block;
  fr_page = mmap (NULL, 4096, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);
  pthread_attr_t c0;
  pthread_attr_init (&c0);
  pthread_attr_setmwc_np (&c0, 0);
  pthread_t t[3];
  for (int i = 0; i < 3; i++)
    pthread_create (&t[i], &c0, hl_user, NULL);
  int ok = 0;
  const int n = 3000;
  for (int i = 0; i < n; i++)
    {
      ok += ft_load (0x1000 + i) == 42;
      sched_yield ();
    }
  ft_stop = 1;
  for (int i = 0; i < 3; i++)
    pthread_join (t[i], NULL);
  int bad = ok != n || hl_calls != n || hl_queued == 0 || hl_turns == 0
	    || hl_m.owner != NULL || hl_m.waiting != NULL;
  printf ("handler%s: %d of %d faults carried on right; the handler had the"
	  " mutex %d times, %d with a thread queued for it; the others %u"
	  " times\n%s\n", block ? "block" : "lock", ok, n, hl_got, hl_queued,
	  hl_turns, bad ? "FAIL" : "PASS");
  signal (SIGSEGV, SIG_DFL);
  munmap (fr_page, 4096);
  return bad;
}

/* (P89) A fault in a SIGSEGV handler is delivered again, nested, as a
   JVM's error reporter and SafeFetch need.  Each level faults on its own
   address (page + 64 * level + 8); after the nested one has carried on,
   the outer handler's siginfo and context must be as they were.  "nest
   N": levels 1 to N.  Then SafeFetch's way: the inner handler
   siglongjmps back into the outer one.  faultnestmax: 17 levels, one
   more than allowed, must end the program.  */
#include <setjmp.h>
static volatile int fn_depth, fn_want, fn_bad, fn_mode, fn_calls, fn_verbose;
static sigjmp_buf fn_jb;

static int
fn_check (int depth, siginfo_t *si, struct sigcontext *uc, const char *when)
{
  unsigned long base = (unsigned long) fr_page + 64 * (depth - 1);
  if (uc->arm_pc != (unsigned long) fr_ldr_insn
      || (unsigned long) si->si_addr != base + 8 || uc->arm_r1 != base
      || si->si_signo != SIGSEGV)
    {
      if (fn_bad++ < 5)
	printf ("WRONG: level %d %s: pc %lx (want %lx) addr %p (want %lx)"
		" r1 %lx\n", depth, when, uc->arm_pc,
		(unsigned long) fr_ldr_insn, si->si_addr, base + 8,
		uc->arm_r1);
      return 1;
    }
  return 0;
}

static void
fn_handler (int sig, siginfo_t *si, void *ctx)
{
  struct sigcontext *uc = ctx;
  int depth = ++fn_depth;
  fn_calls++;
  (void) sig;
  if (fn_verbose)
    printf ("faultnest: level %d: in the handler (pc %lx, addr %p, sp %lx)\n",
	    depth, uc->arm_pc, si->si_addr, uc->arm_sp);
  fn_check (depth, si, uc, "on entry");
  if (fn_mode == 0)
    {
      if (depth < fn_want)
	{
	  int v = fr_load (fr_page + 64 * depth);
	  if (fn_verbose)
	    printf ("faultnest: level %d: the nested fault carried on, r0 %d\n",
		    depth, v);
	  if (v != 100 + depth + 1 && fn_bad++ < 5)
	    printf ("WRONG: level %d: the nested load gave %d\n", depth, v);
	  fn_check (depth, si, uc, "after the nested fault");
	}
    }
  else if (depth == 1)
    {
      if (sigsetjmp (fn_jb, 1) == 0)
	{
	  fr_load (fr_page + 64);
	  if (fn_bad++ < 5)
	    printf ("WRONG: the inner handler didn't siglongjmp\n");
	}
      fn_check (depth, si, uc, "after siglongjmp");
    }
  else
    {
      fn_depth--;
      siglongjmp (fn_jb, 1);
    }
  uc->arm_r0 = 100 + depth;
  uc->arm_pc += 4;
  fn_depth--;
}

static int
faultnest_mode (int max)
{
  int bad = 0;
  struct sigaction sa;
  memset (&sa, 0, sizeof sa);
  sa.sa_sigaction = fn_handler;
  sa.sa_flags = SA_SIGINFO;
  sigaction (SIGSEGV, &sa, NULL);
  setvbuf (stdout, NULL, _IONBF, 0);
  fr_page = mmap (NULL, 4096, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);
  if (fr_page == MAP_FAILED)
    {
      printf ("WRONG: no page\nFAIL\n");
      return 1;
    }
  /* The first time with a trace, so a failure shows where.  */
  fn_mode = 0, fn_want = 3, fn_verbose = 1;
  {
    int v = fr_load (fr_page);
    printf ("faultnest: traced: 3 levels gave %d (want 101)\n", v);
  }
  fn_verbose = 0;
  if (max)
    {
      /* One level more than UnixLib allows: it must end here.  */
      fn_mode = 0, fn_want = 17;
      printf ("faultnestmax: 17 levels; the program should end now with"
	      " \"recursion of signal SIGSEGV\"\n");
      fflush (stdout);
      fr_load (fr_page);
      printf ("WRONG: carried on after 17 levels (%d handler calls)\nFAIL\n",
	      fn_calls);
      return 1;
    }
  static const int wants[] = { 2, 3, 16 };
  static const int times[] = { 1000, 1000, 100 };
  for (int k = 0; k < 3; k++)
    {
      int ok = 0, calls0 = fn_calls;
      fn_mode = 0, fn_want = wants[k];
      long long t0 = now_ns ();
      for (int i = 0; i < times[k]; i++)
	ok += fr_load (fr_page) == 101 && fn_depth == 0;
      long long t1 = now_ns ();
      printf ("faultnest: %2d levels: %d of %d carried on right, %d handler"
	      " calls (want %d), %lld us each\n", wants[k], ok, times[k],
	      fn_calls - calls0, times[k] * wants[k],
	      (t1 - t0) / times[k] / 1000);
      if (ok != times[k] || fn_calls - calls0 != times[k] * wants[k])
	bad++;
    }
  int ok = 0, calls0 = fn_calls;
  fn_mode = 1;
  for (int i = 0; i < 1000; i++)
    ok += fr_load (fr_page) == 101 && fn_depth == 0;
  printf ("faultnest: siglongjmp from the inner handler: %d of 1000 carried"
	  " on right, %d handler calls (want 2000)\n", ok, fn_calls - calls0);
  if (ok != 1000 || fn_calls - calls0 != 2000)
    bad++;
  /* An ordinary fault afterwards: still one level, nothing left over.  */
  fn_mode = 0, fn_want = 1, calls0 = fn_calls;
  if (fr_load (fr_page) != 101 || fn_calls - calls0 != 1)
    printf ("WRONG: a fault afterwards\n"), bad++;
  printf ("faultnest: %d wrong\n", fn_bad);
  bad += fn_bad != 0;
  munmap (fr_page, 4096);
  signal (SIGSEGV, SIG_DFL);
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}

/* (P90, P91) The OpenJDK port on MWC: uname () on an aux thread (it was
   an undefined instruction there), and the signal core 0 raises for an
   aux thread's fault has that thread's pc and data address (it had core
   0's own interrupted registers).  The faulting threads end; the handler
   runs on core 0 and can't carry on from them, so moving arm_pc there
   must change nothing.  */
#include <sys/utsname.h>
static volatile int wf_sig, wf_calls, wf_code;
static volatile unsigned long wf_pc, wf_addr, wf_r1;
static char wf_machine[65];

static void
wf_handler (int sig, siginfo_t *si, void *ctx)
{
  struct sigcontext *uc = ctx;
  wf_sig = sig, wf_pc = uc->arm_pc, wf_addr = (unsigned long) si->si_addr;
  wf_code = si->si_code, wf_r1 = uc->arm_r1;
  uc->arm_pc += 4;		/* must not carry on anywhere */
  wf_calls++;
}

static void *
wf_uname (void *arg)
{
  struct utsname u;
  (void) arg;
  if (uname (&u) == 0)
    strcpy (wf_machine, u.machine);
  return NULL;
}

static void *
wf_udf (void *arg)
{
  (void) arg;
  fr_udf ();
  return NULL;
}

static void *
wf_load (void *arg)
{
  fr_load (arg);
  return NULL;
}

static int
wf_wait (int calls)
{
  for (int i = 0; i < 300 && wf_calls < calls; i++)
    usleep (10000);
  return wf_calls >= calls;
}

/* startfault (P182, from riscos-ffmpeg): threads on other cores that fault
   on their first instruction, while core 0 waits for each and has nothing
   else to do.  Every one must be reported.  Core 0 used to forget one it
   heard of too early.  The second round has two more threads there, which
   keep MWC's scheduler busy.  */
static sem_t sf_sem;
static volatile int sf_stop;

static void
sf_handler (int sig, siginfo_t *si, void *ctx)
{
  (void) sig, (void) si, (void) ctx;
  wf_calls++;
  sem_post (&sf_sem);
}

static void *
sf_yield (void *arg)
{
  (void) arg;
  while (!sf_stop)
    sched_yield ();
  return NULL;
}

/* endearly (P185, from Multicore).  A core-0 thread watches: 5.0.3.18
   hung, and the desktop with it.  */
static volatile int ee_started, ee_done, ee_step;
static volatile unsigned int ee_last;

static void *
ee_watch (void *arg)
{
  (void) arg;
  for (;;)
    {
      unsigned int t;
      _swix (OS_ReadMonotonicTime, _OUT(0), &t);
      if (ee_done)
	return NULL;
      /* (Signed: ee_last may have moved on since T was read.)  */
      if ((int) (t - ee_last) > 300)
	{
	  char m[80];
	  write (1, m, snprintf (m, sizeof m, "WRONG: stuck for 3 s at step"
				 " %d\nFAIL\n", ee_step));
	  _exit (1);
	}
      sched_yield ();
    }
}

/* ARG microseconds, then a bare OS_Exit (0: spin, to be killed).  */
static void *
ee_end (void *arg)
{
  struct timespec a, b;
  ee_started = 1;
  clock_gettime (CLOCK_MONOTONIC, &a);
  do
    clock_gettime (CLOCK_MONOTONIC, &b);
  while (arg == NULL || (b.tv_sec - a.tv_sec) * 1000000L
	 + (b.tv_nsec - a.tv_nsec) / 1000 < (long) arg);
  register int r0 __asm__ ("r0") = 0;
  register int r1 __asm__ ("r1") = 0;
  register int r2 __asm__ ("r2") = 0;
  __asm__ volatile ("svc 0x11" : : "r" (r0), "r" (r1), "r" (r2) : "memory");
  return (void *) 99;
}

static void *
ee_joiner (void *arg)
{
  void *r = (void *) 99;
  int e = pthread_join (*(pthread_t *) arg, &r);
  return e ? (void *) 98 : r;
}

static void
ee_kill_all (void)
{
  int num = 0;
  _swix (0x39 /* OS_SWINumberFromString */, _IN(1) | _OUT(0), "MWC_Kill",
	 &num);
  _swix (num, _IN(0), 0);
}

static void *
ee_killer (void *arg)
{
  (void) arg;
  while (!ee_started)
    sched_yield ();
  usleep (20000);
  ee_kill_all ();
  return NULL;
}

static int
endearly_mode (void)
{
  int bad = 0;
  if (!mwc)
    {
      printf ("endearly: needs MWC\nPASS\n");
      return 0;
    }
  pthread_attr_t c0;
  pthread_attr_init (&c0);
  pthread_attr_setmwc_np (&c0, 0);
  pthread_t w, t, j, k;
  void *r;
  _swix (OS_ReadMonotonicTime, _OUT(0), &ee_last);
  pthread_create (&w, &c0, ee_watch, NULL);
  static const long us[] = { 1, 5, 20, 5000 };
  for (int where = 0; where < 2; where++)
    for (int i = 0; i < 400; i++)
      {
	ee_step = where * 1000 + i;
	_swix (OS_ReadMonotonicTime, _OUT(0), &ee_last);
	make (&t, ee_end, (void *) us[i & 3]);
	r = (void *) 97;
	if (where == 0)
	  pthread_join (t, &r);
	else
	  {
	    make (&j, ee_joiner, &t);
	    pthread_join (j, &r);
	  }
	if (r != NULL && bad++ < 5)
	  printf ("WRONG: joined from %s: result %p\n",
		  where ? "another core" : "here", r);
      }
  printf ("endearly: 800 threads that ended by themselves joined\n");
  for (int i = 0; i < 50; i++)
    {
      ee_step = 2000 + i;
      _swix (OS_ReadMonotonicTime, _OUT(0), &ee_last);
      ee_started = 0;
      make (&t, ee_end, NULL);
      pthread_create (&k, &c0, ee_killer, NULL);
      r = (void *) 97;
      pthread_join (t, &r);
      pthread_join (k, NULL);
      if (r != PTHREAD_CANCELED && bad++ < 5)
	printf ("WRONG: killed: result %p\n", r);
    }
  printf ("endearly: 50 killed ones joined\n");
  /* The end: the main thread goes first, a detached one ends itself.  */
  ee_step = 3000;
  _swix (OS_ReadMonotonicTime, _OUT(0), &ee_last);
  pthread_attr_t det = aux_attr;
  pthread_attr_setdetachstate (&det, PTHREAD_CREATE_DETACHED);
  pthread_create (&t, &det, ee_end, (void *) 20000L);
  printf ("%s if this program now ends\n", bad ? "FAIL" : "PASS");
  fflush (stdout);
  if (bad)
    _exit (1);
  /* (The watch ends only if it is stuck: detached and cancelled last.)  */
  ee_done = 1;
  pthread_join (w, NULL);
  pthread_exit (NULL);
}

static int
startfault_mode (int n)
{
  int bad = 0;
  if (!mwc)
    {
      printf ("startfault: needs MWC\nPASS\n");
      return 0;
    }
  struct sigaction sa;
  memset (&sa, 0, sizeof sa);
  sa.sa_sigaction = sf_handler;
  sa.sa_flags = SA_SIGINFO;
  sigaction (SIGILL, &sa, NULL);
  sem_init (&sf_sem, 0, 0);
  pthread_attr_t det = aux_attr;
  pthread_attr_setdetachstate (&det, PTHREAD_CREATE_DETACHED);
  for (int round = 0; round < 2; round++)
    {
      pthread_t y[2], t;
      int lost = 0;
      sf_stop = 0;
      for (int i = 0; round && i < 2; i++)
	make (&y[i], sf_yield, NULL);
      wf_calls = 0;
      for (int i = 0; i < n; i++)
	{
	  struct timespec ts;
	  if (pthread_create (&t, &det, (void *(*) (void *)) fr_udf_insn,
			      NULL) != 0)
	    {
	      printf ("WRONG: pthread_create failed at %d\n", i), bad++;
	      break;
	    }
	  clock_gettime (CLOCK_REALTIME, &ts);
	  ts.tv_sec++;
	  while (sem_timedwait (&sf_sem, &ts) != 0)
	    if (errno != EINTR)
	      {
		lost++;
		break;
	      }
	}
      sf_stop = 1;
      for (int i = 0; round && i < 2; i++)
	pthread_join (y[i], NULL);
      printf ("startfault: %s: %d threads faulted as they started, %d never"
	      " reported\n", round ? "workers busy" : "workers idle", n, lost);
      if (lost)
	bad++;
    }
  signal (SIGILL, SIG_DFL);
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}

static int
workerfault_mode (void)
{
  int bad = 0;
  if (!mwc)
    {
      printf ("workerfault: needs MWC\nPASS\n");
      return 0;
    }
  struct utsname u;
  uname (&u);
  pthread_t t;
  make (&t, wf_uname, NULL);
  pthread_join (t, NULL);
  printf ("workerfault: uname machine \"%s\" here, \"%s\" on an aux thread\n",
	  u.machine, wf_machine);
  if (strcmp (u.machine, wf_machine) != 0)
    printf ("WRONG: uname differs on the aux thread\n"), bad++;

  struct sigaction sa;
  memset (&sa, 0, sizeof sa);
  sa.sa_sigaction = wf_handler;
  sa.sa_flags = SA_SIGINFO;
  sigaction (SIGSEGV, &sa, NULL);
  sigaction (SIGILL, &sa, NULL);
  fr_page = mmap (NULL, 4096, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);

  make (&t, wf_udf, NULL);
  if (!wf_wait (1))
    printf ("WRONG: udf on an aux thread: no handler call\n"), bad++;
  else
    {
      printf ("workerfault: udf: signal %d, pc %lx (the udf is %lx), addr %lx,"
	      " code %d\n", wf_sig, wf_pc, (unsigned long) fr_udf_insn,
	      wf_addr, wf_code);
      if (wf_sig != SIGILL || wf_pc != (unsigned long) fr_udf_insn
	  || wf_addr != wf_pc || wf_code != ILL_ILLOPC)
	printf ("WRONG: udf\n"), bad++;
    }
  make (&t, wf_load, fr_page);
  if (!wf_wait (2))
    printf ("WRONG: load on an aux thread: no handler call\n"), bad++;
  else
    {
      printf ("workerfault: PROT_NONE load: signal %d, pc %lx (the ldr is %lx),"
	      " addr %lx (want %lx), code %d\n", wf_sig, wf_pc,
	      (unsigned long) fr_ldr_insn, wf_addr,
	      (unsigned long) fr_page + 8, wf_code);
      if (wf_sig != SIGSEGV || wf_pc != (unsigned long) fr_ldr_insn
	  || wf_addr != (unsigned long) fr_page + 8 || wf_code != SEGV_ACCERR)
	printf ("WRONG: load\n"), bad++;
    }
  /* This core carried on as before, the handler still set.  */
  struct sigaction old;
  sigaction (SIGSEGV, NULL, &old);
  if (old.sa_sigaction != wf_handler)
    printf ("WRONG: the handler was reset\n"), bad++;
  printf ("workerfault: %d handler calls; this core carried on\n", wf_calls);
  munmap (fr_page, 4096);
  signal (SIGSEGV, SIG_DFL);
  signal (SIGILL, SIG_DFL);
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}

/* (P92) MWC 0.45 (level 14): an aux thread's fault is handed to the
   thread, its handler runs there and it carries on.  OpenJDK's test:
   faultresume's loads (a PROT_NONE page, &FFFFFFFC as the JVM's null
   check), udf and a jump into the page, 10,000 each, on an aux thread;
   then faultnest's nesting (3 levels) and siglongjmp out of the inner
   handler, there too.  Needs MWC level 14 (else it says so and
   passes).  */
extern int __ul_mwc_aux_self (void);
static volatile int wr_ok[6], wr_core, wr_n = 10000, wr_one, wr_phase;
#define WR(k) (wr_phase == 0 || wr_phase == (k))

static void *
wr_thread (void *arg)
{
  (void) arg;
  int ok = 0;
  fr_want_pc = (unsigned long) fr_ldr_insn;
  fr_want_addr = (unsigned long) fr_page + 8;
  if (wr_one)
    {
      /* One fault only, for finding where it stops.  */
      wr_ok[0] = fr_load (fr_page);
      wr_core = __ul_mwc_aux_self ();
      return NULL;
    }
  for (int i = 0; WR (1) && i < 10000; i++)
    ok += fr_load (fr_page) == 42;
  wr_ok[0] = ok, ok = 0;
  fr_want_addr = 0xFFFFFFFC;
  for (int i = 0; WR (2) && i < 10000; i++)
    ok += fr_load ((void *) 0xFFFFFFF4) == 42;
  wr_ok[1] = ok, ok = 0;
  fr_want_pc = (unsigned long) fr_udf_insn;
  for (int i = 0; WR (3) && i < 10000; i++)
    ok += fr_udf () == 7;
  wr_ok[2] = ok, ok = 0;
  int (*jump) (void) = (int (*) (void)) fr_page;
  for (int i = 0; WR (4) && i < 10000; i++)
    ok += jump () == 5;
  wr_ok[3] = ok, ok = 0;
  /* faultnest's handler: 3 levels, then siglongjmp.  */
  struct sigaction sa;
  memset (&sa, 0, sizeof sa);
  sa.sa_sigaction = fn_handler;
  sa.sa_flags = SA_SIGINFO;
  sigaction (SIGSEGV, &sa, NULL);
  fn_mode = 0, fn_want = 3;
  for (int i = 0; WR (5) && i < 1000; i++)
    ok += fr_load (fr_page) == 101 && fn_depth == 0;
  wr_ok[4] = ok, ok = 0;
  fn_mode = 1;
  for (int i = 0; WR (6) && i < 1000; i++)
    ok += fr_load (fr_page) == 101 && fn_depth == 0;
  wr_ok[5] = ok;
  wr_core = __ul_mwc_aux_self ();
  return NULL;
}

static int
workerresume_mode (int one)
{
  int bad = 0;
  wr_one = one;
  setvbuf (stdout, NULL, _IONBF, 0);
  const char *opt = getenv ("UnixLib$MWCFaults");
  if (!mwc || __ul_mwc.level < 14 || opt == NULL || strcmp (opt, "1") != 0)
    {
      printf ("workerresume: needs MWC level 14 (this is %u) and"
	      " UnixLib$MWCFaults 1 (%s)\nPASS\n",
	      mwc ? __ul_mwc.level : 0, opt ? opt : "unset");
      return 0;
    }
  struct sigaction sa;
  memset (&sa, 0, sizeof sa);
  sa.sa_sigaction = fr_handler;
  sa.sa_flags = SA_SIGINFO;
  sigaction (SIGSEGV, &sa, NULL);
  sigaction (SIGILL, &sa, NULL);
  fr_page = mmap (NULL, 4096, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);
  pthread_t t;
  if (one)
    printf ("workerresume1: one PROT_NONE load on an aux thread...\n");
  long long t0 = now_ns ();
  make (&t, wr_thread, NULL);
  void *r;
  pthread_join (t, &r);
  long long t1 = now_ns ();
  if (one)
    {
      printf ("workerresume1: the load gave %d (want 42), on an aux thread %s,"
	      " %d handler calls, %d wrong\n%s\n", wr_ok[0],
	      wr_core ? "yes" : "NO", fr_count, fr_bad,
	      wr_ok[0] == 42 && wr_core && fr_count == 1 && !fr_bad
	      ? "PASS" : "FAIL");
      return wr_ok[0] != 42;
    }
  static const char *const what[6] = {
    "PROT_NONE load", "load from &FFFFFFFC", "udf", "jump into the page",
    "3 levels nested (x1000)", "siglongjmp from the inner handler (x1000)" };
  for (int i = 0; i < 6; i++)
    {
      if (!WR (i + 1))
	continue;
      int want = i < 4 ? 10000 : 1000;
      printf ("workerresume: %s: %d of %d carried on right\n", what[i],
	      wr_ok[i], want);
      if (wr_ok[i] != want)
	bad++;
    }
  printf ("workerresume: on an aux thread %s; %d handler calls (faultresume's"
	  " %d, faultnest's %d), %d and %d wrong; %lld ms in all\n",
	  wr_core ? "yes" : "NO", fr_count + fn_calls, fr_count, fn_calls,
	  fr_bad, fn_bad, (t1 - t0) / 1000000);
  if (!wr_core || fr_bad || fn_bad
      || (wr_phase == 0 && (fr_count != 40000 || fn_calls != 5000)))
    bad++;
  munmap (fr_page, 4096);
  signal (SIGSEGV, SIG_DFL);
  signal (SIGILL, SIG_DFL);
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad;
}



/* (P103) malloc on aux threads as Strada's JS uses it: one thread
   mallocs and another frees (a ring between them), and two more churn
   calloc and realloc, checking the contents.  Timed; run with
   UnixLib$LockStats to count the takings of the lock.  */
#define MM_RING 1024
#define MM_N 400000
static void *volatile mm_ring[MM_RING];
static volatile unsigned int mm_put, mm_got;
static volatile int mm_bad;

static void *
mm_producer (void *arg)
{
  (void) arg;
  unsigned int x = 1;
  for (unsigned int i = 0; i < MM_N; i++)
    {
      while (mm_put - __atomic_load_n (&mm_got, __ATOMIC_ACQUIRE) >= MM_RING)
	sched_yield ();
      x = x * 1103515245u + 12345u;
      size_t n = 16 + (x >> 16) % 600;
      unsigned char *b = malloc (n);
      if (b == NULL)
	{
	  mm_bad++;
	  break;
	}
      b[0] = (unsigned char) i;
      b[n - 1] = (unsigned char) n;
      mm_ring[mm_put % MM_RING] = b;
      __atomic_store_n (&mm_put, mm_put + 1, __ATOMIC_RELEASE);
    }
  return NULL;
}

static void *
mm_consumer (void *arg)
{
  (void) arg;
  for (unsigned int i = 0; i < MM_N; i++)
    {
      while (__atomic_load_n (&mm_put, __ATOMIC_ACQUIRE) == mm_got)
	sched_yield ();
      unsigned char *b = mm_ring[mm_got % MM_RING];
      if (b[0] != (unsigned char) i)
	mm_bad++;
      free (b);
      __atomic_store_n (&mm_got, mm_got + 1, __ATOMIC_RELEASE);
    }
  return NULL;
}

static void *
mm_churn (void *arg)
{
  unsigned int x = (unsigned int) arg;
  for (int i = 0; i < 150000; i++)
    {
      x = x * 1103515245u + 12345u;
      size_t n = 8 + (x >> 16) % 900;
      unsigned char *b = calloc (1, n);
      if (b == NULL)
	{
	  mm_bad++;
	  break;
	}
      if (b[0] || b[n / 2] || b[n - 1])
	mm_bad++;
      memset (b, 0x5A, n);
      size_t m = (x & 1) ? n * 2 + 3 : n / 2 + 1;
      unsigned char *c = realloc (b, m);
      if (c == NULL)
	{
	  free (b);
	  mm_bad++;
	  break;
	}
      size_t k = m < n ? m : n;
      if (c[0] != 0x5A || c[k - 1] != 0x5A)
	mm_bad++;
      free (c);
    }
  return NULL;
}

static int
mallocmix_mode (void)
{
  pthread_t t[4];
  long long t0 = now_ns ();
  int ok = make (&t[0], mm_producer, NULL) == 0
	   && make (&t[1], mm_consumer, NULL) == 0
	   && make (&t[2], mm_churn, (void *) 1) == 0
	   && make (&t[3], mm_churn, (void *) 7) == 0;
  for (int i = 0; i < 4; i++)
    pthread_join (t[i], NULL);
  long long t1 = now_ns ();
  printf ("mallocmix: %d blocks passed between threads, 2 x 150000"
	  " calloc/realloc/free; %lld ms; %d wrong\n", MM_N,
	  (t1 - t0) / 1000000, mm_bad);
  CHECK (ok, "threads made");
  CHECK (mm_bad == 0, "contents right (%d wrong)", mm_bad);
  printf ("%d checks, %d wrong\n%s\n", checks, fails, fails ? "FAIL" : "PASS");
  return fails != 0;
}


/* 2026 (P114): the program's cache depth set late, after caches were
   made, takes effect.  mallocmix's threads at the start's depth, then
   with __unixlib_malloc_cache_depth set to 2, then 1 again; the depth
   in use after each, and the time.  */
int __unixlib_malloc_cache_depth;	/* 0: not set (all other modes) */
extern void __ul_tcache_stats (unsigned int *out);

static long long
dl_round (void)
{
  pthread_t t[4];
  long long t0 = now_ns ();
  make (&t[0], mm_producer, NULL);
  make (&t[1], mm_consumer, NULL);
  make (&t[2], mm_churn, (void *) 1);
  make (&t[3], mm_churn, (void *) 7);
  for (int i = 0; i < 4; i++)
    pthread_join (t[i], NULL);
  return (now_ns () - t0) / 1000000;
}

static int
depthlate_mode (void)
{
  unsigned int v[8];
  const char *e = getenv ("UnixLib$MallocCacheDepth");
  long long ms0 = dl_round ();
  __ul_tcache_stats (v);
  unsigned d0 = v[7];
  __unixlib_malloc_cache_depth = 2;
  long long ms1 = dl_round ();
  __ul_tcache_stats (v);
  unsigned d1 = v[7];
  __unixlib_malloc_cache_depth = 1;
  long long ms2 = dl_round ();
  __ul_tcache_stats (v);
  unsigned d2 = v[7];
  printf ("depthlate (UnixLib$MallocCacheDepth %s): depth %u (%lld ms),"
	  " set 2: %u (%lld ms), set 1: %u (%lld ms); %d wrong\n",
	  e ? e : "unset", d0, ms0, d1, ms1, d2, ms2, mm_bad);
  CHECK (mm_bad == 0, "contents right");
  if (e && *e >= '1' && *e <= '8')
    CHECK (d0 == (unsigned) (*e - '0') && d1 == d0 && d2 == d0,
	   "the variable wins (%u %u %u)", d0, d1, d2);
  else
    CHECK (d0 == 1 && d1 == 2 && d2 == 1, "depth followed (%u %u %u)",
	   d0, d1, d2);
  printf ("%d checks, %d wrong\n%s\n", checks, fails, fails ? "FAIL" : "PASS");
  return fails != 0;
}

/* (P104) After a fault handled by moving the pc (P87's resume), the
   thread may block: OpenJDK's StackOverflowError waited for the VM
   thread and UnixLib aborted ("pthread_yield called with context
   switching disabled") when threads had been on other cores.  Each
   round: a jump into a PROT_NONE page, the handler sends it back to the
   caller, which then waits for another thread (a join, a timed
   condition wait, a sleep).  */
static void *rb_page;
static volatile int rb_faults, rb_bad;

static void
rb_handler (int sig, siginfo_t *si, void *ctx)
{
  struct sigcontext *uc = ctx;
  (void) si;
  rb_faults++;
  if (sig != SIGSEGV || uc->arm_pc != (unsigned long) rb_page)
    {
      rb_bad++;
      signal (SIGSEGV, SIG_DFL);
      return;
    }
  uc->arm_r0 = 5;
  uc->arm_pc = uc->arm_lr;
}

static void *
rb_short (void *arg)
{
  usleep ((unsigned) arg);
  return arg;
}

static int
resumeblock_mode (void)
{
  rb_page = mmap (NULL, 4096, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);
  CHECK (rb_page != MAP_FAILED, "PROT_NONE page");
  struct sigaction sa;
  memset (&sa, 0, sizeof (sa));
  sa.sa_sigaction = rb_handler;
  sa.sa_flags = SA_SIGINFO;
  sigaction (SIGSEGV, &sa, NULL);
  /* Threads on other cores first, when MWC is there (the case that
     failed); then core-0 threads for the waits.  */
  if (mwc)
    {
      pthread_t a;
      CHECK (make (&a, rb_short, (void *) 1000) == 0
	     && pthread_join (a, NULL) == 0, "an aux thread first");
    }
  pthread_attr_t c0;
  pthread_attr_init (&c0);
  pthread_attr_setmwc_np (&c0, 0);
  pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
  pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
  int ok = 0;
  for (int i = 0; i < 50; i++)
    {
      int r = ((int (*) (void)) rb_page) ();
      if (r != 5)
	{
	  rb_bad++;
	  continue;
	}
      /* Now block in three ways.  */
      pthread_t t;
      void *res = NULL;
      int good = pthread_create (&t, (i & 1) ? &c0 : &aux_attr, rb_short,
				 (void *) 2000) == 0
		 && pthread_join (t, &res) == 0 && res == (void *) 2000;
      struct timespec ts;
      clock_gettime (CLOCK_REALTIME, &ts);
      ts.tv_nsec += 3000000;
      if (ts.tv_nsec >= 1000000000)
	ts.tv_sec++, ts.tv_nsec -= 1000000000;
      pthread_mutex_lock (&m);
      int w = pthread_cond_timedwait (&cv, &m, &ts);
      pthread_mutex_unlock (&m);
      good = good && w == ETIMEDOUT;
      usleep (1000);
      sched_yield ();
      if (good)
	ok++;
    }
  signal (SIGSEGV, SIG_DFL);
  printf ("resumeblock: %d faults, %d rounds blocked fine after the resume,"
	  " %d wrong\n", rb_faults, ok, rb_bad);
  CHECK (rb_faults == 50 && ok == 50 && rb_bad == 0, "50 rounds");
  printf ("%d checks, %d wrong\n%s\n", checks, fails, fails ? "FAIL" : "PASS");
  return fails != 0;
}

/* (P105) Memory given back after a program ends badly: "freemem" prints
   the free pool; "abortmem" maps 64 MB (UnixLib's area), uses an aux
   thread, then aborts as a fatal pthread error does.  */
static int
freemem_mode (void)
{
  int free_bytes = 0;
  _swix (OS_ReadDynamicArea, _IN (0) | _OUT (1), 6, &free_bytes);
  printf ("freemem: %d KB free\n", free_bytes / 1024);
  return 0;
}

static int
abortmem_mode (void)
{
  freemem_mode ();
  char *p = mmap (NULL, 64 << 20, PROT_READ | PROT_WRITE,
		  MAP_PRIVATE | MAP_ANON, -1, 0);
  if (p != MAP_FAILED)
    memset (p, 1, 64 << 20);
  printf ("abortmem: 64 MB mapped %s\n", p != MAP_FAILED ? "yes" : "NO");
  if (mwc)
    {
      pthread_t a;
      make (&a, rb_short, (void *) 1000);
      pthread_join (a, NULL);
    }
  freemem_mode ();
  fflush (stdout);
  abort ();
}


#include <sys/ioctl.h>
/* For OpenJDK: does a vfork child's write to a pipe it shares with the
   parent reach the parent?  (Java's fail pipe: errno, then _exit.)  */
static int
vforkpipe_mode (void)
{
  const char *only = getenv ("ULRound");
  for (int round = 0; round < 3; round++)
    {
      if (only && atoi (only) != round)
	continue;
      int fd[2];
      CHECK (pipe (fd) == 0, "pipe");
      pid_t pid = vfork ();
      if (pid == 0)
	{
	  if (round == 1)
	    close (fd[0]);	/* as Java's child does */
	  if (round == 2)
	    dup2 (fd[1], 5);	/* and a dup2 */
	  int e = 2 + round;
	  write (fd[1], &e, sizeof (e));
	  _exit (127);
	}
      int st = -1;
      waitpid (pid, &st, 0);
      close (fd[1]);
      int got = -1, avail = -1;
      ioctl (fd[0], FIONREAD, &avail);
      ssize_t n = read (fd[0], &got, sizeof (got));
      printf ("vforkpipe %d: child status %d, FIONREAD %d, read %d, value %d\n",
	      round, st, avail, (int) n, got);
      CHECK (WIFEXITED (st) && WEXITSTATUS (st) == 127, "exit 127");
      CHECK (n == sizeof (got) && got == 2 + round, "the child's write arrived");
      close (fd[0]);
    }
  printf ("%d checks, %d wrong\n%s\n", checks, fails, fails ? "FAIL" : "PASS");
  return fails != 0;
}


/* (P106) Areas left at exit (Strada, 11 Dec: ~1 GB of "MiniBrowser
   Heap*" and "mmap*" areas after it quit).  "areas" lists the dynamic
   areas whose names start with this program's name; "areaexit" makes
   some (heap and mmap areas, with aux threads using them) and ends as
   ULExitHow says: 0 return from main, 1 exit () on an aux thread, 2
   _exit () on an aux thread, 3 main thread pthread_exit () then exit ()
   on an aux thread, 4 abort () on an aux thread.  */
static int
areas_mode (void)
{
  int area = -1, n = 0;
  unsigned total = 0;
  while (_swix (OS_DynamicArea, _INR (0, 1) | _OUT (1), 3, area, &area)
	 == NULL && area != -1)
    {
      int size = 0;
      const char *name = NULL;
      if (_swix (OS_DynamicArea, _INR (0, 1) | _OUT (2) | _OUT (8), 2, area,
		 &size, &name) != NULL || name == NULL)
	continue;
      if (strncasecmp (name, "mwcrun", 6) == 0
	  || strncmp (name, "UnixLib mmap", 12) == 0)
	{
	  printf ("areas: %d %s, %d KB\n", area, name, size / 1024);
	  n++;
	  total += size;
	}
    }
  printf ("areas: %d of this program's areas, %u KB\n", n, total / 1024);
  return n;
}

extern int __unixlib_mmap_stacks;
static volatile int ae_how;
static void *
ae_worker (void *arg)
{
  (void) arg;
  /* Use the heap and mmap from this thread too.  */
  for (int i = 0; i < 200; i++)
    {
      void *p = malloc (40000 + i * 100);
      if (p)
	memset (p, 1, 1000);
    }
  void *m = mmap (NULL, 8 << 20, PROT_READ | PROT_WRITE,
		  MAP_PRIVATE | MAP_ANON, -1, 0);
  if (m != MAP_FAILED)
    memset (m, 2, 4096);
  usleep (50000);
  fflush (stdout);
  switch (ae_how)
    {
    case 1: case 3: exit (0);
    case 2: _exit (0);
    case 4: abort ();
    }
  return NULL;
}

static int
areaexit_mode (void)
{
  const char *h = getenv ("ULExitHow");
  ae_how = h ? atoi (h) : 0;
  /* Big blocks (heap growth) and two mmaps.  */
  for (int i = 0; i < 40; i++)
    {
      void *p = malloc (1 << 20);
      if (p)
	memset (p, 3, 4096);
    }
  void *m = mmap (NULL, 48 << 20, PROT_READ | PROT_WRITE,
		  MAP_PRIVATE | MAP_ANON, -1, 0);
  if (m != MAP_FAILED)
    memset (m, 4, 4096);
  areas_mode ();
  if (getenv ("ULOwnStacks"))
    __unixlib_mmap_stacks = 1;
  pthread_t t[3];
  int made[3], nmade = 0;
  for (int i = 0; i < 3; i++)
    {
      made[i] = make (&t[i], ae_worker, NULL);
      nmade += made[i] == 0;
    }
  printf ("areaexit: %d of 3 aux threads made (%d %d %d); ending by way %d\n",
	  nmade, made[0], made[1], made[2], ae_how);
  fflush (stdout);
  if (ae_how == 3)
    pthread_exit (NULL);
  for (int i = 0; i < 3; i++)
    if (made[i] == 0)
      pthread_join (t[i], NULL);
  return 0;
}


/* For OpenJDK (11 Dec): threads asked for MWC, with their stacks in
   UnixLib's mmap area (__unixlib_mmap_stacks), HotSpot's attribute
   (320 KB, guard 0, setmwc_np 1): do they run on another core?  */
static int
ownaux_mode (void)
{
  extern int __unixlib_mmap_stacks;
  for (int own = 0; own < 2; own++)
    {
      __unixlib_mmap_stacks = own;
      pthread_attr_t a;
      pthread_attr_init (&a);
      pthread_attr_setstacksize (&a, 320 * 1024);
      pthread_attr_setguardsize (&a, 0);
      pthread_attr_setmwc_np (&a, 1);
      int on_aux = 0, made = 0;
      for (int i = 0; i < 4; i++)
	{
	  pthread_t t;
	  void *r = NULL;
	  if (pthread_create (&t, &a, whoami, NULL) == 0)
	    {
	      made++;
	      pthread_join (t, &r);
	      if (r == (void *) 1)
		on_aux++;
	    }
	}
      pthread_attr_destroy (&a);
      printf ("ownaux: stacks in the mmap area %d: %d made, %d on another core\n",
	      own, made, on_aux);
      if (mwc)
	CHECK (made == 4 && on_aux == 4, "own %d: 4 on another core", own);
    }
  printf ("%d checks, %d wrong\n%s\n", checks, fails, fails ? "FAIL" : "PASS");
  return fails != 0;
}


/* (P108) free (NULL) on an aux thread: no lock.  (P109) getauxval.  */
#include <sys/auxv.h>
static volatile long long fn_ns;
static unsigned long aux_hw_on_aux;

static void *
fn_worker (void *arg)
{
  (void) arg;
  long long t0 = now_ns ();
  void *volatile np = NULL;	/* (or the compiler drops the calls) */
  for (int i = 0; i < 1000000; i++)
    free (np);
  fn_ns = now_ns () - t0;
  aux_hw_on_aux = getauxval (AT_HWCAP);
  return NULL;
}

static int
freenull_mode (void)
{
  unsigned long hw = getauxval (AT_HWCAP);
  const char *plat = (const char *) getauxval (AT_PLATFORM);
  errno = 0;
  unsigned long none = getauxval (9999);
  int e = errno;
  printf ("auxv: HWCAP &%lX (NEON %d, VFP %d, VFPv3 %d, VFPv4 %d, D32 %d,"
	  " TLS %d), platform %s, page %lu, unknown %lu errno %d\n", hw,
	  !!(hw & HWCAP_ARM_NEON), !!(hw & HWCAP_ARM_VFP),
	  !!(hw & HWCAP_ARM_VFPv3), !!(hw & HWCAP_ARM_VFPv4),
	  !!(hw & HWCAP_ARM_VFPD32), !!(hw & HWCAP_ARM_TLS),
	  plat ? plat : "(null)", getauxval (AT_PAGESZ), none, e);
  CHECK (hw & HWCAP_ARM_VFP, "VFP");
  CHECK (plat != NULL && plat[0] == 'v', "platform");
  CHECK (none == 0 && e == ENOENT, "unknown type: 0, ENOENT");
  CHECK (getauxval (AT_PAGESZ) == 4096, "page size");
  pthread_t t;
  CHECK (make (&t, fn_worker, NULL) == 0 && pthread_join (t, NULL) == 0,
	 "aux thread");
  printf ("freenull: 1,000,000 free (NULL) on %s in %lld us; HWCAP there &%lX\n",
	  mwc ? "an aux thread" : "a thread", fn_ns / 1000, aux_hw_on_aux);
  CHECK (aux_hw_on_aux == hw, "same HWCAP on the aux thread");
  printf ("%d checks, %d wrong\n%s\n", checks, fails, fails ? "FAIL" : "PASS");
  return fails != 0;
}

/* ---- P98-P101 (rc62) ------------------------------------------------ */
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/mman.h>

/* (P98) vfork, posix_spawn, execve and system on an aux thread: refused
   (ENOSYS), nothing run.  */
static int wf_res[5];

static void *
worker_forks (void *arg)
{
  (void) arg;
  wf_res[0] = __ul_mwc_aux_self ();
  char *argv[] = { (char *) sp_self, (char *) "spawnchild", NULL };
  pid_t pid = 0;
  int r = posix_spawn (&pid, sp_self, NULL, NULL, argv, NULL);
  wf_res[1] = r;
  errno = 0;
  r = execve (sp_self, argv, environ);
  wf_res[2] = r == -1 ? errno : 0;
  errno = 0;
  pid = vfork ();
  if (pid == 0)
    _exit (99);			/* (not reached if refused) */
  wf_res[3] = pid == -1 ? errno : 0;
  wf_res[4] = system ("Echo WRONG: system ran on an aux thread");
  return NULL;
}

static int
workerfork_mode (void)
{
  if (!mwc)
    {
      printf ("workerfork: needs MWC\nSKIP\n");
      return 0;
    }
  pthread_t t;
  CHECK (make (&t, worker_forks, NULL) == 0 && pthread_join (t, NULL) == 0,
	 "aux thread made and joined");
  printf ("workerfork: aux %d; posix_spawn %d, execve errno %d, vfork errno %d,"
	  " system %d\n", wf_res[0], wf_res[1], wf_res[2], wf_res[3], wf_res[4]);
  CHECK (wf_res[0] == 1, "ran on an aux thread");
  CHECK (wf_res[1] == ENOSYS, "posix_spawn: ENOSYS");
  CHECK (wf_res[2] == ENOSYS, "execve: ENOSYS");
  CHECK (wf_res[3] == ENOSYS, "vfork: ENOSYS");
  CHECK (wf_res[4] == -1, "system: -1");
  /* Still fine from this core.  */
  pid_t pid;
  char *argv[] = { (char *) sp_self, (char *) "spawnchild", NULL };
  int r = posix_spawn (&pid, sp_self, NULL, NULL, argv, NULL);
  int st = -1;
  if (r == 0)
    waitpid (pid, &st, 0);
  CHECK (r == 0 && WIFEXITED (st) && WEXITSTATUS (st) == 42,
	 "posix_spawn from core 0 afterwards: %d, status %d", r, st);
  printf ("%d checks, %d wrong\n%s\n", checks, fails, fails ? "FAIL" : "PASS");
  return fails != 0;
}

/* (P99) FIONREAD on a pipe.  */
static int
fionread_mode (void)
{
  int fd[2], n = -1;
  CHECK (pipe (fd) == 0, "pipe");
  CHECK (ioctl (fd[0], FIONREAD, &n) == 0 && n == 0, "empty: %d", n);
  CHECK (write (fd[1], "hello", 5) == 5, "write 5");
  CHECK (ioctl (fd[0], FIONREAD, &n) == 0 && n == 5, "after write: %d", n);
  char b[8];
  CHECK (read (fd[0], b, 2) == 2, "read 2");
  CHECK (ioctl (fd[0], FIONREAD, &n) == 0 && n == 3, "after read: %d", n);
  CHECK (write (fd[1], "abcdefg", 7) == 7, "write 7");
  CHECK (ioctl (fd[0], FIONREAD, &n) == 0 && n == 10, "after 2nd write: %d", n);
  CHECK (read (fd[0], b, 8) == 8, "read 8");
  CHECK (ioctl (fd[0], FIONREAD, &n) == 0 && n == 2, "left: %d", n);
  errno = 0;
  CHECK (lseek (fd[0], 0, SEEK_CUR) == -1 && errno == ESPIPE,
	 "lseek on a pipe: ESPIPE");
  close (fd[0]);
  close (fd[1]);
  printf ("fionread: %d checks, %d wrong\n%s\n", checks, fails,
	  fails ? "FAIL" : "PASS");
  return fails != 0;
}

/* (P101) if_nameindex, if_nametoindex, if_indextoname.  */
static int
ifindex_mode (void)
{
  struct if_nameindex *ix = if_nameindex ();
  CHECK (ix != NULL, "if_nameindex");
  int n = 0;
  for (struct if_nameindex *i = ix; i && i->if_index; i++, n++)
    {
      char name[IF_NAMESIZE];
      unsigned k = if_nametoindex (i->if_name);
      char *back = if_indextoname (i->if_index, name);
      printf ("ifindex: %u %s (nametoindex %u, indextoname %s)\n",
	      i->if_index, i->if_name, k, back ? back : "NULL");
      CHECK (k == i->if_index, "%s: nametoindex", i->if_name);
      CHECK (back && strcmp (back, i->if_name) == 0, "%u: indextoname",
	     i->if_index);
    }
  if_freenameindex (ix);
  CHECK (n >= 1, "%d interfaces", n);
  errno = 0;
  CHECK (if_nametoindex ("nosuch9") == 0, "unknown name: 0");
  char name[IF_NAMESIZE];
  CHECK (if_indextoname (999, name) == NULL && errno == ENXIO,
	 "unknown index: ENXIO");
  printf ("ifindex: %d checks, %d wrong\n%s\n", checks, fails,
	  fails ? "FAIL" : "PASS");
  return fails != 0;
}

/* (P100) Thread stacks in UnixLib's mmap area, and HotSpot's guard
   zones: getattr reports the stack the thread is on, MAP_FIXED over its
   lowest pages and mprotect work, and (on this core) running into a
   PROT_NONE zone gives SIGSEGV at that address, handled and left with
   siglongjmp, 100 times; then the thread ends and its stack goes back.  */
int __unixlib_mmap_stacks;

#define GZ 0x3000		/* HotSpot's red + yellow pages on ARM32 */

struct gst
{
  int core;			/* run into the zone (core 0 only) */
  size_t want_guard;
  int ok_attr, ok_sp, ok_fixed, ok_prot, overflows, ok_unprot;
  size_t guard, size;
  char *bottom;
};

static sigjmp_buf gs_jmp;
static char *volatile gs_zone;
static volatile int gs_hits, gs_bad;

static void
gs_handler (int sig, siginfo_t *si, void *uc)
{
  (void) sig; (void) uc;
  char *a = (char *) si->si_addr;
  if (gs_zone && a >= gs_zone && a < gs_zone + GZ)
    {
      gs_hits++;
      mprotect (gs_zone, GZ, PROT_READ | PROT_WRITE);
      siglongjmp (gs_jmp, 1);
    }
  gs_bad++;
  signal (SIGSEGV, SIG_DFL);
}

static int
gs_recurse (int depth)
{
  volatile char frame[1024];
  frame[0] = (char) depth;
  frame[1023] = (char) depth;
  return gs_recurse (depth + 1) + frame[0] + frame[1023];
}

static void *
guard_thread (void *arg)
{
  struct gst *g = arg;
  pthread_attr_t a;
  void *addr;
  size_t size, guard;
  char here;
  if (pthread_getattr_np (pthread_self (), &a) == 0
      && pthread_attr_getstack (&a, &addr, &size) == 0
      && pthread_attr_getguardsize (&a, &guard) == 0)
    {
      g->ok_attr = 1;
      g->guard = guard;
      g->size = size;
      char *bottom = (char *) addr + guard;
      g->bottom = bottom;
      g->ok_sp = &here > bottom && &here < (char *) addr + size;
      if (guard != g->want_guard)
	g->ok_attr = 0;
      /* HotSpot: commit, then protect, the zone above the guard.  */
      void *m = mmap (bottom, GZ, PROT_READ | PROT_WRITE,
		      MAP_PRIVATE | MAP_FIXED | MAP_ANONYMOUS, -1, 0);
      g->ok_fixed = m == bottom;
      g->ok_prot = mprotect (bottom, GZ, PROT_NONE) == 0;
      if (g->core && g->ok_fixed && g->ok_prot)
	{
	  gs_zone = bottom;
	  for (int i = 0; i < 100; i++)
	    {
	      if (sigsetjmp (gs_jmp, 1) == 0)
		gs_recurse (0);
	      g->overflows++;
	      if (mprotect (bottom, GZ, PROT_NONE) != 0)
		break;
	    }
	  gs_zone = NULL;
	}
      g->ok_unprot = mprotect (bottom, GZ, PROT_READ | PROT_WRITE) == 0;
      pthread_attr_destroy (&a);
    }
  return NULL;
}

static int
guard_one (const char *what, int aux, size_t want_guard, int set_guard,
	   int core)
{
  struct gst g;
  memset (&g, 0, sizeof (g));
  g.core = core;
  g.want_guard = want_guard;
  pthread_attr_t a;
  pthread_attr_init (&a);
  pthread_attr_setmwc_np (&a, aux);
  pthread_attr_setstacksize (&a, 320 * 1024);
  if (set_guard)
    pthread_attr_setguardsize (&a, want_guard);
  pthread_t t;
  int r = pthread_create (&t, set_guard ? &a : (aux ? &aux_attr : NULL),
			  guard_thread, &g);
  if (r == 0)
    pthread_join (t, NULL);
  pthread_attr_destroy (&a);
  printf ("guard: %s: create %d; attr %d (guard %u, size %u), sp in range %d,"
	  " MAP_FIXED %d, PROT_NONE %d, overflows %d, RW again %d\n",
	  what, r, g.ok_attr, (unsigned) g.guard, (unsigned) g.size, g.ok_sp,
	  g.ok_fixed, g.ok_prot, g.overflows, g.ok_unprot);
  if (want_guard != (size_t) -1)
    CHECK (r == 0 && g.ok_attr && g.ok_sp && g.ok_fixed && g.ok_prot
	   && g.ok_unprot, "%s", what);
  if (core)
    CHECK (g.overflows == 100, "%s: 100 overflows (%d)", what, g.overflows);
  return 0;
}

static int
guard_mode (void)
{
  struct sigaction sa;
  memset (&sa, 0, sizeof (sa));
  sa.sa_sigaction = gs_handler;
  sa.sa_flags = SA_SIGINFO;
  sigemptyset (&sa.sa_mask);
  sigaction (SIGSEGV, &sa, NULL);

  __unixlib_mmap_stacks = 1;
  guard_one ("core 0, guard 0", 0, 0, 1, 1);
  guard_one ("core 0, guard 4096", 0, 4096, 1, 1);
  if (mwc)
    {
      /* (No fault on a worker: that needs UnixLib$MWCFaults, level 14.)  */
      guard_one ("aux, guard 0", 1, 0, 1, 0);
      guard_one ("aux, default attr", 1, 0, 0, 0);
    }
  /* Stacks given back: 200 more threads come and go.  */
  int made = 0;
  for (int i = 0; i < 200; i++)
    {
      struct gst g;
      memset (&g, 0, sizeof (g));
      pthread_attr_t a;
      pthread_attr_init (&a);
      pthread_attr_setmwc_np (&a, mwc && (i & 1));
      pthread_attr_setstacksize (&a, 320 * 1024);
      pthread_attr_setguardsize (&a, 0);
      pthread_t t;
      if (pthread_create (&t, &a, guard_thread, &g) == 0
	  && pthread_join (t, NULL) == 0 && g.ok_fixed && g.ok_prot)
	made++;
      pthread_attr_destroy (&a);
    }
  printf ("guard: 200 threads with zones: %d fine\n", made);
  CHECK (made == 200, "200 threads (%d)", made);
  __unixlib_mmap_stacks = 0;
  /* (Shown only: MAP_FIXED fails on an ARMEABISupport stack.)  */
  guard_one ("ordinary stack (not asked)", 0, (size_t) -1, 0, 0);
  signal (SIGSEGV, SIG_DFL);
  CHECK (gs_bad == 0, "no stray SIGSEGV (%d)", gs_bad);
  printf ("guard: %d checks, %d wrong\n%s\n", checks, fails,
	  fails ? "FAIL" : "PASS");
  return fails != 0;
}

int
main (int argc, char **argv)
{
  const char *mode = argc > 1 ? argv[1] : "";
  sp_self = argv[0];
  if (strcmp (mode, "spawnchild") == 0)
    return spawnchild_mode ();
  if (mode[0] >= '0' && mode[0] <= '9')
    last_stage = atoi (mode);
  setvbuf (stdout, NULL, _IOLBF, 0);

  mwc = __ul_mwc_detect ("MWC_Info");
  printf ("MWC %s", mwc ? "present" : "not present: every thread runs on this core");
  if (mwc)
    printf (": version %u, %u worker cores, counter %u Hz, chunk &%X, level %u",
	    __ul_mwc.version, __ul_mwc.workers, __ul_mwc.freq, __ul_mwc.chunk, __ul_mwc.level);
  printf ("\n");

  pthread_attr_init (&aux_attr);
  pthread_attr_setmwc_np (&aux_attr, 1);
  pthread_attr_setstacksize (&aux_attr, 256 * 1024);

  pthread_t t[8];
  void *r;

  if (strcmp (mode, "mstats") == 0)
    return mstats_mode ();
  if (strcmp (mode, "mapcache") == 0)
    return mapcache_mode ();
  if (strcmp (mode, "mapahead") == 0)
    return mapahead_mode ();
  if (strcmp (mode, "mapexec") == 0)
    return mapexec_mode ();
  if (strcmp (mode, "bigmap") == 0)
    return bigmap_mode ();
  if (strcmp (mode, "preadmix") == 0)
    return preadmix_mode ();
  if (strcmp (mode, "lseekread") == 0)
    return lseekread_mode ();
  if (strcmp (mode, "regcheck") == 0)
    return regcheck_mode (argc > 2 ? atoi (argv[2]) : 20);
  if (strcmp (mode, "ctxcorrupt") == 0)
    return ctxcorrupt_mode ();
  if (strcmp (mode, "cbcorrupt") == 0)
    return cbcorrupt_mode ();
  if (strcmp (mode, "regcheckwimp") == 0)
    {
      rc_wimp = 1;
      return regcheck_mode (argc > 2 ? atoi (argv[2]) : 20);
    }
  if (strcmp (mode, "core0fromaux") == 0)
    return core0fromaux_mode ();
  if (strcmp (mode, "closedown") == 0)
    return closedown_mode ();
  if (strcmp (mode, "pmpmt") == 0)
    return pmpmt_mode ();
  if (strcmp (mode, "eprintf") == 0)
    return eprintf_mode ();
  if (strcmp (mode, "trimrace") == 0)
    return trimrace_mode (argc, argv);
  if (strcmp (mode, "fatalmap") == 0)
    return fatalmap_mode ();
  if (strcmp (mode, "prio") == 0)
    return prio_mode ();
  if (strcmp (mode, "cbgap") == 0)
    {
      if (argc > 3)
	{
	  cg_how = strcmp (argv[3], "counter") == 0 ? 1
		   : strcmp (argv[3], "swi") == 0 ? 2
		   : strcmp (argv[3], "clock") == 0 ? 3 : 0;
	  return cbgap_plain (atoi (argv[2]));
	}
      return cbgap_mode (argc > 2 ? atoi (argv[2]) : 0);
    }
  if (strcmp (mode, "tickersolo") == 0)
    return tickersolo_mode ();
  if (strcmp (mode, "pmprace") == 0)
    return pmprace_mode ();
  if (strcmp (mode, "popenfork") == 0)
    return popenfork_mode ();
  if (strcmp (mode, "popenfail") == 0)
    return popenfail_mode ();
  if (strcmp (mode, "workerfork") == 0)
    return workerfork_mode ();
  if (strcmp (mode, "workerfork0") == 0)
    {
      /* (The aux thread's part only.)  */
      pthread_t t;
      make (&t, worker_forks, NULL);
      pthread_join (t, NULL);
      printf ("workerfork0: aux %d; posix_spawn %d, execve %d, vfork %d,"
	      " system %d\n", wf_res[0], wf_res[1], wf_res[2], wf_res[3],
	      wf_res[4]);
      return 0;
    }
  if (strcmp (mode, "spawnplain") == 0)
    {
      /* (A spawn with no file actions only.)  */
      pid_t pid;
      int st = -1;
      char *argv[] = { (char *) sp_self, (char *) "spawnchild", NULL };
      int r = posix_spawn (&pid, sp_self, NULL, NULL, argv, NULL);
      if (r == 0)
	waitpid (pid, &st, 0);
      printf ("spawnplain: %d, status %d\n", r, st);
      return 0;
    }
  if (strcmp (mode, "fionread") == 0)
    return fionread_mode ();
  if (strcmp (mode, "ifindex") == 0)
    return ifindex_mode ();
  if (strcmp (mode, "guard") == 0)
    return guard_mode ();
  if (strcmp (mode, "mallocmix") == 0)
    return mallocmix_mode ();
  if (strcmp (mode, "depthlate") == 0)
    return depthlate_mode ();
  if (strcmp (mode, "freenull") == 0)
    return freenull_mode ();
  if (strcmp (mode, "ownaux") == 0)
    return ownaux_mode ();
  if (strcmp (mode, "areas") == 0)
    return areas_mode () ? 1 : 0;
  if (strcmp (mode, "areaexit") == 0)
    return areaexit_mode ();
  if (strcmp (mode, "vforkpipe") == 0)
    return vforkpipe_mode ();
  if (strcmp (mode, "resumeblock") == 0)
    return resumeblock_mode ();
  if (strcmp (mode, "freemem") == 0)
    return freemem_mode ();
  if (strcmp (mode, "abortmem") == 0)
    return abortmem_mode ();
  if (strcmp (mode, "popenfail2") == 0)
    return popenfail2_mode ();
  if (strcmp (mode, "cputime") == 0)
    return cputime_mode ();
  if (strcmp (mode, "sfixdir") == 0)
    return sfixdir_mode ();
  if (strcmp (mode, "todfine") == 0)
    return todfine_mode ();
  if (strcmp (mode, "faultresume") == 0)
    return faultresume_mode ();
  if (strcmp (mode, "faultthreads") == 0)
    return faultthreads_mode (0, 0);
  if (strcmp (mode, "lockfair") == 0)
    {
      if (argc > 2 && atoi (argv[2]) > 0 && atoi (argv[2]) <= 60)
	lf_ns = atoi (argv[2]) * 1000000000LL;
      return lockfair_mode ();
    }
  if (strcmp (mode, "handlerlock") == 0)
    return handlerlock_mode (0);
  if (strcmp (mode, "handlerblock") == 0)
    return handlerlock_mode (1);
  if (strcmp (mode, "faultone") == 0)
    return faultthreads_mode (0, 1);
  if (strcmp (mode, "faultthreadsmwc") == 0)
    return faultthreads_mode (1, 0);
  if (strcmp (mode, "faultnest") == 0)
    return faultnest_mode (0);
  if (strcmp (mode, "faultnestmax") == 0)
    return faultnest_mode (1);
  if (strcmp (mode, "cbguard") == 0)
    return cbguard_mode ();
  if (strcmp (mode, "endearly") == 0)
    return endearly_mode ();
  if (strcmp (mode, "startfault") == 0)
    return startfault_mode (argc > 2 ? atoi (argv[2]) : 300);
  if (strcmp (mode, "workerfault") == 0)
    return workerfault_mode ();
  if (strcmp (mode, "statvfs") == 0)
    return statvfs_mode ();
  if (strcmp (mode, "spawn") == 0)
    return spawn_mode ();
  if (strcmp (mode, "ifaddrs") == 0)
    return ifaddrs_mode ();
  if (strcmp (mode, "workerresume") == 0)
    return workerresume_mode (0);
  if (strcmp (mode, "workerresume1") == 0)
    return workerresume_mode (1);
  if (strncmp (mode, "workerresume", 12) == 0 && mode[12] == '-')
    {
      /* workerresume-N: phase N (1-6) only.  */
      wr_phase = atoi (mode + 13);
      return workerresume_mode (0);
    }
  if (strcmp (mode, "hiddensfx") == 0)
    return hiddensfx_mode ();
  if (strcmp (mode, "closename") == 0 && argc > 2)
    return closename_mode (argv[2]);
  if (strcmp (mode, "profile") == 0 || strcmp (mode, "profcheck") == 0)
    return profile_mode (argc, argv);
  if (strcmp (mode, "auxabort") == 0 || strcmp (mode, "auxfault") == 0
      || strcmp (mode, "auxtrap") == 0)
    {
      make (&t[0], abort_worker,
	    (void *) (long) (mode[3] == 'f' ? 1 : mode[3] == 't' ? 2 : 0));
      pthread_join (t[0], NULL);
      printf ("WRONG: joined\n");
      return 1;
    }
  if (strcmp (mode, "lines") == 0)
    return lines_mode ();
  if (strcmp (mode, "walltime") == 0)
    return walltime_mode ();
  if (strcmp (mode, "nestwait") == 0)
    return nestwait_mode ();
  if (strcmp (mode, "selwait") == 0)
    return selwait_mode ();
  if (strcmp (mode, "bursts") == 0)
    return bursts_mode ();
  if (strcmp (mode, "tcache") == 0)
    return tcache_mode (0);
  if (strcmp (mode, "tcache0") == 0)
    return tcache_mode (1);
  if (strcmp (mode, "mallocs0") == 0)
    return mallocs0_mode ();
  if (strcmp (mode, "spinlock") == 0)
    return spinlock_mode ();
  if (strcmp (mode, "clock0") == 0)
    return clock0_mode ();
  if (strcmp (mode, "mutexes") == 0)
    return mutexes_mode ();
  if (strcmp (mode, "joingap") == 0)
    return joingap_mode ();
  if (strcmp (mode, "mainjoin") == 0)
    return mainjoin_mode (argc > 2 ? atoi (argv[2]) : 0);
  if (strcmp (mode, "zerolock") == 0)
    return zerolock_mode ();
  if (strcmp (mode, "bigblock") == 0)
    return bigblock_mode ();
  if (strcmp (mode, "bigoff") == 0)
    return bigoff_mode ();
  if (strcmp (mode, "bigleak") == 0)
    return bigleak_mode ();
  if (strcmp (mode, "bigcount") == 0)
    return bigcount_mode ();
  if (strncmp (mode, "mallocsv", 8) == 0)
    {
      malloc_vec = 1;
      return mallocs_mode (atoi (mode + 8));
    }
  if (strncmp (mode, "mallocs", 7) == 0)
    return mallocs_mode (atoi (mode + 7));
  if (strcmp (mode, "stdio") == 0)
    return stdio_mode ();
  if (strcmp (mode, "slotgrow") == 0)
    {
      make (&t[0], slot_grower, NULL);
      pthread_join (t[0], &r);
      int ok = (int) (long) r == 384;
      printf ("%s\n", ok ? "PASS" : "FAIL");
      return !ok;
    }
  if (strcmp (mode, "sockerr") == 0)
    {
      int sv[2];
      if (socketpair (AF_INET, SOCK_STREAM, 0, sv) != 0)
	{
	  printf ("socketpair failed, errno %d\nFAIL\n", errno);
	  return 1;
	}
      sock_fd = sv[1];
      int fl = fcntl (sock_fd, F_GETFL);
      fcntl (sock_fd, F_SETFL, fl | O_NONBLOCK);
      int bad = sock_errors ("this core");
      /* Two aux threads at once, while this thread also fails calls.  */
      make (&t[0], sock_aux, NULL);
      make (&t[1], sock_aux, NULL);
      bad += sock_errors ("this core, aux threads running");
      pthread_join (t[0], &r);
      bad += (int) (long) r;
      pthread_join (t[1], &r);
      bad += (int) (long) r;
      printf ("%s\n", bad ? "FAIL" : "PASS");
      return bad != 0;
    }
  if (strcmp (mode, "exitmain") == 0)
    {
      for (int i = 0; i < 3; i++)
	make (&t[i], slow_worker, (void *) (100 * (i + 1)));
      printf ("main thread: pthread_exit\n");
      pthread_exit (NULL);
    }
  if (strcmp (mode, "auxexit") == 0)
    {
      make (&t[0], exits, NULL);
      for (;;)
	sched_yield ();
    }
  if (strcmp (mode, "fault") == 0)
    {
      make (&t[0], faults, NULL);
      pthread_join (t[0], NULL);
      printf ("WRONG: joined a thread that faulted\n");
      return 1;
    }
  if (strcmp (mode, "yield") == 0 || strcmp (mode, "spin") == 0)
    {
      /* N aux threads calling sched_yield (MWC_Yield) in a loop, or just
	 spinning, for 2 s while this core waits by reading the clock.  */
      int n = argc > 2 ? atoi (argv[2]) : 3;
      stop = 0;
      for (int i = 0; i < n; i++)
	make (&t[i], mode[0] == 'y' ? yielder : ticker, NULL);
      long long until = now_ns () + 2000000000LL;
      int k = 0;
      while (now_ns () < until)
	if ((++k & 1023) == 0)
	  __ul_mwc_trace ("main waiting", k, ticks);
      stop = 1;
      for (int i = 0; i < n; i++)
	pthread_join (t[i], NULL);
      printf ("%s with %d aux threads: %u loops\nPASS\n", mode, n, ticks);
      return 0;
    }
  if (strcmp (mode, "core0") == 0)
    {
      /* P19: while this thread joins three aux threads that spin for 2 s,
	 core 0 should sleep (MWC 0.06, level 5) rather than spin: count
	 the idle thread's loops and sleeps.  Also: how long a join takes
	 once the thread has ended.  */
      extern unsigned int __ul_mwc_idle_loops, __ul_mwc_core0_sleeps;
      unsigned int n = 120000000;	/* about 2 s each */
      for (int i = 0; i < 3; i++)
	make (&t[i], spin, (void *) n);
      unsigned int l0 = __ul_mwc_idle_loops, s0 = __ul_mwc_core0_sleeps;
      long long t0 = now_ns ();
      for (int i = 0; i < 3; i++)
	pthread_join (t[i], NULL);
      long long dt = now_ns () - t0;
      unsigned int loops = __ul_mwc_idle_loops - l0, sleeps = __ul_mwc_core0_sleeps - s0;
      printf ("core0: joined 3 spinning aux threads in %lld ms; the idle thread went round %u times and slept %u times (level %u)\n",
	      dt / 1000000, loops, sleeps, __ul_mwc.level);
      if (mwc && __ul_mwc.level >= 5)
	CHECK (sleeps > 0 && loops < 20 * (unsigned int) (dt / 10000000 + 1) + 100,
	       "core 0 slept rather than spun (%u loops, %u sleeps)", loops, sleeps);
      /* Join cost: 50 short threads made and joined one after another.  */
      t0 = now_ns ();
      for (int i = 0; i < 50; i++)
	{
	  make (&t[0], whoami, NULL);
	  pthread_join (t[0], NULL);
	}
      printf ("core0: make and join a short aux thread: %lld us\n", (now_ns () - t0) / 50000);
      printf ("%d checks, %d wrong\n%s\n", checks, fails, fails ? "FAIL" : "PASS");
      return fails != 0;
    }
  if (strcmp (mode, "timedms") == 0)
    {
      /* P20: a 1 ms timed wait should last about 1 ms once MWC is in use
	 (rc10: 10-20 ms, centiseconds), on this core and on another.  A
	 longer wait on this core lets core 0 sleep (level 5).  */
      extern unsigned int __ul_mwc_idle_loops, __ul_mwc_core0_sleeps;
      make (&t[1], sleeper, NULL);		/* (MWC in use from here) */
      long long mono = avg_wait_ns (CLOCK_MONOTONIC, 1000, 200);
      long long real = avg_wait_ns (CLOCK_REALTIME, 1000, 200);
      printf ("timedms: 1 ms waits on this core: %lld us (CLOCK_MONOTONIC), %lld us (CLOCK_REALTIME)\n",
	      mono / 1000, real / 1000);
      make (&t[0], aux_waits, NULL);
      pthread_join (t[0], &r);
      printf ("timedms: 1 ms waits on another core: %d us\n", (int) r);
      unsigned int l0 = __ul_mwc_idle_loops, s0 = __ul_mwc_core0_sleeps;
      long long w50 = avg_wait_ns (CLOCK_MONOTONIC, 50000, 4);
      unsigned int loops = __ul_mwc_idle_loops - l0, sleeps = __ul_mwc_core0_sleeps - s0;
      printf ("timedms: 50 ms waits on this core: %lld us; the idle thread went round %u times and slept %u times\n",
	      w50 / 1000, loops, sleeps);
      sleeper_stop = 1;
      pthread_join (t[1], NULL);
      if (mwc)
	{
	  CHECK (mono >= 1000000 && mono < 3000000, "1 ms monotonic waits on this core: %lld us", mono / 1000);
	  CHECK (real >= 500000 && real < 6000000, "1 ms realtime waits on this core: %lld us", real / 1000);
	  CHECK ((int) r >= 1000 && (int) r < 3000, "1 ms waits on another core: %d us", (int) r);
	  CHECK (w50 >= 50000000 && w50 < 65000000, "50 ms waits: %lld us", w50 / 1000);
	  if (__ul_mwc.level >= 5)
	    CHECK (sleeps > 0, "core 0 slept during the 50 ms waits (%u loops, %u sleeps)", loops, sleeps);
	}
      printf ("%d checks, %d wrong\n%s\n", checks, fails, fails ? "FAIL" : "PASS");
      return fails != 0;
    }
  if (strcmp (mode, "suspend") == 0)
    {
      /* P22: pthread_suspend_thread on threads on other cores (MWC 0.08,
	 level 6): spinning, making forwarded SWIs, using the heap (the
	 lock), in a condition wait; from this core and from another; and
	 a thread on this core suspended from another core.  */
      if (!mwc || __ul_mwc.level < 6)
	{
	  make (&t[0], sus_spin, NULL);
	  int e = pthread_suspend_thread (t[0]);
	  printf ("suspend: MWC level %u: %d\n", mwc ? __ul_mwc.level : 0, e);
	  if (mwc)
	    CHECK (e == ENOTSUP, "before level 6: ENOTSUP (%d)", e);
	  /* Without MWC a thread on this core can be suspended: let it go
	     again, or the join below deadlocks (no runnable threads).  */
	  if (e == 0)
	    pthread_resume_thread (t[0]);
	  sus_stop = 1;
	  pthread_join (t[0], NULL);
	  printf ("%d checks, %d wrong\n%s\n", checks, fails, fails ? "FAIL" : "PASS");
	  return fails != 0;
	}
      CHECK (pthread_suspend_thread (pthread_self ()) == EINVAL, "self: EINVAL");
      make (&t[0], sus_spin, NULL);
      make (&t[1], sus_swis, NULL);
      make (&t[2], sus_heap, NULL);
      ms_sleep (20);
      for (int i = 0; i < 3; i++)
	check_suspend ("spinning", t[0], &sus_count);
      check_suspend ("forwarded SWIs", t[1], &swi_count);
      /* The heap: the caller then uses the heap itself; a thread stopped
	 holding the lock would deadlock it.  */
      int bad = 0;
      long long worst = 0;
      for (int i = 0; i < 300; i++)
	{
	  long long t0 = now_ns ();
	  if (pthread_suspend_thread (t[2]) != 0)
	    bad++;
	  long long dt = now_ns () - t0;
	  if (dt > worst)
	    worst = dt;
	  void *p = malloc (100);
	  free (p);
	  if (pthread_resume_thread (t[2]) != 0)
	    bad++;
	  /* Let it run (and take the lock) before the next suspend.  */
	  for (unsigned long h0 = heap_count; heap_count - h0 < 50 && !sus_stop; )
	    ;
	}
      CHECK (bad == 0, "heap: %d suspends or resumes failed", bad);
      printf ("suspend: heap user: 300 suspends, malloc while suspended, slowest %lld us\n", worst / 1000);
      check_suspend ("heap user", t[2], &heap_count);

      /* Suspended in a condition wait, then signalled: it mustn't run
	 until resumed.  */
      make (&t[3], sus_waiter, NULL);
      ms_sleep (20);
      CHECK (pthread_suspend_thread (t[3]) == 0, "waiter: suspend");
      pthread_mutex_lock (&sus_m);
      sus_go = 1;
      pthread_cond_broadcast (&sus_c);
      pthread_mutex_unlock (&sus_m);
      ms_sleep (30);
      CHECK (sus_woke == 0, "waiter: didn't run while suspended");
      CHECK (pthread_resume_thread (t[3]) == 0, "waiter: resume");
      CHECK (pthread_join (t[3], NULL) == 0 && sus_woke == 1, "waiter: ran after resume");

      /* From another core: an aux thread suspends a spinning aux thread,
	 then a thread on this core.  */
      make (&t[4], aux_suspender, &t[0]);
      pthread_join (t[4], NULL);
      CHECK (aux_result == 0, "aux suspends aux: %d", aux_result);
      pthread_attr_t c0;
      pthread_attr_init (&c0);
      pthread_attr_setmwc_np (&c0, 0);
      CHECK (pthread_create (&t[5], &c0, core0_spin, NULL) == 0, "core-0 spinner");
      ms_sleep (30);
      aux_result = -1;
      make (&t[4], aux_suspender, &t[5]);
      pthread_join (t[4], NULL);
      CHECK (aux_result == 0, "aux suspends a core-0 thread: %d", aux_result);

      sus_stop = 1;
      for (int i = 0; i < 3; i++)
	pthread_join (t[i], NULL);
      pthread_join (t[5], NULL);
      printf ("%d checks, %d wrong\n%s\n", checks, fails, fails ? "FAIL" : "PASS");
      return fails != 0;
    }
  if (strcmp (mode, "optin") == 0)
    {
      /* P18: pthread_mwc_default_np (1) asks for every thread; an
	 attribute's explicit "no" still wins; names reach MWC.  */
      pthread_attr_t no, plain;
      int on = -1;
      pthread_attr_init (&plain);
      pthread_attr_init (&no);
      pthread_attr_setmwc_np (&no, 0);
      CHECK (pthread_attr_getmwc_np (&no, &on) == 0 && on == 0, "explicit no reads back 0 (%d)", on);
      CHECK (pthread_mwc_default_np (2) == EINVAL, "pthread_mwc_default_np (2): EINVAL");
      CHECK (pthread_mwc_default_np (1) == 0, "pthread_mwc_default_np (1)");
      CHECK (pthread_create (&t[0], NULL, whoami, NULL) == 0 && pthread_join (t[0], &r) == 0,
	     "default thread made");
      if (mwc)
	CHECK (r == (void *) 1, "with the program default, a NULL-attribute thread runs on another core (%d)", (int) r);
      CHECK (pthread_create (&t[0], &plain, whoami, NULL) == 0 && pthread_join (t[0], &r) == 0,
	     "plain-attribute thread made");
      if (mwc)
	CHECK (r == (void *) 1, "a plain attribute follows the program default (%d)", (int) r);
      CHECK (pthread_create (&t[0], &no, whoami, NULL) == 0 && pthread_join (t[0], &r) == 0,
	     "explicit-no thread made");
      CHECK (r == (void *) 2, "an explicit no stays on this core (%d)", (int) r);
      /* Name it while it runs: MWC's monitor shows "mwc-named".  */
      stop = 0;
      CHECK (pthread_create (&t[1], NULL, ticker, NULL) == 0, "ticker made");
      CHECK (pthread_setname_np (t[1], "mwc-named") == 0, "setname");
      char nm[32];
      CHECK (pthread_getname_np (t[1], nm, sizeof nm) == 0 && strcmp (nm, "mwc-named") == 0, "getname");
      usleep (20000);
      stop = 1;
      pthread_join (t[1], NULL);
      long np = sysconf (_SC_NPROCESSORS_ONLN);
      printf ("sysconf (_SC_NPROCESSORS_ONLN) with the program default: %ld\n", np);
      if (mwc)
	CHECK (np == (long) __ul_mwc.workers + 1, "sysconf: workers + 1 (%ld)", np);
      pthread_mwc_default_np (0);
      printf ("%d checks, %d wrong\n%s\n", checks, fails, fails ? "FAIL" : "PASS");
      return fails != 0;
    }
  if (strcmp (mode, "sleep0") == 0)
    {
      /* usleep on this core (SIGALRM, outside the desktop) while aux
	 threads run and take the big lock.  */
      stop = 0;
      pthread_key_create (&key, NULL);	/* before the threads use it */
      errno_go = 1;
      for (int i = 0; i < 3; i++)
	make (&t[i], errno_thread, (void *) (i + 1));
      for (int i = 0; i < 20; i++)
	{
	  __ul_mwc_trace ("sleep0 usleep", i, 0);
	  usleep (10000);
	}
      for (int i = 0; i < 3; i++)
	pthread_join (t[i], NULL);
      printf ("sleep0: 20 sleeps of 10 ms on this core with aux threads running\nPASS\n");
      return 0;
    }
  if (strcmp (mode, "system") == 0)
    {
      stop = 0;
      for (int i = 0; i < 2; i++)
	make (&t[i], ticker, NULL);
      usleep (100000);
      unsigned int before = ticks;
      int s = system ("Echo system () runs while aux threads are parked");
      unsigned int mid = ticks;
      usleep (100000);
      unsigned int after = ticks;
      stop = 1;
      for (int i = 0; i < 2; i++)
	pthread_join (t[i], NULL);
      printf ("system () returned %d; ticks before %u, after system %u, 0.1 s later %u\n", s, before, mid, after);
      CHECK (s == 0, "system () returned 0 (%d)", s);
      CHECK (before > 0 && after > mid, "aux threads ran before and after system ()");
      printf ("%d checks, %d wrong\n%s\n", checks, fails, fails ? "FAIL" : "PASS");
      return fails != 0;
    }

  STAGE ("identity");
  /* Identity: an aux thread finds itself.  */
  CHECK (make (&t[0], whoami, NULL) == 0 && pthread_join (t[0], &r) == 0, "whoami made and joined");
  if (mwc)
    CHECK (r == (void *) 1, "aux thread: its thread register is its pthread_t (%d)", (int) r);
  CHECK (__ul_mwc_on == (mwc ? 1 : 0), "aux threads in use: %d", __ul_mwc_on);

  STAGE ("parallel");
  /* Speed: 3 threads at once against one after another.  (Up to 5 tries on
     RISC OS on Linux: the first aux threads also start MWC's helper process
     there, about 50 ms in QEMU, as long as the work.)  */
  unsigned int n = 40000000;
  long long t0, serial, par;
  int nt = mwc && __ul_mwc.workers < 3 ? (int) __ul_mwc.workers : 3;
  int tries = on_linux () ? 5 : 1;
again:
  t0 = now_ns ();
  for (int i = 0; i < 3; i++)
    spin ((void *) n);
  serial = now_ns () - t0;
  t0 = now_ns ();
  for (int i = 0; i < nt; i++)
    make (&t[i], spin, (void *) n);
  for (int i = 0; i < nt; i++)
    pthread_join (t[i], NULL);
  par = now_ns () - t0;
  printf ("%d spins: %lld ms on this core one after another, %lld ms in %d aux threads (x%lld.%02lld)\n",
	  nt, serial * nt / 3 / 1000000, par / 1000000, nt,
	  (serial * nt / 3) / (par ? par : 1), ((serial * nt / 3) * 100 / (par ? par : 1)) % 100);
  if (mwc && nt >= 2 && par >= serial * nt / 3 * 2 / 3 && --tries > 0)
    goto again;
  if (mwc && nt >= 2)
    CHECK (par < serial * nt / 3 * 2 / 3,
	   "aux threads run in parallel (%lld ms against %lld ms)", par / 1000000, serial * nt / 3 / 1000000);

  STAGE ("mutex");
  /* Mutex: 4 aux threads and this one.  */
  counter = 0;
  t0 = now_ns ();
  for (int i = 0; i < 4; i++)
    make (&t[i], incr, NULL);
  incr (NULL);
  for (int i = 0; i < 4; i++)
    pthread_join (t[i], NULL);
  printf ("mutex: %d increments by 5 threads in %lld ms\n", 5 * INCS, (now_ns () - t0) / 1000000);
  CHECK (counter == 5 * INCS, "mutex counter %ld, not %d", counter, 5 * INCS);

  STAGE ("malloc");
  /* malloc from 4 aux threads at once.  */
  t0 = now_ns ();
  for (int i = 0; i < 4; i++)
    make (&t[i], heap, (void *) (i * 77 + 1));
  int heap_bad = (int) heap ((void *) 999);
  for (int i = 0; i < 4; i++)
    {
      pthread_join (t[i], &r);
      heap_bad += (int) r;
    }
  printf ("malloc/free: 100000 operations by 5 threads in %lld ms\n", (now_ns () - t0) / 1000000);
  CHECK (heap_bad == 0, "malloc: %d blocks wrong", heap_bad);

  STAGE ("condition");
  /* Condition variables: an aux producer, an aux and a core-0 consumer.  */
  qhead = qcount = produced_done = 0;
  make (&t[0], producer, NULL);
  make (&t[1], consumer, NULL);
  long sum = (long) consumer (NULL);
  pthread_join (t[0], NULL);
  pthread_join (t[1], &r);
  sum += (long) r;
  CHECK (sum == (long) ITEMS * (ITEMS + 1) / 2, "queue: sum %ld, not %ld", sum, (long) ITEMS * (ITEMS + 1) / 2);

  STAGE ("timed waits");
  /* Timed waits and sleeping on an aux thread.  */
  make (&t[0], timed, NULL);
  pthread_join (t[0], NULL);

  STAGE ("clock");
  /* The clock: an aux thread's monotonic time against this core's.  */
  long long before = now_ns ();
  make (&t[0], read_clock, NULL);
  pthread_join (t[0], NULL);
  long long after = now_ns ();
  printf ("clock: this core %lld, aux thread %lld, this core %lld (ns)\n", before, aux_clock, after);
  CHECK (aux_clock >= before - 2000000 && aux_clock <= after + 2000000,
	 "aux clock %lld outside %lld..%lld", aux_clock, before, after);

  STAGE ("semaphores");
  /* Semaphores between this core and an aux thread.  */
  sem_init (&ping, 0, 0);
  sem_init (&pong, 0, 0);
  t0 = now_ns ();
  make (&t[0], ponger, NULL);
  for (int i = 0; i < ROUNDS; i++)
    {
      sem_post (&ping);
      sem_wait (&pong);
    }
  pthread_join (t[0], NULL);
  printf ("semaphores: %d round trips with an aux thread, %lld us each\n", ROUNDS, (now_ns () - t0) / 1000 / ROUNDS);
  CHECK (1, "semaphore ping-pong finished");

  STAGE ("errno");
  /* errno, __thread and keys in 3 aux threads and this one.  */
  pthread_key_create (&key, NULL);
  errno_go = 0;
  for (int i = 0; i < 3; i++)
    make (&t[i], errno_thread, (void *) (i + 1));
  {
    long long until = now_ns () + 10000000;	/* not usleep: see "sleep0" */
    while (now_ns () < until)
      sched_yield ();
  }
  errno_go = 1;
  int ebad = (int) errno_thread ((void *) 77);
  for (int i = 0; i < 3; i++)
    {
      pthread_join (t[i], &r);
      ebad += (int) r;
    }
  CHECK (ebad == 0, "errno/__thread/keys: %d wrong", ebad);

  STAGE ("files");
  /* stdio and files from 3 aux threads at once.  */
  for (int i = 0; i < 3; i++)
    make (&t[i], files, (void *) i);
  int fbad = 0;
  for (int i = 0; i < 3; i++)
    {
      pthread_join (t[i], &r);
      fbad += (int) r;
    }
  CHECK (fbad == 0, "files from aux threads: %d wrong", fbad);

  STAGE ("detached");
  /* 200 detached aux threads (MWC has room for 63 at once: the ended
     ones must be given back).  */
  pthread_attr_t da = aux_attr;
  pthread_attr_setdetachstate (&da, PTHREAD_CREATE_DETACHED);
  int dmade = 0;
  for (int i = 0; i < 200; i++)
    {
      pthread_t d;
      if (pthread_create (&d, &da, detached, NULL) == 0)
	dmade++;
      if (i % 20 == 19)
	usleep (20000);
    }
  for (int i = 0; i < 100 && detached_ran < dmade; i++)
    usleep (10000);
  CHECK (dmade == 200 && detached_ran == 200, "detached: %d made, %d ran", dmade, detached_ran);

  STAGE ("sysconf");
  /* sysconf.  */
  printf ("sysconf (_SC_NPROCESSORS_ONLN): %ld\n", sysconf (_SC_NPROCESSORS_ONLN));
 done:

  printf ("%d checks, %d wrong\n%s\n", checks, fails, fails ? "FAIL" : "PASS");
  __ul_mwc_trace ("test returns", checks, fails);
  return fails != 0;
}
