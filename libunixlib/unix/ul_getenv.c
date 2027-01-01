/* Manipulate Unix-style environment variables.
   Copyright (c) 2004-2010 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <swis.h>

#include <internal/os.h>
#include <internal/unix.h>
#include <pthread.h>

/* #define DEBUG 1 */
#ifdef DEBUG
#  include <sys/debug.h>
#endif
 
/* This global variable is our current environment.  This can be inherited
   from parent (then __ul_global.last_environ is NULL), or allocated ourselves
   (then __ul_global.last_environ is non-NULL).  */
char **environ = NULL;


/* Get environment value from OS and copy into BUF and return a pointer to BUF.
   If no match found then return NULL.  If BUF is NULL, then allocate space
   as necessary, otherwise BUFLEN is length of supplied buffer.
   If buf is NULL and call is not NULL then an enumeration is taking place,
   so only return variables that are prefixed by UnixEnv$ or have no $ in
   their name.  You should continue enumerating until *call is NULL on exit
   and ignore NULL results during this enumeration loop.  */
char *
__getenv_from_os (const char *name, char *buf, size_t buflen, char **call)
{
  char *new_buf;
  _kernel_oserror *err;
  int regs[10];
  int namelen = 0;
  int origcall = call ? (int)*call : 0;
  char *found = NULL;

  /* Check illegal argument combination.  */
  if (buflen == 0 && buf != NULL)
    {
      (void) __set_errno (EINVAL);
      return NULL;
    }

  /* 2026 (P138): a value (not an enumeration) is read straight into a
     buffer of FIRST_TRY bytes: one OS_ReadVarVal rather than two (one for
     the length, then one for the value), which on another core (MWC) is
     one round trip to core 0 rather than two.  Macros and numbers are
     expanded as before (reason 3).  A value that doesn't fit (error
     &1E4) takes the old way.  */
  if (buf == NULL && call == NULL)
    {
      enum { FIRST_TRY = 256 };
      char *try_buf = malloc (FIRST_TRY);
      if (try_buf == NULL)
	return NULL;
      regs[0] = (int) name;
      regs[1] = (int) try_buf;
      /* One less than the size so it can be terminated below.  */
      regs[2] = FIRST_TRY - 1;
      regs[3] = 0;
      regs[4] = 3;
      err = __os_swi (OS_ReadVarVal, regs);
      if (!err && regs[2] >= 0 && regs[2] < FIRST_TRY - 1)
	{
	  /* Not trimmed with realloc: that made a short value slower on
	     core 0 than the two SWIs (Pi 4: 2000 reads 3.2 ms before,
	     8.6 ms with realloc).  */
	  try_buf[regs[2]] = '\0';
	  return try_buf;
	}
      free (try_buf);
      if (err && *(int *) err != 0x1E4)
	{
	  /* Not found (or another error): as below.  Do not set the
	     errno if the variable was not found.  */
	  if (regs[2] != 0)
	    __ul_seterr (err, EOPSYS);
	  return NULL;
	}
      /* Too long for the first try: the old way.  */
    }

  if (buf == NULL)
    {
      /* Find size of buffer required.  */
      regs[0] = (int) name;
      regs[1] = 0;
      regs[2] = -1;
      regs[3] = origcall;
      regs[4] = 0;
      __os_swi (OS_ReadVarVal, regs);
      buflen = -regs[2];	/* equivalent to ~regs[2] + 1;  */

      if (call)
        {
          /* We are trying to enumerate everything that needs adding
             to the environment, so filter out variables that we are
             not interested in. */
          char *dollar;

          *call = found = (char *) (__UINTPTR_TYPE__) (unsigned int) regs[3];
          if (!found) return NULL;

          namelen = strlen (found) + 1;
          dollar = strchr (found, '$');

          /* Anything with two $ in must be a RISC OS variable. */
          if (dollar && strchr (dollar + 1, '$'))
            return NULL;

          if (dollar)
            {
              if (strncmp (found, __UNIX_ENV_PREFIX,
			   sizeof (__UNIX_ENV_PREFIX) - 1) == 0)
                {
                  /* We need to strip the prefix off before adding it to the
                     environment. */
                  found += sizeof (__UNIX_ENV_PREFIX) - 1;
                  namelen -= sizeof (__UNIX_ENV_PREFIX) - 1;
                }
              else
                {
                  /* Anything with a $ that is not prefixed with UnixEnv$ is
                     a RISC OS variable. */
                  return NULL;
                }
            }

          buflen += namelen;
        }

      /* We cannot find the length of environment variables which are macro
	 expanded, so we need to loop until buffer is large enough to hold
	 the expanded value. The buffer is doubled in size each iteration.  */
      do
	{
	  if ((buf = malloc (buflen)) == NULL)
	    return NULL;
	  regs[0] = (int) name;
	  regs[1] = (int) buf + namelen;
	  /* One less than buf size so can zero terminate below.  */
	  regs[2] = buflen - 1 - namelen;
	  regs[3] = origcall;
	  regs[4] = 3;
	  err = __os_swi (OS_ReadVarVal, regs);
	  if (!err)
	    {
	      if (call)
	        {
	          memcpy(buf, found, namelen - 1);
	          buf[namelen - 1] = '=';
	        }

	      /* Zero terminate and return trimmed buffer.  */
	      buf[regs[2] + namelen] = '\0';
	      new_buf = realloc (buf, namelen + regs[2] + 1);
	      return new_buf ? new_buf : buf;
	    }
	  /* Contains nothing of use, so bin it and start afresh next loop.  */
	  free (buf);
	  buflen = buflen << 1;
	}
      while (* (int *) (__UINTPTR_TYPE__) (unsigned int) regs[0] == 0x1E4);
      /* Buffer overflow error is (as per usual for Acorn) ill defined.
         It appears that on buffer overflow R[2] == R[2] entry (ie
         *X*OS_ReadVarVal has just written the last possible character that
         will fit into the buffer, and upon checking to see that it can fit the
         next in it returns the error). Interestingly, for a macro that expands
         to 55 characters, a buffer of 55 gives an overflow error. A buffer of
         56 is needed, but only 55 bytes are written. D'oh.

         Seems safer to test for the error number 0x1E4 which as per usual is
         not documented as the code for buffer overflow, in case we get back
         R2 unaltered due to some other wierd error.  */

      /* The variable isn't a macro and OS_ReadVarVal returned an error.
	 Do not set the errno if the variable was not found. */
      if (regs[2] != 0)
	__ul_seterr (err, EOPSYS);
      return NULL;
    }
  else
    {
      regs[0] = (int) name;
      regs[1] = (int) buf;
      /* One less than buf size so can zero terminate below.  */
      regs[2] = buflen - 1;
      regs[3] = 0;
      regs[4] = 3;
      err = __os_swi (OS_ReadVarVal, regs);
      if (err)
	{
	  /* Do not set the errno if the variable was not found. */
	  if (regs[2] != 0)
	    __ul_seterr (err, EOPSYS);
	  return NULL;
	}
    }

  buf[regs[2]] = '\0';
  return buf;
}

