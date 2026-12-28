/* Written by Martin Piper and Alex Waugh.
   Copyright (c) 2002, 2003, 2004, 2005, 2006, 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <pthread.h>

#include <internal/identity.h>

/* Return the thread id of the currently running thread.  2026 (P13):
   through __ul_self (), so a thread on another core (MWC) gets its own;
   the same as before on the program's own core.  */
pthread_t
pthread_self (void)
{
  return __ul_self ();
}
