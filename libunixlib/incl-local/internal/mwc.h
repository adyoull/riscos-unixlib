/* 2026 (P14): MWC (MultiWorkerCores), the Multicore project's module that
   runs threads on the other cores.  Its interface: Multicore/mwc/
   INTERFACE.md (level 1).  Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#ifndef __INTERNAL_MWC_H
#define __INTERNAL_MWC_H

#include <pthread.h>

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)

/* pthread_attr_setmwc_np keeps its flag in the top half of the
   attribute's detachstate, which otherwise only holds 0 or 1 (the public
   layout of pthread_attr_t can't change).  A 16-bit value rather than one
   bit, so the leftovers in an attribute never passed to pthread_attr_init
   don't ask for MWC by chance (review).  */
#define __PTHREAD_ATTR_MWC_MASK 0xFFFF0000u
#define __PTHREAD_ATTR_MWC      0x4D570000u	/* "MW" */
#define __PTHREAD_ATTR_HAS_MWC(ds) \
  (((unsigned int) (ds) & __PTHREAD_ATTR_MWC_MASK) == __PTHREAD_ATTR_MWC)
/* 2026 (P18): pthread_attr_setmwc_np (attr, 0): not on another core,
   whatever the program asked for every thread.  */
#define __PTHREAD_ATTR_NOMWC    0x4D4E0000u	/* "MN" */
#define __PTHREAD_ATTR_NO_MWC(ds) \
  (((unsigned int) (ds) & __PTHREAD_ATTR_MWC_MASK) == __PTHREAD_ATTR_NOMWC)

/* What MWC_Info said, once asked (pthread/mwc.c).  */
struct __ul_mwc
{
  int asked;		/* 1 once MWC has been looked for (set last) */
  int present;		/* 1 if MWC_Info answered, at a level we know */
  int env_read;		/* 1 once UnixLib$MWC has been read (set last) */
  int env;		/* UnixLib$MWC is "1": every new thread asks for MWC */
  unsigned int version;	/* MWC_Info r0 */
  unsigned int workers;	/* r1: worker cores */
  unsigned int freq;	/* r2: the counter's frequency (Hz) */
  unsigned int cnt_lo, cnt_hi;	/* r3, r4: the counter at MWC's start */
  unsigned int cs;	/* r5: OS_ReadMonotonicTime then */
  int reg;		/* r6: 0 TPIDRURO, 1 TPIDRURW */
  unsigned int chunk;	/* r7: MWC's SWI chunk */
  unsigned int level;	/* r8: interface level */
  /* 2026 (P30): r9 at level 10 (MWC 0.18): the serving word, non-zero
     while core 0 runs a SWI forwarded from another core.  NULL before.  */
  volatile unsigned int *serving;
};

extern struct __ul_mwc __ul_mwc;

/* Look for MWC through the SWI called INFO_NAME ("MWC_Info"; tests pass
   a name that doesn't exist).  Fills in __ul_mwc (asked and present, and
   what MWC_Info said); returns present.  Doesn't touch env.  */
extern int __ul_mwc_detect (const char *info_name);

/* 2026 (P18): set by pthread_mwc_default_np.  */
extern int __ul_mwc_program_default;

/* Read UnixLib$MWC once (env, env_read); returns env.  */
extern int __ul_mwc_read_env (void);

/* Whether a thread made with ATTR (or NULL) would run on another core:
   asked for (the attribute, or UnixLib$MWC) and MWC present.  */
extern int __pthread_mwc_wanted (const pthread_attr_t *attr);

/* 2026 (P16): a stack for THREAD (its stack_size, plus a guard page) from
   UnixLib's own mmap area, or ARMEABISupport_MMapOp if that can't, mapped
   when it's made.  Returns 1 and sets
   thread->mmap_stack and mmap_len; 0 if there isn't the memory; -1 if
   the guard page couldn't be made (then nothing is kept: use an ordinary
   stack, committed).  */
extern int __ul_mwc_new_stack (pthread_t thread);

/* Give back THREAD's mmap stack, if it has one (safe in the scheduler:
   only a SWI).  */
extern void __ul_mwc_free_stack (pthread_t thread);

