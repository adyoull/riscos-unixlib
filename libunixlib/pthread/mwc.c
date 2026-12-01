/* 2026 (P14): asking for threads on other cores (MWC).
   Copyright (c) 2026 UnixLib Developers.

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
      /* Level 1 or later (later levels only add), a register we know,
	 and at least one worker core.  */
      present = (unsigned int) r.r[8] >= 1 && (r.r[6] == 0 || r.r[6] == 1)
		&& (unsigned int) r.r[1] >= 1;
    }
  /* The answer before the flag that says there is one: a thread switched
     in between sees "not asked" and asks again, which gives the same
     answer (review).  */
  __ul_mwc.present = present;
  __asm__ volatile ("" ::: "memory");
  __ul_mwc.asked = 1;
  return present;
}

int
__ul_mwc_read_env (void)
{
  if (!__ul_mwc.env_read)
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
      __asm__ volatile ("" ::: "memory");
      __ul_mwc.env_read = 1;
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

int
__pthread_mwc_wanted (const pthread_attr_t *attr)
{
  int want = __ul_mwc_read_env ()
	     || (attr != NULL && __PTHREAD_ATTR_HAS_MWC (attr->detachstate));
  if (!want)
    return 0;
  /* MWC is looked for only once something asks for it.  */
  if (!__ul_mwc.asked)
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
		      | (on ? __PTHREAD_ATTR_MWC : 0);
  return 0;
#else
  /* No MWC for this kind of program.  */
  return on ? ENOTSUP : 0;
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
