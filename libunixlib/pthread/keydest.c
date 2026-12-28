/* Written by Alex Waugh.
   Copyright (c) 2002, 2003, 2004, 2005, 2006 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <stdlib.h>
#include <pthread.h>
#include <malloc.h>

#include <internal/unix.h>

/* Separated from key.c to avoid other key functions being
   pulled in by the linker */

/* Call all the destructors of a thread specific key.

   2026 (P135, from riscos-mesa, 17 Dec: OpenJDK's JOGL died at exit in
   libEGL's key destructor, which flushed GL and found Mesa's dispatch
   table key already NULL).  As POSIX says: before each destructor is
   called only that key's value is set to NULL; the thread's other keys,
   with a destructor or not, keep their values, so a destructor can use
   them.  Each node used to be taken off the list and freed before its
   destructor ran, so a destructor saw every key that had gone before it
   (the more recently set ones) as NULL.

   So, in rounds: each round calls, in key order, the destructor of each
   key that has one and a non-NULL value, setting the value to NULL
   first.  A value a destructor sets (its own key's again, or another's
   already passed) waits for the next round; at most
   PTHREAD_DESTRUCTOR_ITERATIONS rounds (it was that many destructor
   calls in all, so a thread with more keys than that missed some).
   Then every node is freed, with switching held off (K13), and the
   remembered node forgotten first (P11).  Destructors are called with
   switching on, as before.  */
void
__pthread_key_calldestructors (void)
{
  for (int round = 0; round < PTHREAD_DESTRUCTOR_ITERATIONS; round++)
    {
      int called = 0, first = 1;
      pthread_key_t last = 0;
      for (;;)
	{
	  void *value = NULL;
	  void (*destructor) (void *) = NULL;
	  struct __pthread_key *next = NULL;

	  __pthread_disable_ints ();
	  /* The next key, in key order, after the last one this round,
	     with a destructor and a value.  */
	  for (struct __pthread_key *k = __pthread_running_thread->keys;
	       k != NULL; k = k->next)
	    if (k->destructor != NULL && k->value.nonconst != NULL
		&& (first || k->keyid > last)
		&& (next == NULL || k->keyid < next->keyid))
	      next = k;
	  if (next != NULL)
	    {
	      value = next->value.nonconst;
	      destructor = next->destructor;
	      next->value.nonconst = NULL;
	      last = next->keyid;
	      first = 0;
	    }
	  __pthread_enable_ints ();
	  if (next == NULL)
	    break;
	  destructor (value);
	  called = 1;
	}
      if (!called)
	break;
    }

  __pthread_disable_ints ();
  struct __pthread_key *key = __pthread_running_thread->keys;
  __pthread_running_thread->keys = NULL;
  __pthread_running_thread->key_cache = NULL;
  while (key != NULL)
    {
      struct __pthread_key *next = key->next;
      free_unlocked (__ul_global.malloc_state, key);
      key = next;
    }
  __pthread_enable_ints ();
}