/* 2026 (P15): map every page of the thread stack HANDLE (from
   ARMEABISupport_StackOp) now, on this core, by loading a byte of each
   from ARM code.  Returns the number of pages, or -1 if the stack's
   bounds couldn't be read.
   Since P16 only a fall-back, for when an mmap stack's guard page can't
   be made.
   The whole stack is then in RAM (1 MB by default) for the thread's life.
   If RAM runs out while mapping, ARMEABISupport's abort handler fails and
   the program gets a data abort here, in pthread_create, rather than
   EAGAIN (review): a "commit" StackOp from ARMEABISupport that returns an
   error would fix that.
   For gate 5, still lazily mapped: mmap pages given back with madvise
   MADV_DONTNEED/MADV_FREE, and any other area mapped on first touch; aux
   threads mustn't be the first to touch them.  */
extern int __ul_commit_stack (void *handle);

/* 2026 (P100): a thread stack in UnixLib's own mmap area, if the program
   asks (sys/mman-pmp.c): 1 made, 0 no memory, -1 not wanted (make the
   usual one).  GUARD bytes of PROT_NONE below it.  And give it back: 1
   if it was one.  */
extern int __ul_own_stack (pthread_t thread, size_t guard);
/* (P194, unix/unix.c) FN (ARG) on the signal handler stack, if this runs on
   a stack in the own mmap area; else it returns.  */
extern void __ul_leave_own_stack (void (*fn) (int), int arg);
extern int __ul_own_stack_free (pthread_t thread);

/* 2026 (P17): gate 5, aux threads running on the worker cores
   (pthread/mwcrun.c).  */

/* Set once the first aux thread is about to be made; then the hold
   (__pthread_disable_ints, PTHREAD_UNSAFE) is also the big cross-core
   lock.  */
extern volatile int __ul_mwc_on;

/* Before the first aux thread (core 0): 1 if aux threads can be made.  */
extern int __ul_mwc_activate (void);
/* Start THREAD on a worker: 0, EAGAIN, or -1 (make it an ordinary
   thread instead; core 0 only).  */
extern int __ul_mwc_start_thread (pthread_t thread);
/* pthread_create without MWC, for the idle thread (pthread/create.c).  */
extern int __pthread_create_core0 (pthread_t *thread,
				   const pthread_attr_t *attr,
				   void *(*start) (void *), void *arg);
extern void __ul_mwc_pthread_exit (pthread_t self, void *status)
  __attribute__ ((noreturn));
extern int __ul_mwc_join (pthread_t tojoin, void **status);
extern void __ul_mwc_main_waits (void) __attribute__ ((noreturn));
extern void __ul_mwc_detach (pthread_t thread);
extern void __ul_mwc_set_name (pthread_t thread);
extern void __ul_mwc_reap (void);

/* Waits: make THREAD runnable (hold taken); wait until made runnable
   (nothing held); a condition wait's deadline (hold taken).  */
extern void __pthread_wake (pthread_t thread);
extern void __pthread_block (void);
extern void __pthread_cond_timeout (pthread_t thread);
/* The calling thread's hold depth; whether it's in a signal handler.  */
extern int __pthread_held (void);
extern int __ul_in_signal_handler (void);

/* The switcher: take the lock if free (1), and let go of it.  */
extern int __ul_bkl_try_core0 (void);
extern void __ul_bkl_untry_core0 (void);

/* Time and sleeping on aux threads: 0 on core 0.  */
#include <stdint.h>
#include <time.h>
extern int __ul_mwc_monotonic_ns (uint64_t *ns);
/* 2026 (P72): the counter read on core 0 (MWC 0.41, level 12, allows
   it); 0 if core 0 may not read it.  */
extern int __ul_mwc_core0_counter (uint64_t *ticks);
extern uint64_t __ul_mwc_ticks_ns (uint64_t ticks);
/* time/clk_gettime.c: core 0's CLOCK_MONOTONIC anchor (a counter value
   and its time in ns), made on the first read; 0 if core 0 doesn't read
   the counter.  */
extern int __ul_monotonic_anchor (uint64_t *ticks, uint64_t *ns);
extern int __ul_mwc_clock (clock_t *cs);
extern int __ul_mwc_sleep_ns (uint64_t ns);
/* 2026 (P179, from Strada): select's sleep on an aux thread, ended by a
   write to an eventfd or a pipe.  The count of those writes (*PIPES: of
   pipes' alone); a sleep of up to NS while the count is still SEEN (0 on
   core 0); a write has been made (PIPE: to a pipe).  */
