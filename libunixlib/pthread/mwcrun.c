/* 2026 (P17): threads on the other cores (MWC), gate 5: running them.
   Copyright (c) 2026 UnixLib Developers.

   MWC's interface: Multicore/mwc/INTERFACE.md (level 1).  A thread a
   program asks for (pthread_attr_setmwc_np, or UnixLib$MWC=1) is made
   with MWC_ThreadCreate and runs on a worker core: an "aux" thread.
   Threads on the program's own core ("core 0") are unchanged: UnixLib's
   switcher still runs them.

   - The big lock.  UnixLib's critical regions hold the switcher off
     (__pthread_disable_ints, PTHREAD_UNSAFE), which on one core is mutual
     exclusion.  Once aux threads exist (__ul_mwc_on), the same calls also
     take one recursive cross-core lock (struct bkl below): aux threads
     wait for it with MWC_FutexWait, core-0 threads spin (IRQs on, user
     mode, so MWC's callbacks for aux threads' SWIs still run on core 0).
     Core-0 threads share one owner token: while one holds it the switcher
     is held off, so no other core-0 thread runs.

   - Waits.  A blocked aux thread futex-waits on its own state word;
     whoever makes it runnable wakes it (__pthread_wake).  A blocked
     core-0 thread yields as before; an aux thread waking it sets its state
     and the switcher runs it.  An idle core-0 thread keeps the switcher
     from finding nothing to run while core-0 threads wait for aux threads
     (and it is where core 0 notices faults, forwarded exits and signals).

   - Time.  Aux threads read the generic timer (CNTVCT) themselves,
     mapped to UnixLib's clocks once, on core 0, at the first aux thread.

   - SWIs.  MWC runs ThreadExit, FutexWait, FutexWake and Yield on the
     worker itself; any other SWI an aux thread calls runs on core 0.
     They're called through OS_CallASWIR12 with the number from MWC_Info's
     chunk, which needs MWC 0.02 or later (0.01 forwarded OS_CallASWIR12
     wrongly, and hung the machine): with 0.01 MWC isn't used.  */

#include <errno.h>
#include <limits.h>
#include <malloc.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <swis.h>
#include <time.h>
#include <unistd.h>

#include <internal/os.h>
#include <internal/unix.h>
#include <internal/mwc.h>
#include <internal/local.h>
#include <kernel.h>
#include <internal/identity.h>
#include <ucontext.h>

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)

#ifdef __thumb__
#  error "MWC's worker SWIs must be called from ARM code"
#endif

/* The chunk the SVC numbers below are built for (INTERFACE.md).  */

/* Offsets of the SWIs called through _swix (on core 0, or forwarded).  */
#define MWC_ThreadCreate 1
#define MWC_ThreadInfo   6
#define MWC_ThreadFree   7
#define MWC_Park         9
#define MWC_Resume       10
#define MWC_TaskExit     11
#define MWC_Refresh      12
#define MWC_SetFaultWord 13
#define MWC_ReadCounter  14
#define MWC_SetThreadName 17
#define MWC_Core0Wait    21	/* level 5 */
#define MWC_ThreadSuspend 22	/* level 6 */
#define MWC_ThreadResume 23	/* level 6 */
#define MWC_SetFaultEntry 26	/* level 14 */
#define MWC_ResumeContext 27	/* level 14, on the worker */
#define MWC_SetPriority  28	/* level 16 (P162) */

#define FUTEX_WOKEN    0
#define FUTEX_DIFFERED 1
#define FUTEX_CORE0    2
#define FUTEX_TIMEDOUT 4

volatile int __ul_mwc_on;

/* The big lock.  owner: 0 free, BKL_CORE0 for this core's threads, or an
   aux thread's pthread_t.  count: the owner's depth.  waiters: aux
   threads in MWC_FutexWait on owner.  */
#define BKL_CORE0 1u
static struct
{
  volatile unsigned int owner;
  volatile unsigned int count;	/* an aux owner's depth */
  volatile unsigned int waiters;
  /* Core 0: the switcher's semaphore when the lock was taken.  It's let go
     of when the semaphore falls below that, whichever way the hold was
     taken (some signal code raises the semaphore directly, in SVC mode,
     where the lock isn't taken; review).  0: held by the switcher.  */
  volatile int c0_depth;
} bkl;

/* Run-time state.  */
static struct
{
  int failed;			/* activation failed: no aux threads */
  int fault_entry;		/* (P92) MWC_SetFaultEntry set */
  pthread_t idle;		/* the core-0 idle thread */
  uint32_t cnt0_lo, cnt0_hi;	/* the counter ... */
  uint64_t mono0;		/* ... and __ul_monotonic_ns at the same time */
  volatile int exit_req;	/* an aux thread called exit (1), _exit (2) */
  volatile int exit_status;
  volatile unsigned int fwd_sigs; /* signals raised on aux threads */
  volatile int last_status;	/* the last thread's pthread_exit value */
  volatile int parked;		/* in vfork: aux threads parked */
  volatile int park_word;	/* futex word a parked-for-ever thread waits on */
  volatile int main_waits;	/* the main thread waits to end the program */
} rt;

/* Aux threads (mwc_next), with the big lock held.  */
static pthread_t aux_list;

static void handle_faults (void);

/* Test builds: with UnixLib$MWCTrace set to a file name, core 0 appends a
   line there at each step that calls MWC (opened and closed each time, so
   what was written survives a hang).  */
static char trace_file[128];
static int trace_state;		/* 0 not read, 1 off, 2 on */
#define trace __ul_mwc_trace
void __ul_mwc_trace (const char *what, unsigned int a, unsigned int b);

/* 2026 (P118, from OpenJDK, 12 Dec): pthread_create on an aux thread
   with an attribute asking for core 0 (pthread_attr_setmwc_np (attr, 0))
   makes an aux thread all the same; counted here, and noted in the trace
   from core 0.  */
volatile unsigned int __ul_mwc_core0_from_aux;
unsigned int __ul_mwc_core0_from_aux_fn;

static void trace_line (const char *, unsigned int, unsigned int);

void
__ul_mwc_trace (const char *what, unsigned int a, unsigned int b)
{
  /* (P118) Notes made on aux threads (which can't write the trace),
     written by the next core-0 line.  */
  if (__ul_mwc_thread () == NULL
      && __atomic_load_n (&__ul_mwc_core0_from_aux, __ATOMIC_ACQUIRE))
    {
      unsigned int n = __atomic_exchange_n (&__ul_mwc_core0_from_aux, 0,
					    __ATOMIC_ACQ_REL);
      if (n)
	trace_line ("create: core 0 asked from an aux thread: aux (times, fn)",
		    n, __ul_mwc_core0_from_aux_fn);
    }
  trace_line (what, a, b);
}

static void
trace_line (const char *what, unsigned int a, unsigned int b)
{
  if (trace_state == 0)
    {
      int len = 0;
      trace_state = 1;
      if (_swix (OS_ReadVarVal, _INR(0,4) | _OUT(2), "UnixLib$MWCTrace",
		 trace_file, sizeof (trace_file) - 1, 0, 3, &len) == NULL
	  && len > 0 && len < (int) sizeof (trace_file))
	{
	  trace_file[len] = '\0';
	  trace_state = 2;
	}
    }
  if (trace_state != 2 || __ul_mwc_thread () != NULL)
    return;
  char line[112];
  int n = 0;
  /* 2026 (P32): which task, as several programs (or one program's
     tasks, as Strada's) can share the trace file: "t" and the low 16 bits
     of the Wimp task handle paged in, else "p" and UnixLib's pid.  */
  {
    unsigned int id = 0;
    char kind = 't';
    if (_swix (Wimp_ReadSysInfo, _IN(0) | _OUT(0), 5, &id) != NULL
	|| id == 0)
      {
	kind = 'p';
	id = __ul_global.sulproc != NULL
	     ? (unsigned int) __ul_global.sulproc->pid : 0;
      }
    line[n++] = kind;
    for (int i = 0; i < 4; i++)
      line[n++] = "0123456789ABCDEF"[(id >> (12 - 4 * i)) & 15];
    line[n++] = ' ';
  }
  while (*what && n < 66)
    line[n++] = *what++;
  unsigned int v[2] = { a, b };
  for (int k = 0; k < 2; k++)
    {
      line[n++] = ' ';
      for (int i = 0; i < 8; i++)
	line[n++] = "0123456789ABCDEF"[(v[k] >> (28 - 4 * i)) & 15];
    }
  line[n++] = '\n';
  int fh = 0, ext = 0;
  if (_swix (OS_Find, _INR(0,1) | _OUT(0), 0xCC, trace_file, &fh) != NULL
      || fh == 0)
    if (_swix (OS_Find, _INR(0,1) | _OUT(0), 0x8C, trace_file, &fh) != NULL
	|| fh == 0)
      return;
  (void) _swix (OS_Args, _INR(0,1) | _OUT(2), 2, fh, &ext);
  (void) _swix (OS_GBPB, _INR(0,4), 1, fh, line, n, ext);
  (void) _swix (OS_Find, _INR(0,1), 0, fh);
}

/* MWC writes a faulting aux thread's handle here (MWC_SetFaultWord).  */
static volatile int fault_word;

/* 2026 (P19): core 0 sleeping while it waits for aux threads.  An aux
   thread bumps core0_poll when it does something a core-0 thread may be
   waiting for (wakes one, ends, asks for an exit or a signal), and if
   core 0 is waiting on the word (core0_sleeping) wakes it with
   MWC_FutexWake, after the store.  Core 0 waits with MWC_Core0Wait
   (interface level 5), which also ends at every interrupt, so the ticker,
   callbacks and faults are seen within a centisecond.  */
static volatile unsigned int core0_poll;
static volatile int core0_sleeping;
/* For tests: times round the idle thread's loop, and times core 0 slept
   (MWC_Core0Wait).  */
unsigned int __ul_mwc_idle_loops, __ul_mwc_core0_sleeps;

/* -------------------------------------------------------------------- */
/* MWC's worker SWIs (ThreadExit, FutexWait, FutexWake, Yield), through
   OS_CallASWIR12 with the number in r12 (MWC 0.02 and later run these on
   the worker; any chunk).  r1-r3 and ip are treated as corrupted (MWC
   0.01's core-0 SWIs changed them).  -1 if V was set.  2026 (P50): the
   flags are cleared just before the SWI: MWC up to 0.37 returned a
   worker-answered SWI with the flags it was called with (MWC, 6 Dec:
   Yield came back with V still set), so a V left set by the code before
   would have read as an error.  */
#define MWC_NUM(off) ((int) (__ul_mwc.chunk + (off)) | (1 << 17))
#define MWC_OFF_THREADEXIT 2
#define MWC_OFF_FUTEXWAIT 3
#define MWC_OFF_FUTEXWAKE 4
#define MWC_OFF_YIELD 5

static inline int
futex_wait (volatile void *addr, int val, uint32_t lo, uint32_t hi)
{
  register int r0 __asm__ ("r0") = (int) addr;
  register int r1 __asm__ ("r1") = val;
  register uint32_t r2 __asm__ ("r2") = lo;
  register uint32_t r3 __asm__ ("r3") = hi;
  register int r12 __asm__ ("ip") = MWC_NUM (MWC_OFF_FUTEXWAIT);
  __asm__ volatile ("msr APSR_nzcvq, #0\n\tsvc 0x20071\n\tmvnvs r0, #0"
		    : "+r" (r0), "+r" (r1), "+r" (r2), "+r" (r3), "+r" (r12)
		    :
		    : "cc", "memory", "lr");
  return r0;
}

/* (P45) As futex_wait, but on an error (V set) returns -1 and gives the
   error block in *ERR.  */
static inline int
futex_wait_err (volatile void *addr, int val, uint32_t lo, uint32_t hi,
		const _kernel_oserror **err)
{
  register int r0 __asm__ ("r0") = (int) addr;
  register int r1 __asm__ ("r1") = val;
  register uint32_t r2 __asm__ ("r2") = lo;
  register uint32_t r3 __asm__ ("r3") = hi;
  register int r12 __asm__ ("ip") = MWC_NUM (MWC_OFF_FUTEXWAIT);
  int v;
  __asm__ volatile ("msr APSR_nzcvq, #0\n\tsvc 0x20071\n\tmovvc %5, #0\n\tmovvs %5, #1"
		    : "+r" (r0), "+r" (r1), "+r" (r2), "+r" (r3), "+r" (r12),
		      "=r" (v)
		    :
		    : "cc", "memory", "lr");
  if (v)
    {
      *err = (const _kernel_oserror *) r0;
      return -1;
    }
  return r0;
}

static inline int
futex_wake (volatile void *addr, int count)
{
  register int r0 __asm__ ("r0") = (int) addr;
  register int r1 __asm__ ("r1") = count;
  register int r12 __asm__ ("ip") = MWC_NUM (MWC_OFF_FUTEXWAKE);
  __asm__ volatile ("msr APSR_nzcvq, #0\n\tsvc 0x20071\n\tmvnvs r0, #0"
		    : "+r" (r0), "+r" (r1), "+r" (r12)
		    :
		    : "r2", "r3", "cc", "memory", "lr");
  return r0;
}

static inline void
mwc_yield (void)
{
  register int r12 __asm__ ("ip") = MWC_NUM (MWC_OFF_YIELD);
  __asm__ volatile ("svc 0x20071"
		    : "+r" (r12)
		    :
		    : "r0", "r1", "r2", "r3", "cc", "memory", "lr");
}

static void __attribute__ ((noreturn))
mwc_thread_exit (void)
{
  register int r0 __asm__ ("r0") = 0;
  register int r12 __asm__ ("ip") = MWC_NUM (MWC_OFF_THREADEXIT);
  __asm__ volatile ("svc 0x20071" : : "r" (r0), "r" (r12) : "memory");
  for (;;)
    ;
}

/* Another MWC SWI, through _swix: on core 0, or forwarded there.  */
#define MWC_SWI(off) ((int) (__ul_mwc.chunk + (off)) | (1 << 17))

/* The counter, on a worker core (core 0 may not be allowed to read it:
   MWC_ReadCounter there).  */
