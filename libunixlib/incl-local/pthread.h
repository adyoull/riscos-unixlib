/* Internal UnixLib pthread.h
 * Written by Alex Waugh.
 * Copyright (c) 2002-2019 UnixLib Developers.
 * Copyright (c) 2026 Andrew Youll.
 */

#ifdef __TARGET_SCL__
#  error "SCL has no pthread support"
#endif

#ifndef __PTHREAD_H
#include_next <pthread.h>
#endif

#if !defined(__INTERNAL_PTHREAD_H) && defined(__PTHREAD_H)
#define __INTERNAL_PTHREAD_H

#include <kernel.h>

#define PTHREAD_DEFAULT_MAX_STACK_SIZE (1 * 1024 * 1024)

#if __UNIXLIB_CHUNKED_STACK
typedef struct __stack_chunk *stack_t;
#else
typedef void *stack_t;
#endif

/* Hold all details about the thread. A pthread_t points to one of these structures */
struct __pthread_thread
{
  int magic; /* Magic number */

  /* Space for registers on the context switch */
  struct __pthread_saved_context *saved_context;

  void *alloca; /* Storage for alloca_chunk linked list */

  int thread_errno; /* Value of errno for this thread */

  _kernel_oserror errbuf; /* Last RISC OS error from error handler */

  char errbuf_valid; /* Non-zero when errbuf field is valid.  */

  /* WARNING: Various assembly files refer to this structure, using
     offsets defined in internal/asm_dec.s.
     If you change the ordering of any of the elements above this
     comment then make sure the offsets are kept in sync. */

  struct __pthread_thread *next; /* Linked list of all threads */
  enum __pthread_state state; /* Running/blocked/idle/etc. */
  void *ret; /* Value returned from thread */

  void *(*start_routine)(void *); /* Function to call as the new thread */
  void *arg; /* Argument to pass to the start_routine */

  /* Initial stack chunk allocated to thread */
  stack_t stack;
  size_t stack_size;

  /* Thread that wishes to join with this thread */
  struct __pthread_thread *joined;

  /* Linked list of keys associated with this thread */
  struct __pthread_key *keys;

  /* Mutex that the thread is waiting for */
  pthread_mutex_t *mutex;

  /* Type of mutex that the thread is waiting for */
  enum __pthread_locktype mutextype;

  /* Condition var that the thread is waiting for */
  pthread_cond_t *cond;

  /* Timeout value for condition var */
  clock_t condtimeout;

  /* Next thread that is waiting on the same mutex/condition var */
  struct __pthread_thread *nextwait;

  /* Linked list of cleanup functions to call when this thread exits */
  struct __pthread_cleanup *cleanupfns;

  /* Scheduling parameters. Currently ignored */
  struct sched_param __param;

  /* Scheduling policy.  Currently ignored.  */
  int __policy;

  /* Cancelability state of this thread (enabled or disabled) */
  unsigned int cancelstate : 1;

  /* Cancelability type (asynchronous or deferred) */
  unsigned int canceltype : 1;

  /* Should this thread be cancelled when it next reaches a
     cancellation point.  */
  unsigned int cancelpending : 1;

  /* Is the thread detached of can it still be joined to.  */
  unsigned int detachstate : 1;

  /* 2026 (P94, external audit F-02): was "suspended", which is now a
     word of its own at the end: it is written from core 0 and from
     threads on other cores (MWC), and a read-modify-write of this
     shared word could lose another flag.  Kept so the flags after it
     stay where they were.  */
  unsigned int suspended_was_here : 1;

  /* 2026: in a fork () child, a thread other than the one that forked:
     it doesn't exist there (POSIX).  It is off the child's thread list,
     so it never runs, and joining it gives ESRCH unless it had already
     finished (sys/vfork.c, pthread/join.c).  Same word as the flags
     above, so the layout is unchanged.  */
  unsigned int fork_gone : 1;

  __sigset_t blocked; /* Signal mask for this thread. */
  __sigset_t pending; /* Pending signals for this thread */
  pthread_cond_t sigwait_cond;

  /* Human readable name of thread.  */
  char name[PTHREAD_MAX_NAMELEN_NP];