extern int __ul_mwc_fd_events (int *pipes);
extern int __ul_mwc_fd_sleep (int seen, uint64_t ns);
extern void __ul_mwc_fd_event (int pipe);
/* 2026 (P137): the MWC counter NS nanoseconds from now, for a core-0
   sleep's mwc_deadline; 0 while MWC isn't in use.  */
extern uint64_t __ul_mwc_ticks_after_ns (uint64_t ns);
/* 2026 (P47): the time of day in ns since 1970 on an aux thread, from an
   anchor; 0 on core 0 (read the clock as usual).  */
extern int __ul_mwc_realtime_ns (int64_t *ns);

/* P20: ABSTIME on CLOCK_ID as MWC counter ticks, for a condition wait's
   mwc_deadline; 0 while MWC isn't in use.  Whether THREAD's mwc_deadline
   has passed (core 0's switcher).  */
extern uint64_t __ul_mwc_deadline_ticks (clockid_t clock_id,
					 const struct timespec *abstime);
extern int __ul_mwc_timed_out (pthread_t thread);

/* P22: suspending threads across cores (pthread/np.c).  */
extern int __ul_mwc_suspend (pthread_t thread);
extern int __ul_mwc_resume_thread (pthread_t thread);
extern int __ul_mwc_thread_registers (pthread_t thread, int *regs);
extern void __ul_mwc_suspend_core0 (pthread_t thread);
extern int __ul_mwc_aux_self (void);
/* (P162) Thread priorities on the worker cores (MWC level 16).  */
extern int __ul_mwc_prio_known (void);
extern int __ul_mwc_priority (pthread_t thread, int set, int *prio);
extern int __ul_sched_initial_priority (const pthread_attr_t *attr);
extern int __ul_sched_band (int rt);	/* (P163) */
extern int __ul_sched_nice_band (int n);
/* 2026 (P91): signal/post.c; raise SIGNO for an aux thread's fault.  */
extern void __ul_exception_from_worker (int signo, unsigned int pc,
					unsigned int far, int kind);
/* 2026 (P92): MWC level 14's fault entry (pthread/mwcrun.c).  */
extern void __ul_mwc_fault_entry (void) __attribute__ ((visibility ("hidden")));
/* 2026 (P77): let go of the big lock around a forwarded SWI when the
   caller's own __pthread_disable_ints is the only hold (1 if let go);
   and take it back.  */
extern int __ul_bkl_let_go_for_swi (void);
extern void __ul_bkl_take_back (int __let_go);
/* (P78) One turn of a wait for another thread (core 0: lets MWC's
   callbacks run).  */
extern void __ul_mwc_pause (void);

/* 2026 (P39): give an ended aux thread's malloc cache back to the heap
   (stdlib/alloc.c).  Call with malloc's lock held.  */
extern void __ul_tcache_release_unlocked (pthread_t __t);
extern int __ul_mwc_owner_gone (pthread_t thread);

/* P21: for the UpCall 6 handler (pthread/upcall6.c).  */
extern int __ul_mwc_is_idle (pthread_t thread);
extern int __ul_mwc_forwarding (void);

/* exit (1) / _exit (2) and signals on aux threads, done by core 0.  */
extern void __ul_mwc_exit_if_aux (int how, int status);
extern void __ul_mwc_slot_grown (void);
extern int __ul_mwc_forward_signal (int sig);

/* Exit, exec, vfork (core 0).  */
extern void __ul_mwc_task_exit (void);
extern void __ul_mwc_park (void);
extern void __ul_mwc_resume (void);
extern int __ul_mwc_parked (void);

/* Test builds: a line in the file UnixLib$MWCTrace names, if set (core
   0 only).  */
extern void __ul_mwc_trace (const char *what, unsigned int a, unsigned int b);
/* 2026 (P31): set once exit (), _Exit () or __exit_status () starts;
   munmaps from then on are counted (and the first few traced) with
   UnixLib$MWCTrace set, for Multicore's close lock (4 Dec).  */
extern volatile int __ul_exit_begun;
extern unsigned int __ul_exit_munmaps, __ul_exit_munmap_bytes;

/* sysconf (_SC_NPROCESSORS_ONLN) with UnixLib$MWC=1: workers + 1, or 0.  */
extern int __ul_mwc_processors (void);
extern int __ul_mwc_workers (void);

#endif

#endif
