/* NP thread functions (np = non-portable GNU extensions)
   Written by Lee Noar.
   Copyright (c) 2015-2019 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

/* The functions contained within this file were written using the information
   given at <http://linux.die.net>.  */

#include <ucontext.h>
#include <string.h>
#include <pthread.h>
#include <errno.h>
#include <kernel.h>
#include <swis.h>
#include <internal/swiparams.h>
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
#  include <internal/mwc.h>
#endif

/* <http://linux.die.net/man/3/pthread_getattr_np>
 * 
 * The pthread_getattr_np() function initializes the thread attributes
 * object referred to by 'attr' so that it contains actual attribute
 * values describing the running thread 'thread'.
 */
int
pthread_getattr_np(pthread_t thread,
		   pthread_attr_t *attr)
{
#if __UNIXLIB_CHUNKED_STACK
  _kernel_stack_chunk *stack;

  if (!thread || !attr)
    return EINVAL;

  stack = (_kernel_stack_chunk *)thread->stack;
  if (!stack || stack->sc_mark != 0xf60690ff)
    return ESRCH;

  /* FIXME: Should we ignore the 536? */
  attr->stackaddr = (char *)stack + 536;
  attr->stacksize = stack->sc_size - 536;
  attr->guardsize = 0;
#else
  if (!thread || !attr)
    return EINVAL;

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P16): a thread for another core's mmap stack: the guard page
     is the lowest.  Both read once, so a clean-up in between can't mix
     them (review).  */
  void *mstack = *(void *volatile *) &thread->mmap_stack;
  size_t mlen = *(volatile size_t *) &thread->mmap_len;
  /* (P100) A stack in UnixLib's mmap area: as glibc reports one, the
     range from the guard's start and the guard's size.  (2: there too,
     but made by __ul_mwc_new_stack, and reported as those are, below.)  */
  if (mstack != NULL && thread->own_stack == 1)
    {
      attr->stackaddr = mstack;
      attr->stacksize = mlen;
      attr->guardsize = thread->own_stack_guard;
      return 0;
    }
  if (mstack != NULL && mlen > 0x1000)
    {
      attr->stackaddr = (char *) mstack + 0x1000;
      attr->stacksize = mlen - 0x1000;
      attr->guardsize = 0x1000;
      return 0;
    }
#endif
  if (!thread->stack)
    return ESRCH;

  _swix(ARMEABISupport_StackOp, _INR(0,1)|_OUT(1),
				ARMEABISUPPORT_STACKOP_GET_BOUNDS,
				thread->stack,
				&attr->stackaddr);
  _swix(ARMEABISupport_StackOp, _INR(0,1)|_OUTR(1,2),
				ARMEABISUPPORT_STACKOP_GET_SIZE,
				thread->stack,
				&attr->stacksize,
				&attr->guardsize);
#endif

  return 0;
}

/* <http://linux.die.net/man/3/pthread_setname_np>
 * 
 * By default, all the threads created using pthread_create() inherit the
 * program name. The pthread_setname_np() function can be used to set a
 * unique name for a thread, which can be useful for debugging
 * multithreaded applications. The thread name is a meaningful C language
 * string, whose length is restricted to PTHREAD_MAX_NAMELEN_NP characters,
 * including the terminating null byte. The thread argument specifies the
 * thread whose name is to be changed; name specifies the new name.
 */
int
pthread_setname_np (pthread_t thread,
		    const char *name)
{
  if (strlen (name) > PTHREAD_MAX_NAMELEN_NP - 1)
    return ERANGE;

  strcpy (thread->name, name);
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  __ul_mwc_set_name (thread);	/* (P18: for MWC's monitor) */
#endif

  return 0;
}

/* The pthread_getname_np() function can be used to retrieve the name of
 * the thread. The thread argument specifies the thread whose name is to
 * be retrieved. The buffer name is used to return the thread name;
 * len specifies the number of bytes available in name.
 * The buffer specified by name should be at least PTHREAD_MAX_NAMELEN_NP
 * characters in length.
 * The returned thread name in the output buffer will be null terminated.
 */
int
pthread_getname_np (pthread_t thread,
		    char *name,
		    size_t len)
{
  if (len < PTHREAD_MAX_NAMELEN_NP)
    return ERANGE;

  strcpy (name, thread->name);

  return 0;
}

/* The current thread can not be suspended which also means that if there
 * is only one thread, then that cannot be suspended.
 * These functions are RISC OS specific and not portable. They were added
 * to aid in porting libraries that require this functionality.
 */
int
pthread_suspend_thread(pthread_t thread)
{
  if (!thread || thread == __pthread_running_thread)
    return EINVAL;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P22): a thread on another core is stopped by MWC (MWC 0.08,
     level 6; ENOTSUP before).  A thread on this core suspended from
     another core is skipped by the switcher from its next switch: wait
     for that.  */
  if (thread->mwc_aux)
    return __ul_mwc_suspend (thread);
  if (__ul_mwc_aux_self ())
    {
      __ul_mwc_suspend_core0 (thread);
      return 0;
    }
#endif

  __atomic_store_n (&thread->suspended, 1, __ATOMIC_SEQ_CST);

  return 0;
}

int
pthread_resume_thread(pthread_t thread)
{
  if (!thread)
    return EINVAL;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  if (thread->mwc_aux)
    return __ul_mwc_resume_thread (thread);	/* (P22) */
#endif

  __atomic_store_n (&thread->suspended, 0, __ATOMIC_SEQ_CST);

  return 0;
}

int
pthread_get_thread_registers(pthread_t thread, mcontext_t *buffer)
{
  if (!thread || !buffer)
    return EINVAL;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P22): MWC keeps the registers of a thread on another core,
     while it is suspended.  */
  if (thread->mwc_aux)
    return __ul_mwc_thread_registers (thread, (int *) buffer->gregs);
  if (thread->saved_context == NULL)
    return ENOTSUP;
#endif

  memcpy (buffer->gregs, thread->saved_context->r, sizeof(gregset_t));
  /* FIXME: Do we need to copy the FP/VFP regs as well?  */

  return 0;
}
