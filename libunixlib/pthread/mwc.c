/* 2026 (P14): asking for threads on other cores (MWC).
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   A program asks with pthread_attr_setmwc_np, for one thread, or with the
   system variable UnixLib$MWC set to 1 before it starts, for every thread
   it creates.  Both are ignored when MWC isn't loaded, so the same
   program runs anywhere.  In this release the answer is worked out but
   not used yet: every thread still runs on the program's own core.  */

#include <errno.h>
#include <pthread.h>
#include <string.h>
#include <swis.h>
#include <kernel.h>

#include <internal/mwc.h>
#include <internal/swiparams.h>
#include <sys/mman.h>

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)

struct __ul_mwc __ul_mwc;

int
__ul_mwc_detect (const char *info_name)
{
  int num, present = 0;
  _kernel_swi_regs r;

  memset (&r, 0, sizeof (r));
  /* By name: MWC's chunk isn't allocated yet (INTERFACE.md).  _swix and
     _kernel_swi leave errno and UnixLib's error buffer alone.  */
  if (_swix (OS_SWINumberFromString, _IN(1) | _OUT(0), info_name, &num) == NULL
      && _kernel_swi (num, &r, &r) == NULL)
    {
      __ul_mwc.version = r.r[0];
      __ul_mwc.workers = r.r[1];
      __ul_mwc.freq = r.r[2];
      __ul_mwc.cnt_lo = r.r[3];
      __ul_mwc.cnt_hi = r.r[4];
      __ul_mwc.cs = r.r[5];
      __ul_mwc.reg = r.r[6];
      __ul_mwc.chunk = r.r[7];
      __ul_mwc.level = r.r[8];
      __ul_mwc.serving = (unsigned int) r.r[8] >= 10
			 ? (volatile unsigned int *) r.r[9] : NULL;
      /* Level 1 or later (later levels only add), a register we know,
	 and at least one worker core.  */
      present = (unsigned int) r.r[8] >= 1 && (r.r[6] == 0 || r.r[6] == 1)
		&& (unsigned int) r.r[1] >= 1;
    }
  /* The answer before the flag that says there is one: a thread switched
     in between sees "not asked" and asks again, which gives the same
     answer (review).  */
  __ul_mwc.present = present;
  /* 2026 (P94, audit F-06): a release store, not a compiler barrier, so
     another core seeing asked sees the answer too.  */
  __atomic_store_n (&__ul_mwc.asked, 1, __ATOMIC_RELEASE);
  return present;
}

int
__ul_mwc_read_env (void)
{
  if (!__atomic_load_n (&__ul_mwc.env_read, __ATOMIC_ACQUIRE))
    {
      /* UnixLib$MWC: "1" means every thread asks.  Read with _swix, so a
	 missing or too-long value leaves errno and the error buffer
	 alone.  */
      char buf[8];
      int len = 0, env = 0;
      if (_swix (OS_ReadVarVal, _INR(0,4) | _OUT(2), "UnixLib$MWC", buf,
		 sizeof (buf) - 1, 0, 3, &len) == NULL
	  && len >= 0 && len < (int) sizeof (buf))
	{
	  buf[len] = '\0';
	  env = strcmp (buf, "1") == 0;
	}
      __ul_mwc.env = env;
      __atomic_store_n (&__ul_mwc.env_read, 1, __ATOMIC_RELEASE);	/* (P94) */
    }
  return __ul_mwc.env;
}

/* 2026 (P15): a thread on another core must find every page of its stack
   mapped: ARMEABISupport maps a thread stack a page at a time, on the
   first touch, by handling the abort on this core (and completes at most
   60 bytes of the access, and gives the first load 0: M3, C10).  So the
   whole stack is mapped here first.  A load, not a store: nothing on the
   stack is changed (only the top page is in use yet).  */
int
__ul_commit_stack (void *handle)
{
  unsigned int lo, hi;
  int pages = 0;

  if (_swix (ARMEABISupport_StackOp, _INR(0,1) | _OUTR(1,2),
	     ARMEABISUPPORT_STACKOP_GET_BOUNDS, handle, &lo, &hi) != NULL
      || lo >= hi)
    return -1;
  for (unsigned int p = (hi - 1) & ~0xFFFu; p >= lo; p -= 0x1000)
    {
      (void) *(volatile const unsigned char *) p;
      pages++;
      if (p < 0x1000)
	break;
    }
  return pages;
}

/* 2026 (P16): a thread for another core gets its stack from
   ARMEABISupport_MMapOp rather than ARMEABISupport's stack allocator:
   the pages are mapped when the block is made (so there's nothing to
   touch, and running out of memory is an error, so pthread_create can
   give EAGAIN), and the lowest page is made PROT_NONE as the guard (a
   stack overflow faults there, as with an ordinary stack).  The block's
   contents are left as they come: a stack needs no zeroing.

   P191 (David Sharp): from UnixLib's own mmap area (sys/mman-pmp.c)
   first, which keeps the pages of a stack that has gone for the next one
   and is removed when the program exits.  ARMEABISupport gives them back
   and claims them again, a page at a time: 1.5 ms a thread on a Pi 4 and
   14.5 ms on an ARMX6, against 0.03 and 0.12 ms.  It also makes a 100 MB
   area for the first stack and removes it after the last, and where RISC OS
   refuses the removal an empty "mmap#0" is left each time, until programs
   can't get the address space they need.
   ARMEABISupport still makes the stack if ours can't.  */
extern void *__pmp_mmap_nozero (size_t len);
extern int __pmp_munmap (void *addr, size_t len, int *result);
extern int __pmp_mprotect (void *addr, size_t len, int prot, int *result);

