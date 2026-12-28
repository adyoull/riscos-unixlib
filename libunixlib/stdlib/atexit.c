/* atexit (), __cxa_atexit (), __cxa_finalize ()
 * Copyright (c) 2000-2015 UnixLib Developers
 * Copyright (c) 2026 Andrew Youll.
 * 
 * For __TARGET_SCL__ we don't have access to the atexit mechanism. Here
 * we maintain our own list of finalizer functions and use the SCL atexit
 * to ensure that they are all called at program exit.
 * For __TARGET_UNIXLIB__, this is the atexit mechanism.
 */

#include <errno.h>
#include <stdlib.h>

#ifndef __TARGET_SCL__
#include <pthread.h>
#include <internal/unix.h>
#endif

#include <internal/linklist.h>
#if defined (__ARM_EABI__) && !defined (__TARGET_SCL__)
#include <internal/mwc.h>
#endif

typedef struct atexit_entry
{
  __link_header link;

  void (*func)(void *);
  void *arg;
  void *dso_handle;
  unsigned called : 1;
} atexit_entry;

static __link_list atexit_function_list;

#ifdef __TARGET_SCL__
static void
__scl_finalize (void)
{
  __cxa_finalize (NULL);
}
#endif

int
__cxa_atexit(void (*destructor)(void *),
	     void *arg,
	     void *dso_handle)
{
#ifdef __TARGET_SCL__
  static int __scl_register_finalize;

  if (!__scl_register_finalize)
    {
      atexit (__scl_finalize);
      __scl_register_finalize = 1;
    }
#else
  PTHREAD_UNSAFE
#endif

  if (destructor == NULL)
    return __set_errno (EINVAL);

  atexit_entry *entry = malloc (sizeof (atexit_entry));
  if (entry == NULL)
    return __set_errno (ENOMEM);

  __linklist_init_link (&entry->link);
  __linklist_add_to_front (&atexit_function_list, &entry->link);

  entry->func = destructor;
  entry->arg = arg;
  entry->dso_handle = dso_handle;
  entry->called = 0;

  return 0;
}

/* When __cxa_finalize(d) is called, it shall walk the termination function list,
 * calling each in turn if d matches the handle of the termination function entry.
 * If d is NULL, it shall call all the termination funtions.
 */
void
__cxa_finalize(void *dso_handle)
{
  atexit_entry *entry, *next;
  int call;

  /* 2026: thread switching is only held off while the list is read and
     an entry marked, not while the handler runs.  Before, the whole walk
     was PTHREAD_UNSAFE, so a handler that waited for another thread
     (pthread_join, SDL_WaitThread in a C++ destructor or atexit function)
     hit __pthread_fatal_error in pthread_yield and the program aborted as
     it quit.  */
#ifndef __TARGET_SCL__
#  define FINALIZE_LOCK() \
  do { if (__ul_global.pthread_system_running) __pthread_disable_ints (); } while (0)
#  define FINALIZE_UNLOCK() \
  do { if (__ul_global.pthread_system_running) __pthread_enable_ints (); } while (0)
#else
#  define FINALIZE_LOCK() do { } while (0)
#  define FINALIZE_UNLOCK() do { } while (0)
#endif

  FINALIZE_LOCK ();
  entry = (atexit_entry *)__linklist_first (&atexit_function_list);
  FINALIZE_UNLOCK ();

  /* __cxa_atexit adds handlers to the front of the list, so running through
   * it forwards here means that we process the handlers in reverse order as
   * the standard requires.
   * Rather than remove the entries once called, they are simply marked as
   * finished. __cxa_finalize can be called recursively, so removing links
   * from the list can be problematic (the next entry may no longer exist).
   * As __cxa_finalize is called at program exit, the memory loss shouldn't
   * be an issue.
   */
  while (entry)
    {
      FINALIZE_LOCK ();
      next = (atexit_entry *)__linklist_next (&entry->link);
      call = !entry->called
	     && (dso_handle == NULL || dso_handle == entry->dso_handle);
      if (call)
	entry->called = 1;
      FINALIZE_UNLOCK ();

      if (call)
	{
#if defined (__ARM_EABI__) && !defined (__TARGET_SCL__)
	  /* 2026 (P32): during an exit, name each handler before it runs
	     (UnixLib$MWCTrace), so a program that stops in one shows which
	     (Strada's close lock, 4 Dec).  */
	  static unsigned int traced;
	  if (dso_handle == NULL && __ul_exit_begun && traced < 256)
	    {
	      traced++;
	      __ul_mwc_trace ("exit: atexit handler (function, argument)",
			      (unsigned int) entry->func,
			      (unsigned int) entry->arg);
	    }
#endif
#ifndef __TARGET_SCL__
	  __funcall ((*entry->func), (entry->arg));
#else
	  entry->func (entry->arg);
#endif
	}
      entry = next;
    }
#undef FINALIZE_LOCK
#undef FINALIZE_UNLOCK
}

#ifndef __TARGET_SCL__
int
atexit (void (*atexit_function) (void))
{
  return __cxa_atexit ((void (*) (void *))atexit_function, NULL, NULL);
}
#endif

#if defined (__ARM_EABI__) && !defined (__TARGET_SCL__)
/* 2026: the program's .fini_array.  crt0 hands its bounds to the start-up
   code (CRT1_FINI_ARRAY_START/_END) and __main registers this runner with
   atexit () before the program's _init and .init_array run, so the array
   runs at exit after the atexit () functions and the static destructors
   that the constructors register, last entry first, as glibc's
   __libc_csu_fini does.  Nothing used to call it: a C function marked
   __attribute__ ((destructor)) never ran, nor did libgcov's exit hook (no
   .gcda file was ever written).  Found and fixed by Rob Heaton
   (riscos-gcc16, his report 22).  */
static void (**fini_array_start) (void);
static void (**fini_array_end) (void);

static void
__run_fini_array (void)
{
  void (**p) (void) = fini_array_end;

  while (p > fini_array_start)
    {
      void (*fn) (void) = *--p;

      if (fn != NULL && fn != (void (*) (void)) -1)
	{
	  /* (P32) As the atexit handlers.  */
	  __ul_mwc_trace ("exit: .fini_array entry (function, index)",
			  (unsigned int) fn,
			  (unsigned int) (p - fini_array_start));
	  fn ();
	}
    }
}

void
__register_fini_array (void (**start) (void), void (**end) (void))
{
  if (start == NULL || start == end)
    return;

  fini_array_start = start;
  fini_array_end = end;
  atexit (__run_fini_array);
}
#endif