static inline uint64_t
read_counter (void)
{
  uint64_t v;
  __asm__ volatile ("isb\n\tmrrc p15, 1, %Q0, %R0, c14" : "=r" (v));
  return v;
}

static pthread_t aux_self (void);

/* 2026 (P72): whether core 0 may read the counter in user mode too:
   MWC 0.41 (interface level 12) allows it from when it loads (Multicore,
   8 Dec); earlier MWCs don't, and the read traps.  0 not yet known, 1
   yes, -1 no.  MWC is looked for here if it hasn't been yet (one SWI,
   once), so a program that never makes a thread on another core still
   gets the cheap clock.  */
static int c0_counter;
static uint64_t ticks_to_ns (uint64_t d);

int
__ul_mwc_core0_counter (uint64_t *ticks)
{
  int s = c0_counter;
  if (s == 0)
    {
      if (!__atomic_load_n (&__ul_mwc.asked, __ATOMIC_ACQUIRE))
	__ul_mwc_detect ("MWC_Info");
      s = (__ul_mwc.present && __ul_mwc.level >= 12
	   && __ul_mwc.freq >= 4000000u) ? 1 : -1;
      c0_counter = s;
    }
  if (s < 0)
    return 0;
  *ticks = read_counter ();
  return 1;
}

/* Counter ticks as nanoseconds (for time/clk_gettime.c).  */
uint64_t
__ul_mwc_ticks_ns (uint64_t ticks)
{
  return ticks_to_ns (ticks);
}

/* The counter on either core (P20): read directly on a worker, with
   MWC_ReadCounter on core 0 (P72: directly there too, from MWC 0.41).  */
static uint64_t
now_ticks (void)
{
  uint64_t c;
  if (aux_self ())
    return read_counter ();
  if (__ul_mwc_core0_counter (&c))
    return c;
  uint32_t lo, hi;
  if (_swix (MWC_SWI (MWC_ReadCounter), _OUTR(0,1), &lo, &hi) != NULL)
    return 0;
  return ((uint64_t) hi << 32) | lo;
}

/* On core 0, a SWI now and then while waiting for an aux thread: RISC OS
   runs pending callbacks on the way out of a SWI, and MWC runs an aux
   thread's SWIs on core 0 from a callback.  A core-0 loop that never
   calls the OS would wait for ever for an aux thread that is waiting for
   a SWI (found on the Pi: it hung the machine).  OS_ReadMonotonicTime is
   about the cheapest.  */
static inline unsigned int
core0_let_callbacks_run (void)
{
  register unsigned int r0 __asm__ ("r0");
  __asm__ volatile ("svc 0x20042" : "=r" (r0) : : "cc", "memory", "lr");
  return r0;			/* the time in centiseconds */
}

/* A wait on core 0 that has gone on for more than 5 s is reported once on
   the screen (OS_Write0, no locks): it would otherwise look like a hang
   with no clue (gate 5 test builds).  */
static void
core0_report_wait (unsigned int *start, unsigned int now, const char *what,
		   unsigned int detail)
{
  if (*start == 0)
    *start = now | 4;		/* (never 0 or 2) */
  else if (*start != 2 && (int) (now - (*start & ~4u)) > 500)
    {
      /* By hand: snprintf could take a hold (review).  */
      char hex[12];
      hex[0] = '&';
      for (int i = 0; i < 8; i++)
	hex[1 + i] = "0123456789ABCDEF"[(detail >> (28 - 4 * i)) & 15];
      hex[9] = '\0';
      __os_print ("\r\nUnixLib: core 0 still waiting for ");
      __os_print (what);
      __os_print (" ");
      __os_print (hex);
      __os_print ("\r\n");
      *start = 2;
    }
}

static void
print_hex (unsigned int v)
{
  char hex[12];
  hex[0] = ' ';
  hex[1] = '&';
  for (int i = 0; i < 8; i++)
    hex[2 + i] = "0123456789ABCDEF"[(v >> (28 - 4 * i)) & 15];
  hex[10] = '\0';
  __os_print (hex);
}

static unsigned int bkl_slept_held, bkl_slept_held_pc;	/* (P156) */
static inline volatile int *work_semaphore (void);

/* After a report of a wait for the big lock: what its owner (an aux
   thread) is doing, without taking any lock (P22, test builds).  */
static void
report_owner (unsigned int owner)
{
  for (pthread_t t = aux_list; t; t = t->mwc_next)
    if ((unsigned int) t == owner)
      {
	__os_print ("UnixLib: the owner: MWC state, suspended, count, pc, lr,"
		    " core 0's semaphore, slept holding:");
	print_hex (t->mwc_state ? (unsigned int) *t->mwc_state : 99);
	print_hex (t->suspended);
	print_hex (bkl.count);
	const unsigned int *ctx = t->mwc_ctx;
	print_hex (ctx ? ctx[15] : 0);
	print_hex (ctx ? ctx[14] : 0);
	print_hex ((unsigned int) *work_semaphore ());	/* (P156) */
	print_hex (bkl_slept_held);
	__os_print ("\r\n");
	return;
      }
}

/* MWC's thread states 3 finished, 4 killed, 5 faulted; 6 and 7 (in a SWI
   on core 0) are still alive (found on the Pi: a join took 6 as ended).  */
#define MWC_ENDED(s) ((s) >= 3 && (s) <= 5)

static inline pthread_t
aux_self (void)
{
  return __ul_mwc_thread ();
}



static inline int
in_usr_mode (void)
{
  unsigned int cpsr;
  __asm__ volatile ("mrs %0, cpsr" : "=r" (cpsr));
  return (cpsr & 0x9F) == 0x10;	/* USR with IRQs on (review) */
}

static inline volatile int *
work_semaphore (void)
{
  return &__ul_global.pthread_callevery_rma->pthread_worksemaphore;
}

/* -------------------------------------------------------------------- */
/* The big lock.  */

/* (P155) LockStats' extra counts, kept from here (state below).  */
static int ls_state;		/* 0 not read, 1 off, 2 on */
static unsigned int bkl_spun;	/* the last aux taking's spins */
static unsigned int ls_c0_contended;
static unsigned long long ls_c0_spins;
static int ls_cur = -1;		/* the slot whose hold is being timed */
static void ls_stop (void);

static void
bkl_release (void)
{
  /* (P155) An aux thread's timed hold ends, whichever way it lets go.  */
  if (ls_cur >= 0 && bkl.owner != BKL_CORE0)
    ls_stop ();
  bkl.count = 0;
  /* 2026 (P74, from Multicore's review, 9 Dec): a release store, then
     one full barrier before the waiter count is read (the store must be
     seen before the read: a thread going to sleep adds itself to the
     count and then reads the owner).  Two barriers where SEQ_CST store
     and load made three.  */
  __atomic_store_n (&bkl.owner, 0, __ATOMIC_RELEASE);
  __atomic_thread_fence (__ATOMIC_SEQ_CST);
  if (__atomic_load_n (&bkl.waiters, __ATOMIC_RELAXED) != 0)
    (void) futex_wake (&bkl.owner, 1);
}

/* Whether the aux thread OWNER (a pthread_t) has stopped for good
   (faulted or killed): then it will never let go.  Core 0 only.  */
static int
owner_dead (unsigned int owner)
{
  pthread_t t = (pthread_t) owner;
  int state;
  if (owner <= BKL_CORE0)
    return 0;
  /* 2026 (P94, external audit F-04): OWNER may have let go, ended and
     been freed since it was seen (its node reused): believe the answer
     only if the lock still has that owner, with the same handle, and
     the node is still a thread.  */
  int handle = t->mwc_handle;
  if (handle == 0)
    return 0;
  /* 2026 (P125): an error means MWC no longer knows the thread: at
     Wimp_CloseDown (and Service_NewApplication) it ends a task's threads
     and frees their records (P115, for joins).  One that held the lock
     then never lets go, and core 0 waited for ever (found on the ARMX6:
     mwcruntest regcheckwimp, a Wimp task closing down while its worker
     threads were in forwarded SWIs; the desktop stopped, "core 0 still
     waiting for the big lock").  It's as dead as a killed one.  */
  int gone = _swix (MWC_SWI (MWC_ThreadInfo), _IN(0) | _OUT(0), handle,
		    &state) != NULL;
  if (__atomic_load_n (&bkl.owner, __ATOMIC_ACQUIRE) != owner
      || t->mwc_handle != handle || t->magic != PTHREAD_MAGIC)
    return 0;
  return gone || state == 4 || state == 5;
}

/* 2026 (P174, from Multicore, 23 Dec): core 0 has tried for the lock and
   not got it.  A thread on another core that calls pread again and again
   asks for each SWI with the lock held, and core 0 runs it in a callback
   from its own wait: by the time core 0 was back from that callback, the
   thread had let go of the lock and taken it again.  Core 0 waited as long
   as the reads went on (157 s on a Pi 4; the desktop stopped).  An aux
   thread about to take the lock afresh now lets core 0 have it first
   (bkl_give_way).  */
static volatile unsigned int bkl_c0_wants;