/* Lookup NAME in the environment and return value if found.  */
static char *
__getenv_from_env (const char *name)
{
  const size_t len = strlen (name);
  char **ep;

  PTHREAD_UNSAFE

#ifdef DEBUG
  debug_printf ("-- __getenv_from_env: name='%s', environ=%p\n", name, environ);
#endif

  if (environ != NULL)
    for (ep = environ; *ep; ep++)
      if (!strncmp (*ep, name, len) && (*ep)[len] == '=')
	return &(*ep)[len + 1];

  return NULL;
}

/* Lookup an environment variable. If the name contains a $ then we assume
   it is a RISC OS system variable and get it's value from the OS. If the
   name doesn't contain a $ then we look the value up in the program's
   private environment.
   Return found value or NULL.  */
/* 2026 (P124): the value of a RISC OS variable is a buffer from
   __getenv_from_os that the next call frees.  It was one buffer for the
   whole program: two threads calling getenv freed each other's (and freed
   it twice), corrupting the heap.  Found with mwcruntest regcheck on the
   ARMX6 (three threads on other cores reading Wimp$ScrapDir: the bytes
   "SCSI" in a freed block's links, and a data abort freeing a thread's
   malloc cache at pthread_join); a thread switch on core 0 between the
   free and the store could do the same.  Once threads exist, each thread
   has its own buffer (thread-specific data, freed when the thread ends),
   so a value stays valid until the same thread's next call, as before for
   a single thread.  Before any thread exists, the one buffer is used as
   before.  */