  /* 2026 (P11): the node of this thread's key list that
     pthread_getspecific found last, or NULL.  Only this thread changes
     its key list, so it reads it without holding switching off.  Added
     at the end: nothing in assembler refers to it.  */
  struct __pthread_key *key_cache;

  /* 2026 (P16): a stack for a thread asked for another core (MWC), from
     ARMEABISupport_MMapOp: mapped when it's made, with the lowest page
     PROT_NONE as the guard; NULL for an ordinary stack (stack above).
     Added at the end: nothing in assembler refers to them.  */
  void *mmap_stack;
  size_t mmap_len;

  /* 2026 (P17): a thread running on another core under MWC (an "aux"
     thread).  mwc_aux is set before it starts; mwc_handle and mwc_state
     (MWC_ThreadInfo r8: MWC's state word for it, 3, 4 or 5 once it has
     ended) once MWC_ThreadCreate has returned.  Aux threads are on
     __ul_mwc_threads (mwc_next), never on __pthread_thread_list: this
     core's switcher doesn't see them.  mwc_exited: it has been through
     pthread_exit; mwc_zombie: detached and ended, for the reaper.
     All changed with the big lock held.  Added at the end: nothing in
     assembler refers to them.  */
  int mwc_aux;
  int mwc_handle;
  volatile int *mwc_state;
  struct __pthread_thread *mwc_next;
  int mwc_exited;
  int mwc_zombie;

  /* 2026 (P20): a pthread_cond_timedwait deadline in MWC counter ticks,
     to the microsecond, once MWC is in use; 0 for none (then condtimeout,
     in centiseconds, is all there is).  Set with condtimeout; cleared by
     every other wait that sets condtimeout.  Added at the end: nothing in
     assembler refers to it.  */
  unsigned long long mwc_deadline;

  /* 2026 (P21): set by the UpCall 6 handler (pthread/upcall6.c) when this
     core-0 thread left a GPU wait so other threads could run: the
     switcher doesn't run it again until *upcall_word is non-zero or
     clock () passes upcall_until.  NULL otherwise.  Added at the end.  */
  volatile unsigned int *upcall_word;
  clock_t upcall_until;

  /* 2026 (P22): MWC's saved context (r0-r15 first) while this aux thread
     is suspended (pthread_suspend_thread); NULL otherwise.  At the end.  */
  const unsigned int *mwc_ctx;

  /* 2026 (P39): this aux thread's cache of small freed blocks
     (stdlib/alloc.c), or NULL.  Only the thread itself uses it; given
     back to the heap when the thread's node is freed.  At the end.  */
  struct __ul_tcache *mwc_tcache;

  /* 2026 (P92): a fault of this aux thread handed back to it by MWC
     (level 14): how many of its signal handlers for faults are running
     on it (nested), and, when it ends because of one, the fault
     (MWC's kind, FSR, FAR, pc) for core 0's report (mwc_fault_rec set
     last).  At the end: nothing in assembler refers to them.  */
  int mwc_fault_depth;
  unsigned int *mwc_fault_blk[16];	/* the live blocks, outermost first */
  int mwc_fault_kind;
  unsigned int mwc_fault_fsr, mwc_fault_far, mwc_fault_pc;
  volatile int mwc_fault_rec;

  /* 2026 (P94, audit F-02): is the thread suspended
     (pthread_suspend_thread): a word of its own, written with __atomic
     stores, as core 0 and other cores (MWC) both change it.  At the
     end: nothing in assembler refers to it.  */
  volatile int suspended;

  /* 2026 (P100): mmap_stack is in UnixLib's own mmap area
     (__unixlib_mmap_stacks), with own_stack_guard bytes of PROT_NONE at
     its start (perhaps 0).  At the end.  */
  int own_stack;
  size_t own_stack_guard;

  /* 2026 (P136): the bounds of this thread's own ARMEABISupport stack
     ('stack'), asked for once, the first time unix/dev.c needs them
     (touch_stack_pages), so a read into a buffer on the thread's own
     stack makes no ARMEABISupport_StackOp call: on another core each is
     a round trip to core 0.  0, 0 until then.  At the end.  */
  unsigned int stack_lo, stack_hi;
};

