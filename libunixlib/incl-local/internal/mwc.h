/* 2026 (P14): MWC (MultiWorkerCores), the Multicore project's module that
   runs threads on the other cores.  Its interface: Multicore/mwc/
   INTERFACE.md (level 1).  Copyright (c) 2026 UnixLib Developers.  */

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
};

extern struct __ul_mwc __ul_mwc;

/* Look for MWC through the SWI called INFO_NAME ("MWC_Info"; tests pass
   a name that doesn't exist).  Fills in __ul_mwc (asked and present, and
   what MWC_Info said); returns present.  Doesn't touch env.  */
extern int __ul_mwc_detect (const char *info_name);

/* Read UnixLib$MWC once (env, env_read); returns env.  */
extern int __ul_mwc_read_env (void);

/* Whether a thread made with ATTR (or NULL) would run on another core:
   asked for (the attribute, or UnixLib$MWC) and MWC present.  */
extern int __pthread_mwc_wanted (const pthread_attr_t *attr);

/* 2026 (P16): a stack for THREAD (its stack_size, plus a guard page) from
   ARMEABISupport_MMapOp, mapped when it's made.  Returns 1 and sets
   thread->mmap_stack and mmap_len; 0 if there isn't the memory; -1 if
   the guard page couldn't be made (then nothing is kept: use an ordinary
   stack, committed).  Only SWIs: no UnixLib lock is taken.  */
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

#endif

#endif
