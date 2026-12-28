/* Written by Alex Waugh.
   Copyright (c) 2002, 2003, 2004, 2005, 2006, 2008 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <pthread.h>
#include <stdlib.h>

#include <internal/os.h>
#include <internal/unix.h>
#include <internal/sigstate.h>

/* Called whenever there is an error that would not be sensible to continue
   running after. */
void
__pthread_fatal_error (const char *msg)
{
  __pthread_stop_ticker ();
  __os_print ("\r\npthreads: ***fatal error, aborting***\r\n");
  __os_print (msg);
  __os_nl ();
  abort ();
}

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
/* A text and an address, without __os_prhex's spaces.  */
static void
print_address (const char *text, unsigned int value)
{
  char hex[10];
  int n = sizeof hex;

  hex[--n] = '\0';
  do
    hex[--n] = "0123456789abcdef"[value & 15];
  while ((value >>= 4) != 0);
  hex[--n] = '&';
  __os_print (text);
  __os_print (hex + n);
}

/* 2026 (P181, asked for by the OpenJDK port): the end of a program that
   waits for a lock with switching held off, saying which lock, who has it
   and who asked: the caller's address, and in a signal handler what look
   like return addresses (they follow a BL or BLX) on its stack, nearest
   first.  Some of those may be left from earlier calls.  The lines are short
   enough to be read in a new TaskWindow.  */
void
__pthread_lock_fatal (const pthread_mutex_t *mutex, const void *caller)
{
  const struct ul_global *gbl = &__ul_global;
  const int handler = gbl->executing_signalhandler != 0;

  print_address ("\r\npthreads: lock ", (unsigned int) (long) mutex);
  print_address (" is held by ", (unsigned int) (long) mutex->owner);
  print_address ("\r\nwanted by ",
		 (unsigned int) (long) __pthread_running_thread);
  print_address (", from ", (unsigned int) (long) caller);
  if (handler)
    {
      const unsigned int *sp = __builtin_frame_address (0);
      const unsigned int *top = gbl->signalhandler_sp;
      int found = 0;

      __os_print ("\r\nCalls on the handler's stack:");
      if (sp < top && top - sp < 0x10000)
	for (; sp < top && found < 24; sp++)
	  {
	    const unsigned int ret = *sp;
	    if ((ret & 3) != 0 || ret < 0x8000 + 4
		|| !__valid_address ((void *) (unsigned long) (ret - 4),
				 (void *) (unsigned long) ret))
	      continue;
	    const unsigned int insn = *(const unsigned int *)
	      (unsigned long) (ret - 4);
	    if ((insn >> 28) == 15 || ((insn & 0x0F000000) != 0x0B000000
				       && (insn & 0x0FFFFFF0) != 0x012FFF30))
	      continue;
	    print_address (found % 4 == 0 ? "\r\n  " : " ", ret);
	    found++;
	  }
    }
  __pthread_fatal_error (handler
			 ? "A signal handler waited for a lock that\r\n"
			   "another thread holds; no other thread can\r\n"
			   "run until the handler returns"
			 : "A lock that another thread holds was waited\r\n"
			   "for with context switching disabled");
  abort ();
}
#endif