extern pthread_t __pthread_running_thread; /* Currently running thread */

/* 2026 (P41): the core-0 thread running exit (), from the start of the
   exit, or NULL.  The switcher doesn't preempt it (unix/unix.c).  */
extern struct __pthread_thread *__ul_exit_thread;

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__) \
    && !defined(__UL_RAW_RUNNING_THREAD)
/* 2026 (P17): library code reads "the running thread" through this, so a
   thread on another core (MWC) finds itself: MWC puts its pointer in the
   register __ul_mwc_tpreg names (0 TPIDRURO, 1 TPIDRURW).  On this core
   the register reads 0 and the switcher's __pthread_running_thread is
   used; with no MWC (-1) the register isn't read at all.  The few files
   that set __pthread_running_thread define __UL_RAW_RUNNING_THREAD.  */
extern int __ul_mwc_tpreg;

static inline pthread_t
__ul_running_thread (void)
{
  int reg = __ul_mwc_tpreg;
  if (reg >= 0)
    {
      pthread_t t;
      if (reg == 0)
	__asm__ volatile ("mrc p15, 0, %0, c13, c0, 3" : "=r" (t));
      else
	__asm__ volatile ("mrc p15, 0, %0, c13, c0, 2" : "=r" (t));
      if (t != NULL)
	return t;
    }
  return __pthread_running_thread;
}
#  define __pthread_running_thread (__ul_running_thread ())
#endif

/* Print lots of general debugging info */
/*#define PTHREAD_DEBUG*/
/* Print debug info for the context switcher */
/*#define PTHREAD_DEBUG_CONTEXT*/

/* Magic number to check a pthread_t is valid */
#define PTHREAD_MAGIC 0x52485450

#define __pthread_invalid(thread) \
	((thread) == NULL || (thread)->magic != PTHREAD_MAGIC)

/* Holds data about a thread specific key */
struct __pthread_key
{
  pthread_key_t keyid; /* Key that this value is attached to */
  union {
    const void *constvalue;
    void *nonconst;
  } value; /* Value of the key for this thread. Mess around with a union
              to get around const issues */
  void (*destructor) (void*); /* Destructor function to call for this value */
  struct __pthread_key *next; /* Linked list of all keys for this thread */
};

/* Holds all the state associated with a thread when it is switched out */
struct __pthread_saved_context
{
  int r[16]; /* User mode integer registers */
  int spsr;
#ifndef __SOFTFP__
#  ifdef __VFP_FP__
  int vfpcontext; /* VFPSupport context ptr. If bit 0 set, was stack allocated, else malloc'd */
#  else
  char fpregs[12*8]; /* Floating point registers */
  int fpstatus; /* Floating point status register */
#  endif
#endif
  /* 2026 (P126): UnixLib$CtxCheck: a checksum and copy of r[0..15] and
     spsr made when the thread was switched out, checked before it is
     switched back in (pthread/context.c).  Internal, after everything the
     assembler uses.  */
  unsigned int ul_sum;
  unsigned int ul_sumset;
  int ul_copy[17];
};

/* A pointer to this structure (allocated from RMA) is passed to
   pthread_call_every in r12 so that it can validate the application
   without accessing its address space.
   As the filter name also needs to be RMA, it's convenient to use
   the same block.  */
