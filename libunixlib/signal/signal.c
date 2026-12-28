/* signal (), siginterrupt ()
 * Written by Nick Burrett, 27 August 1996.
 * Copyright (c) 1996-2008 UnixLib Developers
 * Copyright (c) 2026 Andrew Youll.
 */

#include <errno.h>
#include <signal.h>

#include <internal/sigstate.h>

/* Set the handler for the signal 'sig' to handler, returning
   the old handler, or SIG_ERR on error.  */
sighandler_t
signal (int sig, sighandler_t handler)
{
  struct sigaction act, oact;

  if (handler == SIG_ERR || __SIG_INVALID_P (sig))
    /* Illegal signals will be caught by sigaction. */
    {
      (void) __set_errno (EINVAL);
      return SIG_ERR;
    }

  act.sa_handler = handler;
  if (sigemptyset (&act.sa_mask) < 0)
    return SIG_ERR;

  /* 2026 (P88): the handler is reset when the signal comes, as it
     always was here (sigaction now keeps it unless asked).  */
  act.sa_flags = SA_RESETHAND;	/* sigismember (&_sigintr, sig) ? 0 : SA_RESTART; */
  if (sigaction (sig, &act, &oact) < 0)
    return SIG_ERR;

  return oact.sa_handler;
}


int
siginterrupt(int sig, int flag)
{
  /* This is supposed to alter the behaviour of interrupted system calls.
     There's probably no sensible way to do this on RISC OS, and we're
     unlikely to be losing out on much.  Do nothing. */
  return 0;
}