/* Take the lock for core 0 (if it hasn't got it), at semaphore DEPTH.  */
static void
bkl_lock_core0 (int depth)
{
  if (bkl.owner == BKL_CORE0)
    return;
  unsigned int start = 0;
  for (unsigned int spins = 1;; spins++)
    {
      unsigned int expected = 0;
      if (__atomic_compare_exchange_n (&bkl.owner, &expected, BKL_CORE0, 0,
				       __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
	{
	  bkl.c0_depth = depth;
	  if (spins > 1)
	    bkl_c0_wants = 0;
	  if (spins > 1 && ls_state == 2)	/* (P155) held now */
	    {
	      ls_c0_contended++;
	      ls_c0_spins += spins - 1;
	    }
	  return;
	}
      /* An aux thread that faulted holding the lock never lets go: take
	 it over, so the program can still report the fault and end
	 (checked now and then: it's a SWI).  */
      if ((spins & 0xFFF) == 0 && expected > BKL_CORE0
	  && owner_dead (expected)
	  && __atomic_compare_exchange_n (&bkl.owner, &expected, BKL_CORE0,
					  0, __ATOMIC_ACQUIRE,
					  __ATOMIC_RELAXED))
	{
	  bkl.c0_depth = depth;
	  bkl_c0_wants = 0;
	  ls_cur = -1;		/* (P155) the dead thread's hold isn't timed */
	  return;
	}
      /* (P174) Said again if a thread gave up giving way.  */
      if (bkl_c0_wants == 0)
	bkl_c0_wants = 1;
      if ((spins & 63) == 0)
	{
	  unsigned int was = start;
	  /* (P174) MWC pauses the serving of SWIs after 4 ms in each 10, to
	     leave core 0 to the program.  The lock's owner may be waiting
	     for its SWI in such a pause, and then this only spins.
	     MWC_Core0Wait says that core 0 is only waiting for its threads:
	     what is served within the next 10 ms isn't paused.  The word
	     is never the value asked for, so it returns at once.  From MWC
	     1.19, which then ends a pause at once.  1.18 ends it only at
	     the next tick, and counts what it served: core 0's next wait
	     was then for a longer pause (Pi 4: 32 ms a call, against 15).  */
	  if (__ul_mwc.version >= 119)
	    {
	      static volatile unsigned int word;
	      (void) _swix (MWC_SWI (MWC_Core0Wait), _INR(0,3), &word, 1, 0, 0);
	    }
	  core0_report_wait (&start, core0_let_callbacks_run (),
			     "the big lock", expected);
	  if (was != 2 && start == 2)
	    report_owner (expected);
	}
      else
	__asm__ volatile ("yield" ::: "memory");
    }
}

/* The semaphore is about to become NEWSEM: let go of the lock if it was
   taken deeper (before the semaphore changes: once it's 0 the switcher
   can run another core-0 thread, which would find the lock "its own").  */
static void
bkl_core0_sem_falls (int newsem)
{
  if (bkl.owner == BKL_CORE0 && newsem < bkl.c0_depth)
    bkl_release ();
}

/* (P36) About 10-20 us of spinning on a Pi 4 before an aux thread sleeps
   on the big lock.  */
#define BKL_AUX_SPINS 4000

/* (P174) Core 0 is waiting for the lock: leave it free until core 0 has
   had it.  For 2 ms at most, and then not again until core 0 asks again:
   core 0's program may have been paged out while it waited (a task
   window's), and mustn't hold these threads up.  A yield loop, not a
   sleep: core 0 needs only the end of a callback, microseconds.  */
static void __attribute__ ((noinline))
bkl_give_way (void)
{
  uint64_t t0 = read_counter ();
  uint64_t limit = __ul_mwc.freq / 500;
  while (bkl_c0_wants != 0)
    {
      if (read_counter () - t0 > limit)
	{
	  bkl_c0_wants = 0;
	  return;
	}
      __asm__ volatile ("yield" ::: "memory");
    }
}

/* Takes the lock for SELF; returns how many times it slept for it
   (P42), or -1 if SELF already held it.  */
static int
bkl_lock_aux (pthread_t self)
{
  unsigned int me = (unsigned int) self;
  int sleeps = 0;
  if (bkl.owner == me)
    {
      bkl.count++;
      return -1;
    }
  /* 2026 (P36): spin for a few microseconds before sleeping, reading the
     word (no store, so the line isn't fought over) and trying only when
     it's free; and spin again after each wake.  It spun 100 "yield"s
     (well under a microsecond) once, then slept on every later try: with
     four threads calling malloc (a sub-microsecond hold), almost every
     call ended in a futex sleep and wake (CuraEngine, 5 Dec: 1.1 million
     a slice, 4 threads slower per item than 1).  When core 0 holds the
     lock it may be descheduled, so sleep sooner then.  */
  unsigned int spins = 0, spun = 0;
  for (;;)
    {
      unsigned int expected = 0;
      if (bkl_c0_wants != 0)	/* (P174) */
	bkl_give_way ();
      if (__atomic_compare_exchange_n (&bkl.owner, &expected, me, 0,
				       __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
	{
	  bkl.count = 1;
	  if (ls_state == 2)
	    bkl_spun = spun + spins;	/* (P155) with the lock held */
	  return sleeps;
	}
      /* (P74) 1000 when core 0 holds it (was 100, under a microsecond):
	 core 0's holds are as short as an aux thread's unless the
	 switcher has taken core 0 away, and a sleep and wake costs far
	 more than a few microseconds of spinning.  */
      unsigned int limit = expected == BKL_CORE0 ? 1000 : BKL_AUX_SPINS;
      while (spins < limit
	     && __atomic_load_n (&bkl.owner, __ATOMIC_RELAXED) != 0)
	{
	  __asm__ volatile ("yield" ::: "memory");
	  spins++;
	}
      if (spins < limit)
	continue;		/* it's free: try again */
      __atomic_fetch_add (&bkl.waiters, 1, __ATOMIC_SEQ_CST);
      unsigned int v = __atomic_load_n (&bkl.owner, __ATOMIC_SEQ_CST);
      if (v != 0)
	{
	  (void) futex_wait (&bkl.owner, (int) v, 0, 0);
	  sleeps++;
	}
      __atomic_fetch_sub (&bkl.waiters, 1, __ATOMIC_SEQ_CST);
      spun += spins;
      spins = 0;
    }
}

/* 2026 (P156): an aux thread about to sleep (a futex wait) while it still
   owns the big lock.  Nothing that waits for another thread should hold
   it (on core 0 the same would be the fatal "pthread_yield called with
   context switching disabled"), but if a caller does, every other
   thread, core 0's included, then waits for it for good: GTK, 20 Dec, a
   GLib thread on a worker found in MWC's state 2 (futex wait) owning the
   lock, core 0 spinning for it, the desktop stopped.  So the lock is let
   go of, whole, for the sleep, and taken back at the same depth after
   it; and it's counted, with the caller, for UnixLib$LockStats (and
   report_owner).  MAX_DEPTH: deeper holds are only counted, not let go
   of (review: a plain sleep with a nested hold ends by itself, and
   another thread could otherwise run into a half-changed section).
   The PTHREAD_UNSAFE return address (one global, used only by the
   lock's owner) is kept as __pthread_held_wait keeps it (review).
   0 if it wasn't let go of.  */
struct bkl_sleep { unsigned int depth; void *ret; };

static void
bkl_drop_for_sleep (pthread_t self, unsigned int caller,
		    unsigned int max_depth, struct bkl_sleep *bs)
{
  bs->depth = 0;
  if (bkl.owner != (unsigned int) self || bkl.count == 0)
    return;
  bkl_slept_held++;
  bkl_slept_held_pc = caller;
  if (bkl.count > max_depth)
    return;
  bs->depth = bkl.count;
  bs->ret = __ul_global.pthread_return_address;
  __ul_global.pthread_return_address = NULL;
  bkl_release ();
}

static void
bkl_take_after_sleep (pthread_t self, const struct bkl_sleep *bs)
{
  if (bs->depth == 0)
    return;
  (void) bkl_lock_aux (self);
  bkl.count = bs->depth;
  __ul_global.pthread_return_address = bs->ret;
}

static void
bkl_unlock_aux (pthread_t self)
{
  if (bkl.owner != (unsigned int) self || bkl.count == 0)
    return;
  if (--bkl.count == 0)
    bkl_release ();
}

/* 2026 (P42): with UnixLib$LockStats naming a file, count the big lock's
   outermost takings by aux threads by the code that took it (the caller
   of __pthread_disable_ints or of a PTHREAD_UNSAFE function's
   protection), with the times each had to sleep for it, and write the
   busiest to the file at exit (__ul_lock_stats_write, with the malloc
   cache's counts).  Updated with the lock held.  For finding which
   library calls threads on other cores still queue for (CuraEngine,
   5 Dec).  */
#define LS_SLOTS 128
static char ls_file[200];
/* (P155) spins: yields spun before taking it; hold: counter ticks from
   the outermost taking to the release (or to a let-go for a SWI, P77:
   the rest isn't counted).  */
static struct { unsigned int caller, count, sleeps;
		unsigned long long spins, hold; } ls_tab[LS_SLOTS];
static unsigned int ls_total, ls_sleeps, ls_lost;
static unsigned long long ls_spins;
static unsigned long long ls_hold;
static uint64_t ls_t0;

int __ul_lock_stats_on;		/* read by the malloc cache (stdlib/alloc.c) */

static void
ls_read (void)
{
  int len = 0;
  ls_state = 1;
  if (_swix (OS_ReadVarVal, _INR(0,4) | _OUT(2), "UnixLib$LockStats",
	     ls_file, sizeof (ls_file) - 1, 0, 3, &len) == NULL
      && len > 0 && len < (int) sizeof (ls_file))
    {
      ls_file[len] = '\0';
      ls_state = 2;
      __ul_lock_stats_on = 1;
    }
}

/* (P45) __pthread_block's FutexWait results: woken (0), value differed
   (1), word unreadable (3), deadline passed (4), error; and the first
   error.  */
static unsigned int blk_res[5];
static unsigned int blk_errnum;
static char blk_errmess[48];

static void
blk_note (int r, const _kernel_oserror *err)
{
  int i = r == 0 ? 0 : r == 1 ? 1 : r == 3 ? 2 : r == 4 ? 3 : 4;
  __atomic_fetch_add (&blk_res[i], 1, __ATOMIC_RELAXED);
  if (i == 4 && err != NULL
      && __atomic_exchange_n (&blk_errnum, err->errnum | 0x80000000u,
			      __ATOMIC_RELAXED) == 0)
    {
      int k;
      for (k = 0; k < (int) sizeof (blk_errmess) - 1 && err->errmess[k] >= ' ';
	   k++)
	blk_errmess[k] = err->errmess[k];
      blk_errmess[k] = '\0';
    }
}

static void
ls_note (unsigned int caller, int sleeps)
{
  if (sleeps < 0)
    return;			/* not the outermost taking */
  ls_total++;
  ls_sleeps += sleeps;
  ls_spins += bkl_spun;		/* (P155) */
  unsigned int h = (caller >> 2) % LS_SLOTS;
  for (int i = 0; i < LS_SLOTS; i++, h = (h + 1) % LS_SLOTS)
    if (ls_tab[h].caller == caller || ls_tab[h].caller == 0)
      {
	ls_tab[h].caller = caller;
	ls_tab[h].count++;
	ls_tab[h].sleeps += sleeps;
	ls_tab[h].spins += bkl_spun;
	/* (P155) The hold is timed from now (on a worker the counter is
	   read directly).  */
	ls_cur = (int) h;
	ls_t0 = read_counter ();
	return;
      }
  ls_lost++;
}

/* (P155) The timed hold ends (with the lock still held).  */
static void
ls_stop (void)
{
  if (ls_cur < 0)
    return;
  uint64_t d = read_counter () - ls_t0;
  ls_tab[ls_cur].hold += d;
  ls_hold += d;
  ls_cur = -1;
}

static void
ls_put (int fh, unsigned int *pos, const char *text)
{
  int n = 0;
  while (text[n])
    n++;
  (void) _swix (OS_GBPB, _INR(0,4), 1, fh, text, n, *pos);
  *pos += n;
}

static char *
ls_hex (char *p, unsigned int v)
{
  *p++ = '&';
  for (int i = 0; i < 8; i++)
    *p++ = "0123456789ABCDEF"[(v >> (28 - 4 * i)) & 15];
  return p;
}

static char *
ls_dec (char *p, unsigned int v)
{
  char d[12];
  int m = 0;
  do
    d[m++] = '0' + v % 10;
  while ((v /= 10) != 0);
  while (m)
    *p++ = d[--m];
  return p;
}

#define LS_CLAMP(v) ((v) > 0xFFFFFFFFull ? 0xFFFFFFFFu : (unsigned int) (v))

/* (P155) Counter ticks as microseconds (at most 2^32-1).  */
static unsigned int
ls_us (unsigned long long ticks)
{
  uint32_t f = __ul_mwc.freq;
  if (f == 0)
    return 0;
  unsigned long long us = ticks / f * 1000000ull
			  + ticks % f * 1000000ull / f;
  return us > 0xFFFFFFFFull ? 0xFFFFFFFFu : (unsigned int) us;
}

/* At exit (pthread/pthinit.c), with the file SWIs (no stdio, no heap).  */
void
__ul_lock_stats_write (void)
{
  extern void __ul_tcache_stats (unsigned int *out);
  if (ls_state != 2)
    return;
  int fh = 0;
  unsigned int ext = 0;
  if (_swix (OS_Find, _INR(0,1) | _OUT(0), 0xCC, ls_file, &fh) != NULL
      || fh == 0)
    if (_swix (OS_Find, _INR(0,1) | _OUT(0), 0x8C, ls_file, &fh) != NULL
	|| fh == 0)
      return;
  (void) _swix (OS_Args, _INR(0,1) | _OUT(2), 2, fh, &ext);
  char line[256], *p;
  unsigned int tc[8];		/* (P114) [7] the depth */
  __ul_tcache_stats (tc);
  p = line;
  for (const char *t = "lockstats: aux takings "; *t; t++) *p++ = *t;
  p = ls_dec (p, ls_total);
  for (const char *t = ", slept "; *t; t++) *p++ = *t;
  p = ls_dec (p, ls_sleeps);
  for (const char *t = ", callers not counted "; *t; t++) *p++ = *t;
  p = ls_dec (p, ls_lost);
  *p++ = '\n';
  *p = '\0';
  ls_put (fh, &ext, line);
  /* (P155) */
  p = line;
  for (const char *t = "lockstats: aux spins before taking "; *t; t++)
    *p++ = *t;
  p = ls_dec (p, LS_CLAMP (ls_spins));
  for (const char *t = ", held "; *t; t++) *p++ = *t;
  p = ls_dec (p, ls_us (ls_hold));
  for (const char *t = " us; slept holding it "; *t; t++)	/* (P156) */
    *p++ = *t;
  p = ls_dec (p, bkl_slept_held);
  for (const char *t = " (last from "; *t; t++) *p++ = *t;
  p = ls_hex (p, bkl_slept_held_pc);
  for (const char *t = "); core 0 takings that waited "; *t; t++)
    *p++ = *t;
  p = ls_dec (p, ls_c0_contended);
  for (const char *t = ", spins "; *t; t++) *p++ = *t;
  p = ls_dec (p, LS_CLAMP (ls_c0_spins));
  *p++ = '\n';
  *p = '\0';
  ls_put (fh, &ext, line);
  static const char *const tcn[7] = { "hits", "misses", "kept",
				      "full", "too big", "mmapped",
				      "given back" };
  p = line;
  for (const char *t = "malloc cache:"; *t; t++) *p++ = *t;
  for (int i = 0; i < 7; i++)
    {
      *p++ = ' ';
      for (const char *t = tcn[i]; *t; t++) *p++ = *t;
      *p++ = ' ';
      p = ls_dec (p, tc[i]);
    }
  for (const char *t = " depth "; *t; t++) *p++ = *t;	/* (P114) */
  p = ls_dec (p, tc[7]);
  *p++ = '\n';
  *p = '\0';
  ls_put (fh, &ext, line);
  /* (P45) */
  p = line;
  for (const char *t = "pthread_block waits: woken "; *t; t++) *p++ = *t;
  p = ls_dec (p, blk_res[0]);
  for (const char *t = " differed "; *t; t++) *p++ = *t;
  p = ls_dec (p, blk_res[1]);
  for (const char *t = " unreadable "; *t; t++) *p++ = *t;
  p = ls_dec (p, blk_res[2]);
  for (const char *t = " timed out "; *t; t++) *p++ = *t;
  p = ls_dec (p, blk_res[3]);
  for (const char *t = " errors "; *t; t++) *p++ = *t;
  p = ls_dec (p, blk_res[4]);
  if (blk_errnum)
    {
      *p++ = ' ';
      p = ls_hex (p, blk_errnum & 0x7fffffffu);
      *p++ = ' ';
      for (const char *t = blk_errmess; *t; t++) *p++ = *t;
    }
  *p++ = '\n';
  *p = '\0';
  ls_put (fh, &ext, line);
  /* The busiest 40 callers, most first.  */
  for (int k = 0; k < 40; k++)
    {
      int best = -1;
      for (int i = 0; i < LS_SLOTS; i++)
	if (ls_tab[i].count != 0
	    && (best < 0 || ls_tab[i].count > ls_tab[best].count))
	  best = i;
      if (best < 0)
	break;
      p = line;
      for (const char *t = "  caller "; *t; t++) *p++ = *t;
      p = ls_hex (p, ls_tab[best].caller);
      for (const char *t = " takings "; *t; t++) *p++ = *t;
      p = ls_dec (p, ls_tab[best].count);
      for (const char *t = " slept "; *t; t++) *p++ = *t;
      p = ls_dec (p, ls_tab[best].sleeps);
      for (const char *t = " spun "; *t; t++) *p++ = *t;	/* (P155) */
      p = ls_dec (p, LS_CLAMP (ls_tab[best].spins));
      for (const char *t = " held us "; *t; t++) *p++ = *t;
      p = ls_dec (p, ls_us (ls_tab[best].hold));
      *p++ = '\n';
      *p = '\0';
      ls_put (fh, &ext, line);
      ls_tab[best].count = 0;
    }
  (void) _swix (OS_Find, _INR(0,1), 0, fh);
}

/* From __pthread_disable_ints and friends (_ints.s) once __ul_mwc_on is
   set.  On core 0 the switcher's semaphore is kept exactly as before; the
   lock is taken only in user mode (in SVC mode, as in a signal's set-up,
   spinning would stop MWC's callbacks, so there only the semaphore is
   kept, as for the signal code that changes it directly).  */
extern void __ul_hold_released_check (void);	/* (P161) ticker.c */

void
__ul_bkl_disable_slow (void)
{
  pthread_t aux = aux_self ();
  if (aux)
    {
      int sl = bkl_lock_aux (aux);
      if (ls_state != 1)
	{
	  if (ls_state == 0)
	    ls_read ();
	  if (ls_state == 2)
	    ls_note ((unsigned int) __builtin_return_address (0), sl);
	}
      return;
    }
  int sem = __atomic_add_fetch (work_semaphore (), 1, __ATOMIC_RELAXED);
  if (in_usr_mode ())
    bkl_lock_core0 (sem);
}

void
__ul_bkl_enable_slow (void)
{
  pthread_t aux = aux_self ();
  if (aux)
    {
      bkl_unlock_aux (aux);
      return;
    }
  int sem = *work_semaphore ();
  bkl_core0_sem_falls (sem - 1);
  __asm__ volatile ("" ::: "memory");
  *work_semaphore () = sem - 1;
  if (sem == 1)
    __ul_hold_released_check ();	/* (P161) */
}

/* 1 if this is the outermost hold: _ints.s then diverts the caller's
   return to __pthread_unprotect_unsafe.  */
int
__ul_bkl_protect_slow (unsigned int caller)
{
  pthread_t aux = aux_self ();
  if (aux)
    {
      if (bkl.owner == (unsigned int) aux)
	return 0;
      int sl = bkl_lock_aux (aux);
      if (ls_state != 1)
	{
	  if (ls_state == 0)
	    ls_read ();
	  if (ls_state == 2)
	    ls_note (caller, sl);
	}
      return 1;
    }
  int zero = 0;
  if (__atomic_compare_exchange_n (work_semaphore (), &zero, 1, 0,
				   __ATOMIC_RELAXED, __ATOMIC_RELAXED))
    {
      if (in_usr_mode ())
	bkl_lock_core0 (1);
      return 1;
    }
  /* Held already.  Usually with the lock too, and then nothing to do.
     But signal code raises the semaphore without the lock (in SVC mode):
     then this is the outermost hold that has the lock, so it takes its own
     level of the semaphore, and its caller's return is diverted to let go
     of both (review).  */
  if (bkl.owner == BKL_CORE0 || !in_usr_mode ())
    return 0;
  int sem = __atomic_add_fetch (work_semaphore (), 1, __ATOMIC_RELAXED);
  bkl_lock_core0 (sem);
  return 1;
}

/* 1 if a core-0 thread missed a switch while held (_ints.s then
   yields, as before).  */
int
__ul_bkl_unprotect_slow (void)
{
  pthread_t aux = aux_self ();
  if (aux)
    {
      bkl_unlock_aux (aux);
      return 0;
    }
  int sem = *work_semaphore ();
  bkl_core0_sem_falls (sem - 1);
  __asm__ volatile ("" ::: "memory");
  *work_semaphore () = sem > 0 ? sem - 1 : 0;	/* (0 before: one level) */
  if (sem <= 1 && __ul_global.pthread_callback_missed != 0)
    return 1;
  if (sem <= 1)
    __ul_hold_released_check ();	/* (P161) */
  return 0;
}

/* Whether the calling thread is in a signal handler: never on another
   core (executing_signalhandler is core 0's; review).  */
int
__ul_in_signal_handler (void)
{
  if (__ul_mwc_on && aux_self ())
    return 0;
  return __ul_global.executing_signalhandler != 0;
}

/* How deep the calling thread's hold is (the switcher's semaphore on
   core 0).  */
int
__pthread_held (void)
{
  pthread_t aux = __ul_mwc_on ? aux_self () : NULL;
  if (aux)
    return bkl.owner == (unsigned int) aux ? (int) bkl.count : 0;
  return *work_semaphore ();
}

/* The switcher (core 0, semaphore 0, user mode): take the lock only if
   it's free.  1 if taken, or if there are no aux threads.  */
int
__ul_bkl_try_core0 (void)
{
  if (!__ul_mwc_on)
    return 1;
  unsigned int expected = 0;
  if (__atomic_compare_exchange_n (&bkl.owner, &expected, BKL_CORE0, 0,
				   __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
    {
      bkl.c0_depth = 0;		/* only __ul_bkl_untry_core0 lets go */
      return 1;
    }
  return 0;
}

void
__ul_bkl_untry_core0 (void)
{
  if (__ul_mwc_on && bkl.owner == BKL_CORE0)
    bkl_release ();
}

/* After longjmp on core 0 put the semaphore back to 0: no hold is left,
   so neither is the lock.  */
void
__ul_bkl_after_longjmp (void)
{
  if (__ul_mwc_on && !aux_self ())
    bkl_core0_sem_falls (*work_semaphore ());
}

/* longjmp (_jmp.s) once __ul_mwc_on is set: SIG and HOLD are what
   setjmp kept (executing_signalhandler, and __pthread_held ()).  On core
   0 they go back as before, and the lock goes if no hold is left.  On
   another core the hold is this thread's own: core 0's globals are left
   alone, and any hold taken since setjmp is let go of.  */
void
__ul_jmp_restore (int sig, int hold)
{
  pthread_t aux = aux_self ();
  if (aux)
    {
      if (bkl.owner == (unsigned int) aux && (int) bkl.count > hold)
	{
	  if (hold <= 0)
	    bkl_release ();
	  else
	    bkl.count = hold;
	}
      return;
    }
  __ul_global.executing_signalhandler = sig;
  bkl_core0_sem_falls (hold);	/* before the semaphore (review) */
  *work_semaphore () = hold;
}

/* -------------------------------------------------------------------- */
/* Time on aux threads.  */

/* 2026 (P49): counter ticks to nanoseconds by a multiply and shift, not
   four 64-bit divides (Strada reads the monotonic clock thousands of
   times a second on its workers).  tk_mul is 10^9 * 2^24 / freq,
   rounded, made once (freq never changes); the error is a few parts in
   10^9.  */
static uint32_t tk_mul, tk_freq;

static uint64_t
ticks_to_ns (uint64_t d)
{
  uint32_t f = __ul_mwc.freq;
  /* (A counter under 4 MHz would need a multiplier of more than 32
     bits: divide then, as before.)  */
  if (f < 4000000u)
    return f ? d / f * 1000000000ull + (d % f) * 1000000000ull / f : 0;
  /* 2026 (P94, external audit F-03): tk_mul is published before tk_freq
     (release), and read after it (acquire): another core seeing the new
     tk_freq sees its tk_mul, never 0.  */
  uint64_t m;
  if (__atomic_load_n (&tk_freq, __ATOMIC_ACQUIRE) == f)
    m = __atomic_load_n (&tk_mul, __ATOMIC_RELAXED);
  else
    {
      m = (uint32_t) (((1000000000ull << 24) + f / 2) / f);
      __atomic_store_n (&tk_mul, (uint32_t) m, __ATOMIC_RELAXED);
      __atomic_store_n (&tk_freq, f, __ATOMIC_RELEASE);
    }
  uint32_t lo = (uint32_t) d, hi = (uint32_t) (d >> 32);
  return (((uint64_t) hi * m) << 8) + (((uint64_t) lo * m) >> 24);
}

static uint64_t
ns_to_ticks (uint64_t ns)
{
  uint64_t f = __ul_mwc.freq;
  return ns / 1000000000ull * f + (ns % 1000000000ull) * f / 1000000000ull;
}

/* The monotonic clock (as __ul_monotonic_ns gives it on core 0) on an
   aux thread; 0 on core 0, for the normal way.  */
int
__ul_mwc_monotonic_ns (uint64_t *ns)
{
  if (!__ul_mwc_on || !aux_self ())
    return 0;
  uint64_t c0 = ((uint64_t) rt.cnt0_hi << 32) | rt.cnt0_lo;
  uint64_t c = read_counter ();
  *ns = rt.mono0 + ticks_to_ns (c > c0 ? c - c0 : 0);
  return 1;
}

/* 2026 (P47): the time of day (CLOCK_REALTIME, gettimeofday, time) on an
   aux thread, in nanoseconds since 1970, without a SWI on core 0 for
   every read: the counter's movement since an anchor, a reading of the
   RISC OS clock (OS_Word 14) taken by an aux thread and kept for 10 s.
   Each read used to be a SWI carried out on core 0, waiting for the
   task's turn there: WebKit reads the time of day several times a frame
   and for every timed wait (Strada, 6 Dec).  The anchor's two words are
   published under a sequence count.  1 if done; 0 on core 0, or if the
   clock can't be read.  */
static volatile unsigned int rt_seq;
static uint64_t rt_anchor_mono;
static int64_t rt_anchor_unix;
#define RT_ANCHOR_AGE 10000000000ull

int
__ul_mwc_realtime_ns (int64_t *out)
{
  uint64_t now;
  if (!__ul_mwc_on || !__ul_mwc_monotonic_ns (&now))
    return 0;
  unsigned int s1 = __atomic_load_n (&rt_seq, __ATOMIC_ACQUIRE);
  if ((s1 & 1) == 0)
    {
      uint64_t m = rt_anchor_mono;
      int64_t u = rt_anchor_unix;
      __atomic_thread_fence (__ATOMIC_ACQUIRE);
      if (__atomic_load_n (&rt_seq, __ATOMIC_RELAXED) == s1 && m != 0
	  && now >= m && now - m < RT_ANCHOR_AGE)
	{
	  *out = u + (int64_t) (now - m);
	  return 1;
	}
    }
  /* A new anchor: the clock as core 0 reads it, taken as at the middle of
     the forwarded call.  */
  unsigned int buf[2];
  buf[0] = 3;
  if (_kernel_osword (14, (int *) buf) < 0)
    return 0;
  uint64_t after;
  if (!__ul_mwc_monotonic_ns (&after))
    return 0;
  int64_t u = __cvt_riscos_time_csec (((int64_t) (buf[1] & 0xFF) << 32)
				      + buf[0]) * 10000000;
  uint64_t m = now + (after - now) / 2;
  unsigned int s = __atomic_load_n (&rt_seq, __ATOMIC_RELAXED);
  if ((s & 1) == 0
      && __atomic_compare_exchange_n (&rt_seq, &s, s + 1, 0,
				      __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
    {
      rt_anchor_mono = m;
      rt_anchor_unix = u;
      __atomic_store_n (&rt_seq, s + 2, __ATOMIC_RELEASE);
    }
  *out = u + (int64_t) (after - m);
  return 1;
}

/* OS_ReadMonotonicTime (centiseconds, what clock () gives) on an aux
   thread, from MWC_Info's anchor; 0 on core 0.  */
int
__ul_mwc_clock (clock_t *cs)
{
  if (!__ul_mwc_on || !aux_self ())
    return 0;
  uint64_t s = ((uint64_t) __ul_mwc.cnt_hi << 32) | __ul_mwc.cnt_lo;
  uint64_t c = read_counter ();
  uint64_t d = c > s ? c - s : 0;
  *cs = (clock_t) (__ul_mwc.cs
		   + (uint32_t) (d / __ul_mwc.freq * 100
				 + (d % __ul_mwc.freq) * 100 / __ul_mwc.freq));
  return 1;
}

/* The counter value at clock () value CS.  */
static uint64_t
clock_to_ticks (clock_t cs)
{
  uint64_t s = ((uint64_t) __ul_mwc.cnt_hi << 32) | __ul_mwc.cnt_lo;
  /* +1: the switcher times a wait out once clock () is past condtimeout
     (review).  */
  int32_t d = (int32_t) ((uint32_t) cs + 1 - __ul_mwc.cs);
  if (d <= 0)
    return s;
  return s + (uint64_t) (uint32_t) d / 100 * __ul_mwc.freq
	 + (uint64_t) ((uint32_t) d % 100) * __ul_mwc.freq / 100;
}

/* P20: a condition wait's deadline ABSTIME (on CLOCK_ID) in counter
   ticks, to the microsecond, so a 1 ms timed wait lasts about 1 ms rather
   than the 1-2 centiseconds condtimeout gives.  0 while MWC isn't in use
   (no counter): condtimeout alone, as before.  */
uint64_t
__ul_mwc_deadline_ticks (clockid_t clock_id, const struct timespec *abstime)
{
  struct timespec now;
  if (!__ul_mwc_on || clock_gettime (clock_id, &now) != 0)
    return 0;
  uint64_t c = now_ticks ();
  if (c == 0)
    return 0;
  int64_t secs = (int64_t) abstime->tv_sec - now.tv_sec;
  long nsecs = abstime->tv_nsec - now.tv_nsec;
  if (nsecs < 0)
    {
      secs--;
      nsecs += 1000000000L;
    }
  if (secs < 0)
    return c;
  if (secs > 10000000)		/* (as cond_deadline: 115 days at most) */
    secs = 10000000, nsecs = 0;
  return c + ns_to_ticks ((uint64_t) secs * 1000000000ull + nsecs);
}

/* Whether THREAD (in a timed condition wait) has passed its mwc_deadline:
   core 0's switcher, for each such thread it looks at.  */
int
__ul_mwc_timed_out (pthread_t thread)
{
  uint64_t d = thread->mwc_deadline;
  if (!__ul_mwc_on || d == 0)
    return 0;
  uint64_t c = now_ticks ();
  return c != 0 && c >= d;
}

/* Sleep NS nanoseconds on an aux thread (signals aren't delivered to aux
   threads, so it isn't cut short).  0 on core 0.  */
int
__ul_mwc_sleep_ns (uint64_t ns)
{
  if (!__ul_mwc_on || !aux_self ())
    return 0;
  uint64_t deadline = read_counter () + ns_to_ticks (ns);
  volatile int word = 0;
  /* (P156) Not owning the big lock while asleep: let go of only at a
     depth of 1 (the sleep ends by itself anyway).  */
  pthread_t self = aux_self ();
  struct bkl_sleep held;
  bkl_drop_for_sleep (self, (unsigned int) __builtin_return_address (0),
		      1, &held);
  while (read_counter () < deadline)
    if (futex_wait (&word, 0, (uint32_t) deadline,
		    (uint32_t) (deadline >> 32)) == FUTEX_TIMEDOUT)
      break;
  bkl_take_after_sleep (self, &held);
  return 1;
}

/* 2026 (P179, from Strada): select () on an aux thread slept 1 to 10 ms
   between its looks at the descriptors, so what another thread wrote to an
   eventfd or a pipe (GLib's wake-up: WebKit's compositor and Web Workers
   wait in one) was seen up to 10 ms late.  Those writes are counted here,
   and end the sleep.  Either the writer sees the sleeper or the sleeper
   sees the new count (both sequentially consistent).  A thread that ends
   in its sleep leaves fd_sleepers one too high: only a needless wake.  */
static volatile int fd_event, fd_pipe_event;
static volatile unsigned int fd_sleepers;

int
__ul_mwc_fd_events (int *pipes)
{
  /* The pipes' last (it's counted first): a write between the two is then
     either looked at now or ends the sleep, and never missed.  */
  int events = __atomic_load_n (&fd_event, __ATOMIC_SEQ_CST);
  *pipes = __atomic_load_n (&fd_pipe_event, __ATOMIC_SEQ_CST);
  return events;
}

void
__ul_mwc_fd_event (int pipe)
{
  if (!__ul_mwc_on)
    return;
  if (pipe)
    __atomic_fetch_add (&fd_pipe_event, 1, __ATOMIC_SEQ_CST);
  __atomic_fetch_add (&fd_event, 1, __ATOMIC_SEQ_CST);
  if (__atomic_load_n (&fd_sleepers, __ATOMIC_SEQ_CST))
    (void) futex_wake (&fd_event, 0x7FFFFFFF);
}

int
__ul_mwc_fd_sleep (int seen, uint64_t ns)
{
  pthread_t self = __ul_mwc_on ? aux_self () : NULL;
  if (self == NULL)
    return 0;
  uint64_t deadline = read_counter () + ns_to_ticks (ns);
  struct bkl_sleep held;	/* (P156, as __ul_mwc_sleep_ns) */
  bkl_drop_for_sleep (self, (unsigned int) __builtin_return_address (0),
		      1, &held);
  __atomic_fetch_add (&fd_sleepers, 1, __ATOMIC_SEQ_CST);
  while (__atomic_load_n (&fd_event, __ATOMIC_SEQ_CST) == seen
	 && read_counter () < deadline)
    if (futex_wait (&fd_event, seen, (uint32_t) deadline,
		    (uint32_t) (deadline >> 32)) == FUTEX_TIMEDOUT)
      break;
  __atomic_fetch_sub (&fd_sleepers, 1, __ATOMIC_SEQ_CST);
  bkl_take_after_sleep (self, &held);
  return 1;
}

/* (P137) The counter NS nanoseconds from now (signal/sleep.c: a core-0
   thread's sleep, as a timed wait to the microsecond); 0 while MWC isn't
   in use, or the counter can't be read.  */
uint64_t
__ul_mwc_ticks_after_ns (uint64_t ns)
{
  if (!__ul_mwc_on)
    return 0;
  uint64_t c = now_ticks ();
  return c == 0 ? 0 : c + ns_to_ticks (ns);
}

/* -------------------------------------------------------------------- */
/* Waits.  */

/* On an aux thread: tell core 0 something may let one of its threads go
   on (P19).  */
static void
core0_signal (void)
{
  __atomic_fetch_add (&core0_poll, 1, __ATOMIC_SEQ_CST);
  if (__atomic_load_n (&core0_sleeping, __ATOMIC_SEQ_CST))
    (void) futex_wake (&core0_poll, 0x7FFFFFFF);
}

static inline int
core0_can_sleep (void)
{
  return __ul_mwc_on && __ul_mwc.level >= 5;
}

/* On core 0: sleep until an aux thread signals (core0_signal) or any
   interrupt, unless BUSY (called again after core0_sleeping is set, so a
   signal in between isn't lost) says there's something to do.  BUSY may
   give a deadline in counter ticks (P20), passed to MWC_Core0Wait.  */
static void
core0_sleep (int (*busy) (uint64_t *))
{
  uint64_t deadline = 0;
  __atomic_store_n (&core0_sleeping, 1, __ATOMIC_SEQ_CST);
  unsigned int v = __atomic_load_n (&core0_poll, __ATOMIC_SEQ_CST);
  if (!busy (&deadline))
    {
      __ul_mwc_core0_sleeps++;
      (void) _swix (MWC_SWI (MWC_Core0Wait), _INR(0,3), &core0_poll, v,
		    (uint32_t) deadline, (uint32_t) (deadline >> 32));
    }
  __atomic_store_n (&core0_sleeping, 0, __ATOMIC_SEQ_CST);
}

/* THREAD can run again (it waited for a mutex, condition, semaphore or
   join).  With the hold taken.  */
void
__pthread_wake (pthread_t thread)
{
  /* Release: what the waker wrote before (a result, a join's ret) is
     seen by the woken thread once it sees the state (review).  */
  __atomic_store_n ((volatile int *) &thread->state, STATE_RUNNING,
		    __ATOMIC_RELEASE);
  if (thread->mwc_aux)
    (void) futex_wake ((volatile void *) &thread->state, 1);
  else if (__ul_mwc_on && aux_self ())
    core0_signal ();		/* (P19: a core-0 thread, from an aux one) */
}

/* A condition (or semaphore) wait has reached its deadline: take THREAD
   off the condition's list and let it run, with 'cond' cleared to say so
   (pthread_cond_timedwait).  With the hold taken.  */
void
__pthread_cond_timeout (pthread_t thread)
{
  pthread_cond_t *cond = thread->cond;
  thread->state = STATE_RUNNING;
  if (cond != NULL)
    {
      if (cond->waiting == thread)
	cond->waiting = thread->nextwait;
      else
	{
	  pthread_t t = cond->waiting;
	  while (t && t->nextwait && t->nextwait != thread)
	    t = t->nextwait;
	  if (t && t->nextwait)
	    t->nextwait = t->nextwait->nextwait;
	}
    }
  thread->cond = NULL;
}

/* Wait, with nothing held, until the calling thread's state (set to a
   waiting state with the hold taken) is changed by whoever wakes it, or
   for STATE_COND_TIMED_WAIT until condtimeout (an __ul_clock_os ()
   value, P69).  On core 0, a yield: the switcher runs this thread again
   only once it's runnable.  */
void
__pthread_block (void)
{
  pthread_t self = __ul_mwc_on ? aux_self () : NULL;
  if (self == NULL)
    {
      pthread_yield ();
      __atomic_thread_fence (__ATOMIC_ACQUIRE);
      return;
    }
  int st = self->state;
  uint64_t deadline = 0;
  if (st == STATE_COND_TIMED_WAIT)
    deadline = self->mwc_deadline ? self->mwc_deadline	/* (P20) */
	       : clock_to_ticks (self->condtimeout);
  /* (P156) Not owning the big lock while asleep: this wait is for
     another thread, which may need it.  */
  struct bkl_sleep held;
  bkl_drop_for_sleep (self, (unsigned int) __builtin_return_address (0),
		      ~0u, &held);
  unsigned int runs = 0;
  while (self->state == st && st != STATE_RUNNING)
    {
      const _kernel_oserror *err = NULL;
      int r = futex_wait_err ((volatile void *) &self->state, st,
			      (uint32_t) deadline, (uint32_t) (deadline >> 32),
			      &err);
      blk_note (r, err);
      if (r == FUTEX_TIMEDOUT)
	{
	  bkl_take_after_sleep (self, &held);
	  __pthread_disable_ints ();
	  if (self->state == st)
	    __pthread_cond_timeout (self);
	  __pthread_enable_ints ();
	  return;
	}
      /* 2026 (P45): a wait that didn't sleep: an error (it shouldn't
	 happen), the word unreadable (3), or the value different (1) while
	 the state reads the same.  Strada's GLib "gmain" thread (6 Dec)
	 went round this loop for good, a worker core busy, between
	 FutexWait and Yield.  Yield after an error or an unreadable word,
	 and after 64 rounds in a row that didn't sleep; then, past 4096,
	 sleep 1 ms with a deadline as well, in case only waits without
	 one fail.  The counts and the first error go in UnixLib$LockStats'
	 file.  */
      if (r == 0)
	runs = 0;
      else if (r < 0 || r == 3 || ++runs >= 64)
	{
	  mwc_yield ();
	  if (++runs >= 4096)
	    (void) __ul_mwc_sleep_ns (1000000);
	}
    }
  bkl_take_after_sleep (self, &held);
  __atomic_thread_fence (__ATOMIC_ACQUIRE);
}

/* pthread_yield on an aux thread: MWC_Yield (_yield.s).  1 if done.  */
int
__ul_mwc_yield_if_aux (void)
{
  if (!__ul_mwc_on || !aux_self ())
    return 0;
  mwc_yield ();
  return 1;
}

/* -------------------------------------------------------------------- */
/* Thread life.  */

static void
aux_unlink (pthread_t t)
{
  for (pthread_t *p = &aux_list; *p; p = &(*p)->mwc_next)
    if (*p == t)
      {
	*p = t->mwc_next;
	break;
      }
  t->mwc_next = NULL;
}

/* Give back an ended aux thread: MWC's record, its stack, its node.  */
static void
aux_free (pthread_t t)
{
  trace ("ThreadFree", (unsigned) t, t->mwc_handle);
  if (t->mwc_handle)
    (void) _swix (MWC_SWI (MWC_ThreadFree), _IN(0), t->mwc_handle);
  trace ("ThreadFree done", (unsigned) t, 0);
  t->mwc_handle = 0;
  /* Unmapped once the thread has ended: the kernel's TLB maintenance
     reaches every core (MWC, answering our review).  */
  __ul_mwc_free_stack (t);
  __pthread_disable_ints ();
  aux_unlink (t);
  t->magic = 0;
  t->mwc_aux = 0;
  __ul_tcache_release_unlocked (t);	/* (P39) */
  free_unlocked (__ul_global.malloc_state, t);
  __pthread_enable_ints ();
}

/* Free detached aux threads that have ended.  */
void
__ul_mwc_reap (void)
{
  if (!__ul_mwc_on)
    return;
  for (;;)
    {
      pthread_t found = NULL;
      __pthread_disable_ints ();
      for (pthread_t t = aux_list; t; t = t->mwc_next)
	if (t->mwc_zombie && t->mwc_state != NULL && MWC_ENDED (*t->mwc_state)
	    && (*t->mwc_state != 5 || t->mwc_exited == 2))
	  {
	    found = t;
	    aux_unlink (t);
	    break;
	  }
      __pthread_enable_ints ();
      if (found == NULL)
	return;
      aux_free (found);
    }
}

/* MWC takes a name of at most 15 characters (level 3).  */
static void
short_name (char *out, const char *name)
{
  int i = 0;
  while (i < 15 && name[i] >= ' ')
    {
      out[i] = name[i];
      i++;
    }
  out[i] = '\0';
}

static void
aux_entry (pthread_t self)
{
  pthread_exit (self->start_routine (self->arg));
}

/* Make THREAD (a node from __pthread_new_node, with stack_size, the
   detach state, start_routine and arg set) an aux thread and start it.
   0 started; EAGAIN no memory or MWC refused (from an aux thread); -1
   from core 0 when an ordinary thread should be made instead (THREAD is
   then untouched apart from its stack fields, which are cleared).  */
int
__ul_mwc_start_thread (pthread_t thread)
{
  pthread_t from_aux = aux_self ();
  /* (P100) In UnixLib's mmap area if the program asks (the guard size
     was put in own_stack_guard by pthread_create).  */
  int made = __ul_own_stack (thread, thread->own_stack_guard);
  if (made < 0)
    made = __ul_mwc_new_stack (thread);
  if (made <= 0)
    return (made == 0 || from_aux) ? EAGAIN : -1;

  thread->mwc_aux = 1;
  thread->mwc_handle = 0;
  thread->mwc_state = NULL;
  thread->mwc_exited = 0;
  thread->mwc_zombie = 0;

  __pthread_disable_ints ();
  thread->mwc_next = aux_list;
  aux_list = thread;
  __ul_global.pthread_num_running_threads++;
  __pthread_enable_ints ();

  int handle;
  unsigned int sp = ((unsigned int) thread->mmap_stack + thread->mmap_len)
		    & ~7u;
  /* Interface level 3 (MWC 0.04): the thread's name, and on this core its
     creator as the parent tag (MWC knows an aux creator itself), for
     MWC's monitor.  The name is ended by its NUL (a control
     character).  */
  int flags = 0, parent = 0;
  char name[16];
  short_name (name, thread->name);
  if (__ul_mwc.level >= 3)
    {
      flags = 2;
      if (!from_aux)
	{
	  flags |= 1;
	  parent = (int) __pthread_running_thread;
	}
    }
  /* (P162) Read before it starts: a detached thread could end and be
     freed before ThreadCreate returns.  */
  int prio = thread->__param.sched_priority;
  trace ("ThreadCreate", (unsigned) thread, sp);
  if (_swix (MWC_SWI (MWC_ThreadCreate), _INR(0,6) | _OUT(0),
	     (int) aux_entry, (int) thread, sp, flags, (int) thread,
	     parent, name, &handle) != NULL)
    {
      __pthread_disable_ints ();
      aux_unlink (thread);
      __ul_global.pthread_num_running_threads--;
      __pthread_enable_ints ();
      __ul_mwc_free_stack (thread);
      thread->mwc_aux = 0;
      return from_aux ? EAGAIN : -1;
    }

  /* (P162) Its priority, straight away (MWC doesn't inherit one).  With
     the handle, never 0, which from core 0 is an error; if the thread
     has already ended, MWC says so and that's no matter.  */
  if (prio != 0 && __ul_mwc.level >= 16)
    (void) _swix (MWC_SWI (MWC_SetPriority), _INR(0,1), handle, prio);

  volatile int *state = NULL;
  trace ("ThreadCreate done", (unsigned) thread, handle);
  (void) _swix (MWC_SWI (MWC_ThreadInfo), _IN(0) | _OUT(8), handle, &state);
  trace ("ThreadInfo done", (unsigned) state, state ? *state : 0);
  __pthread_disable_ints ();
  thread->mwc_handle = handle;
  thread->mwc_state = state;
  __pthread_enable_ints ();
  return 0;
}

/* 2026 (P162, from Multicore, 21 Dec): thread priorities, MWC 1.17
   (interface level 16).  Only threads on the worker cores have one: MWC
   runs the highest ready one there, and one passed over 16 times runs
   once, so none starves.  Threads on core 0 keep UnixLib's round robin,
   whatever their recorded priority (a busy high one could otherwise stop
   the Wimp_Poll loop on a single core).  Whether priorities exist: MWC
   level 16 with at least one worker core, and only once the program
   uses MWC (its first thread on a worker core has been made: MWC is
   looked for at the first clock read too, so "asked" isn't enough).  So
   a program that runs on one core sees no priorities at all (range 0..0,
   only 0 accepted), and nothing here looks for MWC (mwctest's "looked
   for only when asked").  */
int
__ul_mwc_prio_known (void)
{
  return __ul_mwc_on && __ul_mwc.present && __ul_mwc.level >= 16;
}

/* Set (SET 1, *PRIO given) or read (SET 0, *PRIO given back) THREAD's
   priority in MWC.  0 done; ESRCH MWC no longer has the thread; EINVAL
   another error; -1 THREAD isn't on a worker core, or there are no
   priorities (nothing done).  */
int
__ul_mwc_priority (pthread_t thread, int set, int *prio)
{
  if (!__ul_mwc_on || !thread->mwc_aux || !__ul_mwc_prio_known ())
    return -1;
  /* r0 = 0 only for an aux thread itself (from core 0 it's an error).  */
  pthread_t self = aux_self ();
  int handle = thread == self ? 0 : thread->mwc_handle;
  if (thread != self && handle == 0)
    return -1;
  int old = 0;
  const _kernel_oserror *e
    = _swix (MWC_SWI (MWC_SetPriority), _INR(0,1) | _OUT(0), handle,
	     set ? *prio : (int) 0x80000000, &old);
  if (e != NULL)
    return (e->errnum & 0xFFFFFF) == 0x824408 ? ESRCH : EINVAL;
  if (!set)
    *prio = old;
  return 0;
}

/* pthread_setname_np on an aux thread (P18): tell MWC too (level 3).  */
void
__ul_mwc_set_name (pthread_t thread)
{
  if (!__ul_mwc_on)
    return;
  /* 2026 (P169, from Strada): a thread may name itself before its creator
     has stored its handle: 0 is the calling thread, as in
     __ul_mwc_priority.  */
  int self = thread == aux_self ();
  if (thread->mwc_aux && (self || thread->mwc_handle != 0)
      && __ul_mwc.level >= 3)
    {
      char name[16];
      short_name (name, thread->name);
      (void) _swix (MWC_SWI (MWC_SetThreadName), _INR(0,1),
		    self ? 0 : thread->mwc_handle, name);
    }
}

/* pthread_exit on an aux thread.  */
void
__ul_mwc_pthread_exit (pthread_t self, void *status)
{
  __pthread_disable_ints ();
  self->state = STATE_CLEANUP;
  __pthread_enable_ints ();

  __pthread_cleanup_callhandlers ();
  __pthread_key_calldestructors ();
  __pthread_exit ();

  __pthread_disable_ints ();
  self->ret = status;
  self->mwc_exited = 1;
  if (self->detachstate == PTHREAD_CREATE_DETACHED)
    self->mwc_zombie = 1;
  if (--__ul_global.pthread_num_running_threads == 0)
    rt.last_status = (int) status;
  /* P19: a core-0 joiner waits as a blocked thread: let it go (it then
     waits the few microseconds until MWC's state word says ended).  */
  if (self->joined != NULL && !self->joined->mwc_aux)
    __pthread_wake (self->joined);
  __pthread_enable_ints ();
  core0_signal ();		/* (a thread fewer: main_waits, the idle thread) */

  /* Just in case a hold was left (a longjmp out of one, say).  */
  if (bkl.owner == (unsigned int) self)
    bkl_release ();
  mwc_thread_exit ();
}

/* 2026 (P115, Octave's gap 27): whether MWC no longer knows thread T.
   At Wimp_CloseDown (and Service_NewApplication) MWC ends a task's
   threads and frees their records, state words included: a join after
   that (OpenBLAS's library destructor, at exit) watched freed memory and
   waited for ever on core 0, which froze the desktop.  MWC_ThreadInfo
   gives an error for a thread it doesn't know.  */
static int
mwc_thread_gone (pthread_t t)
{
  int state;
  return t->mwc_handle == 0
	 || _swix (MWC_SWI (MWC_ThreadInfo), _IN(0) | _OUT(0), t->mwc_handle,
		   &state) != NULL;
}

/* 2026 (P185, from Multicore): aux thread T has ended (killed, or gone,
   if KILLED) without going through pthread_exit: a bare OS_Exit, which
   MWC makes the end of the thread, or MWC_Kill.  Do what pthread_exit
   would have: count it out, and wake a core-0 thread joining it, which
   waited for ever and stopped the desktop.  With the hold taken; not for
   a fault (handle_faults).  */
static void
aux_ended_early (pthread_t t, int killed)
{
  if (t->mwc_exited)
    return;
  t->mwc_exited = 1;
  t->ret = killed ? PTHREAD_CANCELED : NULL;
  if (t->detachstate == PTHREAD_CREATE_DETACHED)
    t->mwc_zombie = 1;
  if (__ul_global.pthread_num_running_threads > 0)
    __ul_global.pthread_num_running_threads--;
  if (t->joined != NULL && !t->joined->mwc_aux
      && t->joined->state == STATE_JOIN)
    __pthread_wake (t->joined);
}

/* On core 0, from the idle thread: look for such threads, but only while
   something here waits for one (a join, or the main thread after its
   pthread_exit).  MWC is asked, rather than its state word read: the word
   is gone after Wimp_CloseDown.  */
static void
find_ended_early (void)
{
  __pthread_disable_ints ();
  for (pthread_t t = aux_list; t; t = t->mwc_next)
    {
      int state = 0;
      if (t->mwc_exited || t->mwc_handle == 0
	  || !(rt.main_waits
	       || (t->joined != NULL && !t->joined->mwc_aux
		   && t->joined->state == STATE_JOIN))
	  || __atomic_load_n (&t->mwc_fault_rec, __ATOMIC_ACQUIRE))
	continue;
      if (_swix (MWC_SWI (MWC_ThreadInfo), _IN(0) | _OUT(0), t->mwc_handle,
		 &state) != NULL)
	aux_ended_early (t, 1);
      else if (state == 3 || state == 4)
	aux_ended_early (t, state == 4);
    }
  __pthread_enable_ints ();
}

/* pthread_join for an aux thread TOJOIN, already checked and marked as
   joined by the caller.  */
int
__ul_mwc_join (pthread_t tojoin, void **status)
{
  pthread_t self = aux_self ();
  volatile int *st = tojoin->mwc_state;
  int v;
  unsigned int start = 0;
  trace ("join", (unsigned) tojoin, st ? *st : 0xFFFFFFFF);
  if (st == NULL)		/* MWC_ThreadInfo failed when it was made */
    return ESRCH;
  for (;;)
    {
      /* (P115) Gone: ended by MWC with its record (and its state word)
	 freed.  As it ended: by pthread_exit if it got that far (its
	 value is in its node), else as if cancelled.  Its handle may be
	 another thread's now, so it is forgotten, not freed.  */
      if (mwc_thread_gone (tojoin))
	{
	  v = tojoin->mwc_exited ? 3 : 4;
	  trace ("join: gone", (unsigned) tojoin, v);
	  __pthread_disable_ints ();
	  tojoin->mwc_handle = 0;
	  tojoin->mwc_state = NULL;
	  __pthread_enable_ints ();
	  break;
	}
      if (MWC_ENDED (v = *st))
	break;
      if (self)
	{
	  /* MWC wakes waiters on the state word when the thread ends; a
	     deadline as well, in case (review).  */
	  uint64_t d = read_counter () + __ul_mwc.freq / 100;
	  struct bkl_sleep held;	/* (P156) */
	  bkl_drop_for_sleep (self, (unsigned int)
			      __builtin_return_address (0), ~0u, &held);
	  (void) futex_wait (st, v, (uint32_t) d, (uint32_t) (d >> 32));
	  bkl_take_after_sleep (self, &held);
	}
      else
	{
	  /* P19: wait as a blocked thread until the aux thread has been
	     through pthread_exit (it wakes this one), instead of spinning;
	     after that, MWC's state word follows within microseconds.  */
	  __pthread_disable_ints ();
	  pthread_t me = __pthread_running_thread;
	  int block = !tojoin->mwc_exited && !MWC_ENDED (*st);
	  if (block)
	    me->state = STATE_JOIN;
	  __pthread_enable_ints ();
	  if (block)
	    __pthread_block ();
	  else
	    {
	      core0_report_wait (&start, core0_let_callbacks_run (),
				 "an aux thread to end", (unsigned int) tojoin);
	      pthread_yield ();
	    }
	}
    }
  __atomic_thread_fence (__ATOMIC_ACQUIRE);
  /* (P92) It ended after a fault handed to it: as a fault.  */
  if (__atomic_load_n (&tojoin->mwc_fault_rec, __ATOMIC_ACQUIRE))
    v = 5;
  trace ("join: ended", (unsigned) tojoin, v);
  if (status != NULL)
    *status = v == 3 ? tojoin->ret : (v == 4 ? PTHREAD_CANCELED : NULL);
  if (v == 5)
    {
      /* It faulted: leave it for the fault report (which ends the
	 program); the reaper frees it after (review).  */
      __pthread_disable_ints ();
      tojoin->mwc_zombie = 1;
      __pthread_enable_ints ();
      if (!self)
	handle_faults ();
      return 0;
    }
  __pthread_disable_ints ();
  aux_ended_early (tojoin, v == 4);	/* (P185) */
  __pthread_enable_ints ();
  aux_free (tojoin);
  return 0;
}

/* pthread_detach for an aux thread, with the hold taken.  */
void
__ul_mwc_detach (pthread_t thread)
{
  if (thread->mwc_exited)
    thread->mwc_zombie = 1;
}

/* -------------------------------------------------------------------- */
/* Exits and signals from aux threads, acted on by core 0.  */

static void __attribute__ ((noreturn))
park_for_ever (void)
{
  pthread_t self = aux_self ();
  if (self && bkl.owner == (unsigned int) self)
    bkl_release ();
  for (;;)
    (void) futex_wait (&rt.park_word, 0, 0, 0);
}

/* P22: with MWC 0.09 (level 7) a program can give MWC a "forward word"
   (MWC_SetForwardWord) that is set when an aux thread forwards a SWI, so
   a Wimp program's pump thread can use it as Wimp_Poll's poll word.
   Exits and signals from aux threads reach core 0 another way, so make
   one forwarded SWI for them too: the word is set, and core 0 looks.  */
static void
forward_nudge (void)
{
  if (__ul_mwc.level >= 7)
    (void) _swix (OS_ReadMonotonicTime, 0);
}

/* exit (HOW 1) or _exit (HOW 2) on an aux thread: core 0 does it (an aux
   thread can't end the program), and this thread waits to be stopped
   with the rest.  Returns on core 0.  */
/* 2026 (P28): the heap grew the wimpslot from an aux thread (Wimp_SlotSize
   forwarded to core 0).  MWC didn't map the new memory for the worker:
   the first touch of it was a translation fault, which MWC 0.14 doesn't
   retry (riscos-mesa's GL thread on a worker, 3 Dec: sysmalloc, FSR &807).
   Ask MWC to re-capture the task's slot (MWC_Refresh, also forwarded)
   before the new memory is used.  An error is ignored: the old behaviour.  */
void
__ul_mwc_slot_grown (void)
{
  if (__ul_mwc_on && aux_self ())
    (void) _swix (MWC_SWI (MWC_Refresh), 0);
}

void
__ul_mwc_exit_if_aux (int how, int status)
{
  if (!__ul_mwc_on || !aux_self ())
    return;
  rt.exit_status = status;
  __atomic_store_n (&rt.exit_req, how, __ATOMIC_SEQ_CST);
  core0_signal ();
  forward_nudge ();
  park_for_ever ();
}

/* A signal raised on an aux thread is raised by core 0 (its handlers and
   default actions run there).  1 if forwarded.  */
int
__ul_mwc_forward_signal (int sig)
{
  if (!__ul_mwc_on || !aux_self ())
    return 0;
  /* (0 means "deliver what's pending": nothing is, on an aux thread.)  */
  if (sig > 0 && sig < 32)
    {
      __atomic_fetch_or (&rt.fwd_sigs, 1u << sig, __ATOMIC_SEQ_CST);
      core0_signal ();
      forward_nudge ();
    }
  return 1;
}

static const char *
fault_name (int kind)
{
  switch (kind)
    {
    case 1: return "undefined instruction";
    case 3: return "prefetch abort";
    case 4: return "data abort";
    case 6: return "SWI from Thumb code";
    default: return "fault";
    }
}


/* 2026 (P92, the OpenJDK port): MWC 0.45 (level 14) hands a fault of an
   aux thread to the thread itself: it writes a fault block below the
   thread's sp (+0 kind 1 undefined, 3 prefetch abort, 4 data abort; +4
   FSR; +8 FAR; +12 pc; +16 r0-r15; +80 CPSR; +84 FPSCR; +88 D0-D31) and
   goes on at __ul_mwc_fault_entry with r0 the block, r1 the handle, sp
   the block.  The program's SIGSEGV (aborts) or SIGILL handler then runs
   on that thread with the block as its context, as on core 0 (P87); if
   it moved arm_pc, MWC_ResumeContext carries on there with the
   registers it left.  Otherwise (no handler, SIG_IGN, blocked with
   pthread_sigmask, more than 16 nested, or the pc not moved) the thread
   records the fault and ends, and core 0 reports it and raises the
   signal as before (handle_faults, P91).  A fault in the handler comes
   back here with a new block below (nested).  */
__asm__ (
"	.text\n"
"	.arm\n"
"	.align	2\n"
"	.global	__ul_mwc_fault_entry\n"
"	.hidden	__ul_mwc_fault_entry\n"
"	.type	__ul_mwc_fault_entry, %function\n"
"__ul_mwc_fault_entry:\n"
"	ldr	r9, [r0, #52]\n"	/* the thread's own r9 and sl */
"	ldr	sl, [r0, #56]\n"
"	mov	fp, #0\n"
"	mov	lr, #0\n"
"	bl	__ul_mwc_worker_fault\n"
"0:	b	0b\n"
"	.size	__ul_mwc_fault_entry, . - __ul_mwc_fault_entry\n");

#define FAULT_NEST_MAX 16

static inline void
mwc_resume_context (unsigned int *blk)
{
  register unsigned int *r0 __asm__ ("r0") = blk;
  register int r12 __asm__ ("ip") = MWC_NUM (MWC_ResumeContext);
  __asm__ volatile ("msr APSR_nzcvq, #0\n\tsvc 0x20071"
		    : "+r" (r0), "+r" (r12)
		    :
		    : "r1", "r2", "r3", "cc", "memory", "lr");
}

/* (P92) Only when asked: UnixLib$MWCFaults "1".  Multicore (10 Dec): MWC
   0.45's level 14 can still hard-lock a Pi 4 under many resumed faults,
   so it isn't used by default.  */
static int
fault_entry_wanted (void)
{
  char buf[8];
  int len = 0;
  if (_swix (OS_ReadVarVal, _INR(0,4) | _OUT(2), "UnixLib$MWCFaults", buf,
	     sizeof (buf) - 1, 0, 3, &len) != NULL
      || len < 0 || len >= (int) sizeof (buf))
    return 0;
  buf[len] = '\0';
  return strcmp (buf, "1") == 0;
}

static void __attribute__ ((noreturn))
worker_fault_end (pthread_t self, const unsigned int *blk, int handle)
{
  /* (review) The forwarded SWI first: once the fault is published core 0
     may act on it and end the task, and this thread mustn't then still
     be waiting on core 0.  */
  forward_nudge ();
  if (self)
    {
      self->mwc_fault_kind = blk[0];
      self->mwc_fault_fsr = blk[1];
      self->mwc_fault_far = blk[2];
      self->mwc_fault_pc = blk[3];
      __atomic_store_n (&self->mwc_fault_rec, 1, __ATOMIC_RELEASE);
      if (bkl.owner == (unsigned int) self)
	bkl_release ();
    }
  fault_word = self ? self->mwc_handle : handle;
  core0_signal ();
  mwc_thread_exit ();
}

extern int __pmp_mmap_holds (const void *addr, size_t len);

void __attribute__ ((used, noreturn))
__ul_mwc_worker_fault (unsigned int *blk, int handle)
{
  pthread_t self = aux_self ();
  int kind = blk[0];
  int signo = kind == 1 ? SIGILL : SIGSEGV;
  unsigned int pc = blk[3];
  unsigned int addr = kind == 4 ? blk[2] : pc;
  struct sigaction *act = &__u->sigstate.actions[signo];
  __sighandler_t h = act->sa_handler;
  /* (review) The handlers running on this thread: those whose blocks are
     above this one.  One left by a siglongjmp out of its handler (no
     resume) is at or below this block: forgotten.  */
  if (self != NULL)
    while (self->mwc_fault_depth > 0
	   && self->mwc_fault_blk[self->mwc_fault_depth - 1] <= blk)
      self->mwc_fault_depth--;
  if (self != NULL && self->mwc_fault_depth < FAULT_NEST_MAX
      && h != SIG_DFL && h != SIG_IGN && h != SIG_ERR
      && !sigismember (&self->blocked, signo))
    {
      if (act->sa_flags & SA_RESETHAND)
	{
	  act->sa_handler = SIG_DFL;
	  act->sa_flags = SA_RESTART;
	  sigemptyset (&act->sa_mask);
	}
      struct sigcontext uc;
      siginfo_t si;
      memset (&uc, 0, sizeof (uc));
      memset (&si, 0, sizeof (si));
      memcpy (&uc.arm_r0, blk + 4, 16 * 4);
      uc.arm_cpsr = blk[20];
      uc.fault_address = addr;
      si.si_signo = signo;
      si.si_code = signo == SIGILL ? ILL_ILLOPC
		   : __pmp_mmap_holds ((const void *) addr, 1) ? SEGV_ACCERR
		   : SEGV_MAPERR;
      si.si_pid = __ul_global.sulproc->pid;
      si.si_addr = (void *) addr;
      self->mwc_fault_blk[self->mwc_fault_depth++] = blk;
      ((void (*) (int, siginfo_t *, void *)) h) (signo, &si, &uc);
      self->mwc_fault_depth--;
      if (uc.arm_pc != pc)
	{
	  /* A new pc with bit 0 set is Thumb code (as on Linux).  */
	  if (uc.arm_pc & 1)
	    {
	      uc.arm_pc &= ~1ul;
	      uc.arm_cpsr |= 0x20;
	    }
	  memcpy (blk + 4, &uc.arm_r0, 16 * 4);
	  blk[20] = uc.arm_cpsr;
	  mwc_resume_context (blk);
	  /* Only if MWC couldn't: end as before.  */
	}
    }
  worker_fault_end (self, blk, handle);
}

/* Faulted aux threads: say which, then raise the signal for the first on
   this (core-0) thread; by default that ends the program.  */
static void
handle_faults (void)
{
  int sig = 0, sig_kind = 0;
  unsigned int sig_pc = 0, sig_far = 0;
  char buf[160];

  /* 2026 (P182, from riscos-ffmpeg): the word may be here before the rest.
     MWC writes it first, and only then makes the thread's state 5; and a
     thread that faults as it starts may do so before __ul_mwc_start_thread
     has stored its handle.  Such a fault was forgotten: nothing was said,
     and a program that waited for the thread stopped the desktop.  EARLY:
     put the word back, and look again.  */
  const int word = __atomic_exchange_n (&fault_word, 0, __ATOMIC_SEQ_CST);
  int early = 0, met = 0;
  __pthread_disable_ints ();
  for (pthread_t t = aux_list; t; t = t->mwc_next)
    {
      int state = 0, kind, fsr, far, pc;
      if (t->mwc_handle == 0)
	early = 1;		/* perhaps this one: unless WORD is met */
      if (t->mwc_handle != 0 && t->mwc_handle == word)
	met = 1;
      if (t->mwc_handle == 0 || t->mwc_exited == 2)
	continue;
      if (__atomic_load_n (&t->mwc_fault_rec, __ATOMIC_ACQUIRE))
	{
	  /* (P92) It had its fault handed to it, and is ending: its own
	     record (it may not have ended yet).  */
	  kind = t->mwc_fault_kind, fsr = t->mwc_fault_fsr;
	  far = t->mwc_fault_far, pc = t->mwc_fault_pc;
	}
      else if (_swix (MWC_SWI (MWC_ThreadInfo), _IN(0) | _OUT(0) | _OUTR(2,5),
		      t->mwc_handle, &state, &kind, &fsr, &far, &pc) != NULL)
	continue;
      else if (state != 5)
	{
	  if (t->mwc_handle == word && !MWC_ENDED (state))
	    met = 2;		/* it will be 5 soon */
	  continue;
	}
      t->mwc_exited = 2;	/* reported once */
      if (t->joined != NULL && !t->joined->mwc_aux)
	__pthread_wake (t->joined);	/* (P19: a blocked core-0 joiner) */
      if (t->detachstate == PTHREAD_CREATE_DETACHED)
	t->mwc_zombie = 1;
      snprintf (buf, sizeof (buf),
		"\r\nThread %p (%s) on another core: %s at &%08X"
		" (address &%08X, FSR &%X)\r\n",
		(void *) t, t->name, fault_name (kind), pc, far, fsr);
      __os_print (buf);
      /* (P182) FSR's status 10110: an asynchronous external abort.  */
      if (kind == 4 && (fsr & 0x40F) == 0x406)
	__os_print ("(from an earlier access, perhaps another program's:"
		    " not that instruction)\r\n");
      trace ("fault: pc, address", pc, far);
      trace ("fault: kind, FSR", kind, fsr);
      trace ("fault: thread", (unsigned int) t, 0);
      if (sig == 0)
	{
	  sig = (kind == 1 || kind == 6) ? SIGILL : SIGSEGV;
	  sig_pc = pc, sig_far = far, sig_kind = kind;
	}
    }
  __pthread_enable_ints ();
  if (word != 0 && (met == 2 || (met == 0 && early)))
    {
      int none = 0;		/* (not over a newer one) */
      (void) __atomic_compare_exchange_n (&fault_word, &none, word, 0,
					  __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    }
  /* 2026 (P91, the OpenJDK port): with that thread's fault pc and
     address as the handler's arm_pc and si_addr (raise () gave core 0's
     own interrupted registers).  */
  if (sig)
    __ul_exception_from_worker (sig, sig_pc, sig_far, sig_kind);
}

/* What the idle thread (and others on core 0) look at.  */
static void
poll_aux (void)
{
  if (fault_word)
    handle_faults ();
  if (rt.fwd_sigs)
    {
      unsigned int s = __atomic_exchange_n (&rt.fwd_sigs, 0,
					     __ATOMIC_SEQ_CST);
      for (int sig = 1; sig < 32; sig++)
	if (s & (1u << sig))
	  raise (sig);
    }
  find_ended_early ();		/* (P185) */
  __atomic_thread_fence (__ATOMIC_ACQUIRE);
  if (rt.exit_req)
    trace ("exit: asked for by an aux thread", rt.exit_req, rt.exit_status);
  if (rt.exit_req == 1)
    exit (rt.exit_status);
  if (rt.exit_req == 2)
    _exit (rt.exit_status);
  /* Every thread has ended (the main thread with pthread_exit, then the
     aux threads): end the program, as the last thread's pthread_exit
     does on one core.  */
  if (__ul_global.pthread_num_running_threads == 0 && !rt.main_waits)
    {
      trace ("idle: every thread has ended", rt.last_status, 0);
      exit (rt.last_status);
    }
  __ul_mwc_reap ();
}

static int
threads_left (uint64_t *deadline)
{
  (void) deadline;
  return __ul_global.pthread_num_running_threads == 0
	 || rt.fwd_sigs || rt.exit_req || fault_word;
}

/* pthread_exit on the main thread while aux threads run (exit.c): wait
   for them, then end the program from here, on the main thread's stack.  */
void
__ul_mwc_main_waits (void)
{
  rt.main_waits = 1;
  pthread_setcancelstate (PTHREAD_CANCEL_DISABLE, NULL);
  while (__ul_global.pthread_num_running_threads > 0)
    {
      if (core0_can_sleep ())
	core0_sleep (threads_left);	/* (P19) */
      core0_let_callbacks_run ();
      pthread_yield ();
    }
  __atomic_thread_fence (__ATOMIC_ACQUIRE);
  trace ("main: every thread has ended", rt.last_status, 0);
  exit (rt.last_status);
}

/* P19: whether the idle thread has anything to do, or another core-0
   thread could run: then it mustn't sleep.
   P20: a thread in a timed wait no longer counts as able to run.  The
   first such deadline goes to *DEADLINE, and the idle thread sleeps if
   it is more than a centisecond away.  MWC_Core0Wait only notices a
   deadline when an interrupt ends the WFI, and the OS's centisecond
   ticker is the interrupt sure to come; so a nearer deadline is watched
   by the idle loop and the switcher instead, to the microsecond.  */
static int
core0_busy (uint64_t *deadline)
{
  if (fault_word || rt.fwd_sigs || rt.exit_req
      || __ul_global.pthread_num_running_threads == 0)
    return 1;
  /* (With the hold: the switcher frees ended threads from the list.)  */
  int busy = 0, timed = 0;
  uint64_t first = 0;
  __pthread_disable_ints ();
  for (pthread_t t = __pthread_thread_list; t && !busy; t = t->next)
    {
      if (t == rt.idle || t->suspended)
	continue;
      if (t->state >= STATE_RUNNING)
	busy = 1;
      else if (t->state == STATE_COND_TIMED_WAIT)
	{
	  uint64_t d = t->mwc_deadline ? t->mwc_deadline
		       : clock_to_ticks (t->condtimeout);
	  if (!timed || d < first)
	    first = d;
	  timed = 1;
	}
    }
  __pthread_enable_ints ();
  if (busy)
    return 1;
  if (timed)
    {
      uint64_t now = now_ticks ();
      if (now == 0 || first <= now || first - now < __ul_mwc.freq / 100)
	return 1;
      *deadline = first;
    }
  return 0;
}

static void *
idle_main (void *arg)
{
  (void) arg;
  pthread_setcancelstate (PTHREAD_CANCEL_DISABLE, NULL);
  for (;;)
    {
      __ul_mwc_idle_loops++;
      poll_aux ();
      /* P19: nothing on this core can run (every other thread waits for
	 an aux thread): sleep until one signals, or the next interrupt,
	 rather than spin.  A thread in a timed wait counts as able to run
	 (the switcher times it out), so it's never slept past.  */
      if (core0_can_sleep ())
	core0_sleep (core0_busy);
      core0_let_callbacks_run ();
      pthread_yield ();
    }
  return NULL;
}

/* -------------------------------------------------------------------- */
/* Start, park, end.  */

extern uint64_t __ul_monotonic_ns (void);
extern void __ul_malloc_no_trim (void *state);

/* Before the first aux thread (core 0, nothing held): 1 if aux threads
   can be made.  */
int
__ul_mwc_activate (void)
{
  if (__ul_mwc_on)
    return 1;
  if (rt.failed || rt.parked || aux_self ())
    return 0;
  /* MWC 0.02 or later: 0.01 forwards OS_CallASWIR12 wrongly (it hung
     the machine), and that's how UnixLib calls MWC's worker SWIs.  */
  if (__ul_mwc.version < 2 || __ul_mwc.freq == 0)
    {
      rt.failed = 1;
      return 0;
    }

  /* The clock: the counter and UnixLib's monotonic time together.  */
  uint32_t lo, hi;
  trace ("activate", __ul_mwc.chunk, __ul_mwc.reg);
  if (_swix (MWC_SWI (MWC_ReadCounter), _OUTR(0,1), &lo, &hi) != NULL)
    {
      rt.failed = 1;
      return 0;
    }
  rt.mono0 = __ul_monotonic_ns ();
  rt.cnt0_lo = lo;
  rt.cnt0_hi = hi;
  /* 2026 (P72): when core 0 reads the counter for CLOCK_MONOTONIC too,
     the aux threads take core 0's own anchor, so both cores compute the
     same time from the same counter value.  */
  uint64_t a_cnt, a_ns;
  if (__ul_monotonic_anchor (&a_cnt, &a_ns))
    {
      rt.mono0 = a_ns;
      rt.cnt0_lo = (uint32_t) a_cnt;
      rt.cnt0_hi = (uint32_t) (a_cnt >> 32);
    }

  /* The idle thread: an ordinary core-0 thread, not counted as running
     (so the program still ends when its own threads have).  */
  pthread_attr_t attr;
  pthread_attr_init (&attr);
  pthread_attr_setdetachstate (&attr, PTHREAD_CREATE_DETACHED);
  pthread_attr_setstacksize (&attr, 64 * 1024);
  pthread_attr_setmwc_np (&attr, 0);
  if (__pthread_create_core0 (&rt.idle, &attr, idle_main, NULL) != 0)
    {
      rt.failed = 1;
      return 0;
    }
  __pthread_disable_ints ();
  __ul_global.pthread_num_running_threads--;
  strcpy (rt.idle->name, "MWC idle");
  __pthread_enable_ints ();

  trace ("idle made; SetFaultWord", (unsigned) rt.idle, (unsigned) &fault_word);
  (void) _swix (MWC_SWI (MWC_SetFaultWord), _IN(0), &fault_word);
  /* 2026 (P92): MWC 0.45 (level 14) hands an aux thread's fault to the
     thread itself (__ul_mwc_fault_entry), so its signal handler can run
     there and carry on.  */
  if (__ul_mwc.level >= 14 && fault_entry_wanted ())
    {
      if (_swix (MWC_SWI (MWC_SetFaultEntry), _IN(0),
		 (unsigned int) __ul_mwc_fault_entry) == NULL)
	rt.fault_entry = 1;
    }

  /* No heap trimming while aux threads exist (agreed with MWC).  */
  __pthread_disable_ints ();
  __ul_malloc_no_trim (__ul_global.malloc_state);
  __pthread_enable_ints ();

  __ul_mwc_tpreg = __ul_mwc.reg;
  __atomic_thread_fence (__ATOMIC_SEQ_CST);

  /* Turn the lock on with this thread holding it, so the hold it takes
     here is let go of through the slow path.  */
  __pthread_disable_ints ();
  bkl.owner = BKL_CORE0;
  bkl.c0_depth = *work_semaphore ();
  __atomic_store_n (&__ul_mwc_on, 1, __ATOMIC_SEQ_CST);
  __pthread_enable_ints ();
  trace ("activated", bkl.owner, *work_semaphore ());
  return 1;
}

/* At exit and before exec (core 0): stop and forget every aux thread,
   then drop the lock (nothing else can hold it now).  */
void
__ul_mwc_task_exit (void)
{
  if (!__ul_mwc_on || rt.parked || aux_self ())
    return;
  trace ("TaskExit", (unsigned) aux_list, bkl.owner);
  /* (P92) No fault entry into an image about to go (exit, or exec).  */
  if (rt.fault_entry)
    {
      (void) _swix (MWC_SWI (MWC_SetFaultEntry), _IN(0), 0);
      rt.fault_entry = 0;
    }
  (void) _swix (MWC_SWI (MWC_TaskExit), 0);
  trace ("TaskExit done", 0, 0);
  /* Their records are gone: anything still holding a pthread_t sees a
     killed thread (review), and MWC isn't used again.  */
  static volatile int killed = 4;
  for (pthread_t t = aux_list; t; t = t->mwc_next)
    {
      t->mwc_state = &killed;
      t->mwc_handle = 0;
    }
  rt.failed = 1;
  __atomic_store_n (&__ul_mwc_on, 0, __ATOMIC_SEQ_CST);
  ls_cur = -1;			/* (P155) */
  bkl.count = 0;
  bkl.owner = 0;
  bkl_c0_wants = 0;
}

/* Around vfork: park the aux threads (none holding the lock), and resume
   them in the parent afterwards.  The child sees rt.parked and neither
   makes aux threads nor ends the parent's.  */
void
__ul_mwc_park (void)
{
  if (!__ul_mwc_on || rt.parked)
    return;
  __pthread_disable_ints ();
  trace ("Park", 0, 0);
  (void) _swix (MWC_SWI (MWC_Park), 0);
  trace ("Park done", 0, 0);
  rt.parked = 1;
  __pthread_enable_ints ();
}

void
__ul_mwc_resume (void)
{
  if (!rt.parked)
    return;
  rt.parked = 0;
  if (__ul_mwc_on)
    (void) _swix (MWC_SWI (MWC_Resume), 0);
}

int
__ul_mwc_parked (void)
{
  return rt.parked;
}

/* MWC's worker cores; 0 if MWC isn't loaded or can't be used (P187).  */
int
__ul_mwc_workers (void)
{
  if (!__atomic_load_n (&__ul_mwc.asked, __ATOMIC_ACQUIRE))
    __ul_mwc_detect ("MWC_Info");
  if (!__ul_mwc.present || __ul_mwc.version < 2 || rt.failed)
    return 0;
  return (int) __ul_mwc.workers;
}

/* sysconf (_SC_NPROCESSORS_ONLN) with UnixLib$MWC=1 and MWC usable: the
   worker cores plus this one.  0 otherwise.  */
int
__ul_mwc_processors (void)
{
  if (!__ul_mwc_read_env () && !__ul_mwc_program_default)
    return 0;
  int workers = __ul_mwc_workers ();
  return workers > 0 ? workers + 1 : 0;
}

#endif

/* P21 (UpCall 6, SVC mode, the program paged in): whether THREAD is the
   core-0 idle thread; whether an aux thread is in a SWI forwarded to core
   0 (MWC states 6 and 7), which could be the one making the UpCall.  */
int
__ul_mwc_is_idle (pthread_t thread)
{
  return __ul_mwc_on && thread == rt.idle;
}

int
__ul_mwc_forwarding (void)
{
  if (!__ul_mwc_on)
    return 0;
  /* P30: MWC 0.18 says it directly (exact: 0 when one of this program's
     core-0 threads made the SWI, whatever the aux threads are doing).  */
  if (__ul_mwc.serving != NULL)
    return *__ul_mwc.serving != 0;
  /* Before level 10: an aux thread forwarding a SWI (states 6 and 7).  */
  for (pthread_t t = aux_list; t; t = t->mwc_next)
    {
      volatile int *st = t->mwc_state;
      if (st != NULL && (*st == 6 || *st == 7))
	return 1;
    }
  return 0;
}

/* -------------------------------------------------------------------- */
/* P22: suspending a thread on another core (MWC 0.08, level 6), for
   pthread_suspend_thread, pthread_resume_thread and
   pthread_get_thread_registers (JavaScriptCore's collector).  UnixLib's
   suspend is a flag, not a count, as on core 0: MWC is called only when
   it changes.  */

/* Wait a moment, from either core, letting MWC serve a forwarded SWI.
   Nothing here may take the big lock: while a suspend is pending, the
   thread can be stopped holding it (at its next tick, or as a forwarded
   SWI made with it held returns), and waiting for the lock here would
   then never end (found on the Pi: pthread_yield on core 0 takes it).
   So a SWI on core 0 (callbacks, and MWC's serving, run on its exit),
   MWC_Yield on another core.  */
static void
suspend_wait (void)
{
  if (aux_self ())
    mwc_yield ();
  else
    core0_let_callbacks_run ();
}

/* For tests: the last error MWC gave a suspend, and where (1: the
   first call, 2: a look).  */
unsigned int __ul_mwc_suspend_err, __ul_mwc_suspend_where;

static int
suspend_aux (pthread_t thread)
{
  _kernel_oserror *e;
  for (;;)
    {
      /* (MWC says if it has ended: its state word isn't read here, as
	 it can pass through other values while the thread is in a
	 forwarded SWI; found on the Pi.)  */
      if (thread->mwc_handle == 0 || thread->mwc_exited)
	{
	  __ul_mwc_suspend_err = thread->mwc_state ? *thread->mwc_state : 99;
	  __ul_mwc_suspend_where = 0;
	  return ESRCH;
	}
      unsigned int *ctx = NULL;
      if ((e = _swix (MWC_SWI (MWC_ThreadSuspend), _INR(0,1) | _OUT(0),
		      thread->mwc_handle, 0, &ctx)) != NULL)
	{
	  __ul_mwc_suspend_err = e->errnum;
	  __ul_mwc_suspend_where = 1;
	  return ESRCH;
	}
      /* Wait until it's off every core: it stops at its next 1 ms
	 tick, or when core 0 has served its SWI.  */
      while (ctx == NULL)
	{
	  suspend_wait ();
	  if ((e = _swix (MWC_SWI (MWC_ThreadSuspend), _INR(0,1) | _OUT(0),
			  thread->mwc_handle, 1, &ctx)) != NULL)
	    {
	      __ul_mwc_suspend_err = e->errnum;
	      __ul_mwc_suspend_where = 2;
	      (void) _swix (MWC_SWI (MWC_ThreadResume), _IN(0),
			    thread->mwc_handle);
	      return ESRCH;
	    }
	}
      __atomic_thread_fence (__ATOMIC_SEQ_CST);
      /* Stopped holding UnixLib's lock (malloc, stdio, mutexes): the
	 caller would deadlock on its next use.  Let it run on, then try
	 again; holds last microseconds.  */
      if (bkl.owner != (unsigned int) thread)
	{
	  thread->mwc_ctx = ctx;
	  __atomic_store_n (&thread->suspended, 1, __ATOMIC_SEQ_CST);
	  return 0;
	}
      (void) _swix (MWC_SWI (MWC_ThreadResume), _IN(0), thread->mwc_handle);
      suspend_wait ();
    }
}

/* THREAD is an aux thread.  0, or an errno.  */
int
__ul_mwc_suspend (pthread_t thread)
{
  if (!__ul_mwc_on || __ul_mwc.level < 6)
    return ENOTSUP;
  if (thread == aux_self ())
    return EINVAL;
  if (thread->suspended)
    return 0;
  if (aux_self ())
    return suspend_aux (thread);
  /* On core 0, no thread switch until it's done: suspend_wait lets
     callbacks run, and UnixLib's own would switch to another core-0
     thread (the idle thread, say), which could then wait for ever for
     the lock held by the thread being stopped (found on the Pi).  The
     switcher's semaphore is raised without taking the lock, as some
     signal code does.  */
  __atomic_fetch_add (work_semaphore (), 1, __ATOMIC_SEQ_CST);
  int r = suspend_aux (thread);
  __atomic_fetch_sub (work_semaphore (), 1, __ATOMIC_SEQ_CST);
  return r;
}

int
__ul_mwc_resume_thread (pthread_t thread)
{
  if (!thread->suspended)
    return 0;
  __atomic_store_n (&thread->suspended, 0, __ATOMIC_SEQ_CST);
  thread->mwc_ctx = NULL;
  if (_swix (MWC_SWI (MWC_ThreadResume), _IN(0), thread->mwc_handle) != NULL)
    return ESRCH;
  return 0;
}

/* r0-r15 of a suspended aux thread, from MWC's saved context.  */
int
__ul_mwc_thread_registers (pthread_t thread, int *regs)
{
  const unsigned int *ctx = thread->mwc_ctx;
  if (!thread->suspended || ctx == NULL)
    return EINVAL;
  memcpy (regs, ctx, 16 * sizeof (int));
  return 0;
}

/* An aux thread suspends core-0 thread THREAD: the switcher skips it from
   its next switch; wait until core 0 isn't running it (up to a tick or
   two), so its registers are in its saved context.  */
#pragma push_macro ("__pthread_running_thread")
#undef __pthread_running_thread
extern pthread_t __pthread_running_thread;
void
__ul_mwc_suspend_core0 (pthread_t thread)
{
  __atomic_store_n (&thread->suspended, 1, __ATOMIC_SEQ_CST);
  __atomic_thread_fence (__ATOMIC_SEQ_CST);
  while (*(pthread_t volatile *) &__pthread_running_thread == thread)
    mwc_yield ();
  __atomic_thread_fence (__ATOMIC_SEQ_CST);
}
#pragma pop_macro ("__pthread_running_thread")

/* 2026 (P77, from Multicore's review, 9 Dec, item 2): a SWI that goes
   to core 0 from an aux thread whose only hold is the caller's own one
   (one __pthread_disable_ints): the lock is let go of while it waits, so
   the other threads don't wait for core 0 too.  1 if it was let go of;
   __ul_bkl_take_back (1) takes it again.  0, and nothing done, on core 0
   (whose SWIs aren't forwarded), without MWC, or under any deeper hold
   (malloc's, stdio's, a PTHREAD_UNSAFE function's: their state may be
   half changed).  A protection (PTHREAD_UNSAFE) taken when the lock is
   held already doesn't add to the count, but the caller's own
   __pthread_disable_ints always does, so a count of 1 is the caller's
   hold alone.  */
int
__ul_bkl_let_go_for_swi (void)
{
  if (!__ul_mwc_on)
    return 0;
  pthread_t aux = aux_self ();
  if (!aux || bkl.owner != (unsigned int) aux || bkl.count != 1)
    return 0;
  bkl_release ();
  return 1;
}

void
__ul_bkl_take_back (int let_go)
{
  if (let_go)
    (void) bkl_lock_aux (aux_self ());
}

/* (P78) A turn of a wait for another thread that doesn't need the lock
   to finish (mman-pmp.c's BUSY pages): on core 0 a SWI, so that MWC can
   run that thread's forwarded SWIs (core0_let_callbacks_run); elsewhere
   a "yield".  Note (Multicore's review of P77): the time between
   __ul_bkl_let_go_for_swi and __ul_bkl_take_back is only SWIs and a
   memset of pages mapped read/write, so no signal handler should
   longjmp out of it; one that did would leave the thread's hold count
   without the lock (__ul_jmp_restore sees another owner).  */
void
__ul_mwc_pause (void)
{
  if (__ul_mwc_on && !aux_self ())
    (void) core0_let_callbacks_run ();
  else
    __asm__ volatile ("yield" ::: "memory");
}

/* Whether the caller is an aux thread (np.c).  */
int
__ul_mwc_aux_self (void)
{
  return __ul_mwc_on && aux_self () != NULL;
}

/* P25: whether THREAD, a mutex's owner, is a thread on another core that
   MWC_TaskExit has killed (an exit is under way): it will never let go,
   so the exit may take the mutex over.  */
int
__ul_mwc_owner_gone (pthread_t thread)
{
  return thread->mwc_aux && thread->mwc_handle == 0 && rt.failed
	 && !__ul_mwc_on;
}