struct __pthread_callevery_block
{
 /* User registers are preserved in here for the callback execution.
  * User registers = R0-R15 and CPSR in 32-bit mode
  *		   = R0-R15 only in 26-bit mode (the 17th word equals
  *		 	    the pc value)  */
  int callback_regs[17];
  /* bit 0 Escape condition flag
   * bit 1 Internet event flag */
  unsigned callback_flag;
  /* Signal number to use for __unixlib_raise_signal().  */
  int callback_a1;
  void *sul_upcall_addr;
  void *sul_upcall_r12;
  void *got_ptr;		/* Unixlib Global Offset Table ptr.  */
  /* Have we registered the CallEvery ticker ?
     Value 0 : no, CallEvery ticker is not enabled
	   1 : yes CallEvery ticker is enabled  */
  unsigned ticker_started;
  volatile int pthread_worksemaphore; /* Zero if the context switcher is
    allowed to switch threads.  */
  volatile int pthread_callback_semaphore; /* Prevent a callback being set
    whilst servicing another callback.  */
  char filter_name[20];
  /* 2026: counters, written by the ticker routines, reported at exit when
     UnixLib$TickerStats is set (docs/THREAD-TICKER.md).  */
  unsigned ticks;		/* Ticker calls.  */
  unsigned foreign_ticks;	/* ... that found another task paged in.  */
  void *foreign_handler;	/* Upcall handler and R12 seen at the last  */
  void *foreign_r12;		/* foreign tick.  */
  unsigned pre_calls;		/* Wimp pre-filter calls.  */
  unsigned post_calls;		/* Wimp post-filter calls.  */
  int filter_handle;		/* Task the filters are registered for.  */
  unsigned flags;		/* Bit 0: the PThreadTicker module's routines.  */
  /* 2026 (5.0.3.1): the ticker keeps running while the program is in
     Wimp_Poll; a tick then only sets 'pending', and the post-filter
     switches threads as Wimp_Poll returns (docs/THREAD-TICKER.md).  */
  volatile unsigned polling;	/* Between the pre- and post-filter.  */
  volatile unsigned pending;	/* A tick came while polling.  */
  unsigned post_switches;	/* Switches started by the post-filter.  */
  /* A copy of the ticker routines, used when the PThreadTicker module
     isn't loaded.  OS_CallEvery runs the handler from
     here: the ticker can fire while another task is paged in, when the
     application's own copy isn't there.  */
  unsigned ticker_code[119];
  /* 2026 (P183): the guard in front of the callback handler
     (__ul_cback_guard in _context.s).  At the end: only UnixLib claims and
     frees this block, and the PThreadTicker module looks no further than
     post_switches.  */
  unsigned guard_ready;		/* It's in place.  */
  void *guard_global;		/* &__ul_global.pthread_callevery_rma.  */
  const void *guard_handler;	/* __h_cback.  */
  const void *guard_pvops;	/* __ul_global.pvops.  */
  volatile unsigned guard_skipped;	/* Callbacks turned away.  */
  unsigned guard_code[35];
};

/* pthread/ticker.c (2026).  */
extern void __pthread_ticker_read_task (int *__handle, int *__version);
extern void __pthread_ticker_init (void);
extern void __pthread_ticker_recheck (void);
extern void __pthread_ticker_fini (void);
extern int __pthread_ticker_owner (void);
extern void __pthread_ticker_write_stats (void);

/* pthread/upcall6.c (2026, P21): UpCall 6 for GPU waits.  */
extern int __ul_upcall6_waiting (pthread_t __t);
extern void __ul_upcall6_on (void);
extern void __ul_upcall6_off (void);
extern void __ul_upcall6_counts (unsigned int *__calls,
				 unsigned int *__claims);

/* The ticker routines in _context.s (internal/ticker.s), copied into
   ticker_code at start-up when SharedUnixLibrary can't run them.  */
extern const char __pthread_call_every_code[], __pthread_call_every_code_end[];

extern pthread_t __pthread_thread_list; /* Linked list of all threads */

/* 2026 (P17): the main thread's VFP context (pthread/pthinit.c).  */
extern int __pthread_main_vfpcontext (void);
extern void __pthread_main_vfp_gone (void);
extern int __pthread_is_main_thread (pthread_t thread);

/* Called once early in program initialisation */
extern void __pthread_prog_init (void);

extern void __pthread_prog_fini (void);

/* Called if a non recoverable error is detected */
extern void __pthread_fatal_error (const char *msg);
/* 2026 (P181): the same for a wait for a lock that can't end.  CALLER asked
   for it.  */
extern void __pthread_lock_fatal (const pthread_mutex_t *mutex,
				  const void *caller)
     __attribute__ ((__noreturn__));

/* Initialise a new node, allocating it if node is NULL */
extern pthread_t __pthread_new_node (pthread_t node);