int
__ul_mwc_new_stack (pthread_t thread)
{
  /* A size near 4 GB would wrap to one page (review).  */
  if (thread->stack_size > (size_t) -1 - 0x2000)
    return 0;
  size_t len = ((thread->stack_size + 0xFFF) & ~(size_t) 0xFFF) + 0x1000;
  void *p = __pmp_mmap_nozero (len);
  if (p != (void *) -1 && p != (void *) -2)
    {
      int r;
      if (__pmp_mprotect (p, 0x1000, PROT_NONE, &r) && r == 0)
	{
	  thread->mmap_stack = p;
	  thread->mmap_len = len;
	  thread->own_stack = 2;	/* (reported as before: np.c) */
	  thread->own_stack_guard = 0x1000;
	  return 1;
	}
      (void) __pmp_munmap (p, len, &r);
    }
  p = NULL;

  /* ARMEABISupport 1.08 leaves a phantom block in its allocator when MAP
     fails for want of memory, and that dynamic area can then never be
     freed (review; noted for Lee Noar).  So don't ask when the free pool
     plainly hasn't got the pages: racy, but it keeps the failure rare.
     Dynamic area 6 is the free pool.  */
  int free_bytes;
  if (_swix (OS_ReadDynamicArea, _IN(0) | _OUT(1), 6, &free_bytes) == NULL
      && (unsigned int) free_bytes < len)
    return 0;

  if (_swix (ARMEABISupport_MMapOp, _INR(0,6) | _OUT(0),
	     ARMEABISUPPORT_MMAPOP_MAP, 0, len,
	     PROT_READ | PROT_WRITE | PROT_EXEC,	/* (P198) */
	     MAP_PRIVATE | MAP_ANON, -1, 0, &p) != NULL
      || p == NULL)
    return 0;
  if (_swix (ARMEABISupport_MMapOp, _INR(0,3),
	     ARMEABISUPPORT_MMAPOP_PROTECT, p, 0x1000, PROT_NONE) != NULL)
    {
      (void) _swix (ARMEABISupport_MMapOp, _INR(0,2),
		    ARMEABISUPPORT_MMAPOP_UNMAP, p, len);
      return -1;
    }
  thread->mmap_stack = p;
  thread->mmap_len = len;
  return 1;
}

void
__ul_mwc_free_stack (pthread_t thread)
{
  if (__ul_own_stack_free (thread))	/* (P100) */
    return;
  if (thread->mmap_stack != NULL)
    {
      (void) _swix (ARMEABISupport_MMapOp, _INR(0,2),
		    ARMEABISUPPORT_MMAPOP_UNMAP, thread->mmap_stack,
		    thread->mmap_len);
      thread->mmap_stack = NULL;
      thread->mmap_len = 0;
    }
}

/* 2026 (P18): pthread_mwc_default_np: every thread the program makes
   asks for MWC unless its attribute says no.  */
int __ul_mwc_program_default;
#define program_default __ul_mwc_program_default

int
__pthread_mwc_wanted (const pthread_attr_t *attr)
{
  /* An explicit "no" wins (P18).  */
  if (attr != NULL && __PTHREAD_ATTR_NO_MWC (attr->detachstate))
    return 0;
  int want = (attr != NULL && __PTHREAD_ATTR_HAS_MWC (attr->detachstate))
	     || program_default || __ul_mwc_read_env ();
  if (!want)
    return 0;
  /* MWC is looked for only once something asks for it.  */
  if (!__atomic_load_n (&__ul_mwc.asked, __ATOMIC_ACQUIRE))
    __ul_mwc_detect ("MWC_Info");
  return __ul_mwc.present;
}

#endif

/* Ask for (ON 1) or not (ON 0) the thread to run on another core under
   MWC.  Ignored when MWC isn't loaded.  */
int
pthread_attr_setmwc_np (pthread_attr_t *attr, int on)
{
  if (attr == NULL || (on != 0 && on != 1))
    return EINVAL;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  attr->detachstate = (attr->detachstate & ~__PTHREAD_ATTR_MWC_MASK)
		      | (on ? __PTHREAD_ATTR_MWC : __PTHREAD_ATTR_NOMWC);
  return 0;
#else
  /* No MWC for this kind of program.  */
  return on ? ENOTSUP : 0;
#endif
}

/* 2026 (P18): ask (ON 1) for every thread the program creates from now
   on to run on another core, except those whose attribute says no
   (pthread_attr_setmwc_np (attr, 0)); ON 0 stops asking (UnixLib$MWC
   still counts).  For a program that can't reach the attributes of the
   threads its libraries make (a Wimp program using libavcodec, say),
   without the global UnixLib$MWC.  Ignored when MWC isn't loaded.  */
int
pthread_mwc_default_np (int on)
{
  if (on != 0 && on != 1)
    return EINVAL;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  program_default = on;
  return 0;
#else
  return on ? ENOTSUP : 0;
#endif
}

/* 2026 (P187, asked for by the QEMU port): how many other cores a thread
   can ask for.  Only asks: nothing is set, and no thread is made.  */
int
pthread_mwc_workers_np (void)
{
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  int saved = errno;
  int n = __ul_mwc_workers ();
  errno = saved;
  return n;
#else
  return 0;
#endif
}

int
pthread_attr_getmwc_np (const pthread_attr_t *attr, int *on)
{
  if (attr == NULL || on == NULL)
    return EINVAL;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  *on = __PTHREAD_ATTR_HAS_MWC (attr->detachstate);
#else
  *on = 0;
#endif
  return 0;
}