/* 2026 (P157): the key is made under UnixLib's hold, not with
   pthread_once.  getenv is called with the hold already taken (by
   __pwddefault, the own mmap area's set-up, mmap's logging, riscosify's
   first call), and pthread_once may wait on a mutex or condition: on a
   thread on another core that wait slept owning the big lock, so the
   thread making the key, which needs the lock, never finished (review
   of GTK's report, 20 Dec).  The hold is taken again here (it nests), so
   two threads can't both make it.  0 not yet, 1 made, -1 failed.  */
/* 2026 (P186, asked for by Strada): the last GETENV_KEEP values stay valid,
   not only the last one.  C allows the next call to change what the last
   one gave, but ported programs read two variables and then use the
   first: that was freed memory.  A variable that isn't set takes no
   place.  */
#define GETENV_KEEP 8
struct getenv_ring
{
  unsigned int next;		/* the oldest: the next to go */
  char *value[GETENV_KEEP];
};

static pthread_key_t getenv_key;
static int getenv_key_ok;

static void
getenv_ring_free (void *ring)
{
  struct getenv_ring *r = ring;
  for (int i = 0; i < GETENV_KEEP; i++)
    free (r->value[i]);
  free (r);
}

static void
getenv_ring_add (struct getenv_ring *r, char *val)
{
  char *old = r->value[r->next];
  r->value[r->next] = val;
  r->next = (r->next + 1) % GETENV_KEEP;
  free (old);
}

static void
getenv_key_make (void)
{
  if (__atomic_load_n (&getenv_key_ok, __ATOMIC_ACQUIRE) != 0)
    return;
  __pthread_disable_ints ();
  if (getenv_key_ok == 0)
    {
      pthread_key_t k;
      int ok = pthread_key_create (&k, getenv_ring_free) == 0;
      /* (review) If making it called getenv again (malloc's logging),
	 that call made one: keep it, give this one back.  */
      if (getenv_key_ok != 0)
	{
	  if (ok)
	    pthread_key_delete (k);
	}
      else
	{
	  if (ok)
	    getenv_key = k;
	  __atomic_store_n (&getenv_key_ok, ok ? 1 : -1, __ATOMIC_RELEASE);
	}
    }
  __pthread_enable_ints ();
}

char *
getenv (const char *name)
{
  if (strchr (name, '$'))
    {
      /* (Kept as it is once threads exist: another may be using them.)  */
      static struct getenv_ring before_threads;
      char *val = __getenv_from_os (name, NULL, 0, NULL);

      if (val == NULL)
	return NULL;
      if (!__ul_global.pthread_system_running)
	{
	  getenv_ring_add (&before_threads, val);
	  return val;
	}
      getenv_key_make ();
      if (getenv_key_ok > 0)
	{
	  struct getenv_ring *r = pthread_getspecific (getenv_key);
	  if (r == NULL)
	    {
	      struct getenv_ring *made = calloc (1, sizeof (*made));
	      /* (calloc's logging may have called getenv: then there is one.)  */
	      r = pthread_getspecific (getenv_key);
	      if (r != NULL)
		free (made);
	      else if (made != NULL)
		{
		  if (pthread_setspecific (getenv_key, made) == 0)
		    r = made;
		  else
		    free (made);
		}
	    }
	  if (r != NULL)
	    getenv_ring_add (r, val);
	}
      /* (Without a key or a ring the value is never freed: a small leak, not a
	 buffer another thread may still be reading.)  */
      return val;
    }
  else
    return __getenv_from_env (name);
}