/* Common routines used by mutex/rwlock/cond functions */
extern int __pthread_lock_lock (pthread_mutex_t *mutex, const enum __pthread_locktype, const int trylock);
extern int __pthread_lock_unlock (pthread_mutex_t *mutex, const int yield);
/* 2026 (P176): 1 if LOCK, whose type isn't a valid one, is all zeros: it's
   now as PTHREAD_MUTEX_INITIALIZER (TYPE LOCK_MUTEX) or
   PTHREAD_RWLOCK_INITIALIZER (LOCK_READ) makes it.  0 if it isn't.  */
extern int __pthread_lock_from_zeros (pthread_mutex_t *lock,
				      const enum __pthread_locktype type);

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
/* 2026 (P74): take a free mutex for the running thread with one atomic
   compare-and-swap of its owner (nothing held); 1 if taken.  Every
   taking of a mutex's owner goes through this (pthread/mutex.c's fast
   path and lock.c's), so two threads can't both have it.  */
static inline int
__pthread_mutex_try_take (pthread_mutex_t *mutex)
{
  pthread_t expected = NULL;
  return __atomic_compare_exchange_n (&mutex->owner, &expected,
				      __pthread_running_thread, 0,
				      __ATOMIC_ACQUIRE, __ATOMIC_RELAXED);
}

/* (P74) Wake a mutex's waiters as __pthread_lock_unlock does, after the
   fast unlock (pthread/mutex.c) found some (takes the hold itself).  */
extern void __pthread_lock_wake (pthread_mutex_t *mutex);
#endif

/* Call all cleanup handlers registered for the current thread */
extern void __pthread_cleanup_callhandlers (void);

/* Call all destructors for remaining thread specific key values */
extern void __pthread_key_calldestructors (void);

/* Called by fork() just before the fork is about to happen */
extern void __pthread_atfork_callprepare (void);
/* Called by fork() once the fork has happened */
extern void __pthread_atfork_callparentchild (const int parent);

/* Allocate and initialise a stack chunk for a new thread */
extern stack_t __pthread_new_stack (pthread_t node);

/* Main scheduling code */
extern void __pthread_context_switch (void);
/* 2026 (P58): the sampling profile (context.c).  */
extern void __pthread_prof_init (void);
extern void __pthread_prof_write (void);

/* 2026: wait for another thread from inside a call that holds thread
   switching off: 1 if it yielded (or there was nothing to yield to), 0 if
   the hold is nested and it mustn't yield (pthread/heldwait.c).  */
extern int __pthread_held_wait (int __cancel);

/* Assembly functions */

/* Prevent the callevery interrupt from initialising a context switch.  */
extern int __pthread_disable_ints (void);
/* Allow the callevery interrupt from initialising a context switch.  */
extern int __pthread_enable_ints (void);
/* Initialise a context save area.  */
extern void __pthread_init_save_area (struct __pthread_saved_context *);
/* Calls alloca cleanup functions on thread exit.  */
extern void __pthread_exit (void);

/* Prevent the callevery interrupt from initialising a context switch,
   and register a function to reenable them when the current function
   returns.  */
extern void __pthread_protect_unsafe (void);

/* Should be placed at the beginning of a function body for a
   thread safe function that is defined as a cancellation point.  */
#define PTHREAD_SAFE_CANCELLATION \
  do \
    { \
      if (__ul_global.pthread_system_running) \
        pthread_testcancel (); \
    } while (0);

/* Should be placed at the beginning of a function body for a
   function that is not reentrant.  */
#define PTHREAD_UNSAFE \
  do \
    { \
      if (__ul_global.pthread_system_running) \
        __pthread_protect_unsafe (); \
    } while (0);

/* Should be placed at the beginning of a function body for a
   function that is not reentrant and is also defined as a cancellation
   point.  */
#define PTHREAD_UNSAFE_CANCELLATION \
  do \
    { \
      if (__ul_global.pthread_system_running) \
        { \
          pthread_testcancel (); \
          __pthread_protect_unsafe (); \
        } \
    } while (0);

__END_DECLS

#endif
