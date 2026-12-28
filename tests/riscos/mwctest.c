/* Copyright (c) 2026 Andrew Youll.  */
/* mwctest: asking for threads on other cores (5.0.3.13, P14).
   - UnixLib$MWC read by the first pthread_create, in the natural order.
     "env1": this program sets the variable to 1 just before, and puts
     back what was there just after; "env0": whatever is set already
     (normally nothing);
   - pthread_attr_setmwc_np/getmwc_np, pthread_attr_init clearing it, and
     detachstate still working beside it;
   - looking for MWC: a SWI name that doesn't exist means "no MWC"; with
     MWC loaded, what MWC_Info said;
   - threads asked for MWC still run, join and detach on this core
     (nothing uses the answer yet in 5.0.3.13).
   Must print PASS.  */
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <swis.h>

/* incl-local/internal/mwc.h (keep in step) */
struct __ul_mwc
{
  int asked, present, env_read, env;
  unsigned int version, workers, freq, cnt_lo, cnt_hi, cs;
  int reg;
  unsigned int chunk, level;
};
extern struct __ul_mwc __ul_mwc;
extern int __ul_mwc_detect (const char *info_name);
extern int __pthread_mwc_wanted (const pthread_attr_t *attr);

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c) && fails++ < 10) { printf ("WRONG: " __VA_ARGS__); putchar ('\n'); } } while (0)

static void *ret7 (void *a) { (void) a; return (void *) 7; }
static volatile int ran;
static void *mark (void *a) { (void) a; ran = 1; return NULL; }

/* UnixLib$MWC's value into BUF, or -1 if it isn't set.  */
static int
read_var (char *buf, int size)
{
  int len = 0;
  if (_swix (OS_ReadVarVal, _INR(0,4) | _OUT(2), "UnixLib$MWC", buf, size - 1, 0, 3, &len))
    return -1;
  buf[len] = '\0';
  return len;
}

static void
set_var (const char *value)	/* NULL: unset */
{
  if (value)
    _swix (OS_SetVarVal, _INR(0,4), "UnixLib$MWC", value, strlen (value), 0, 0);
  else
    _swix (OS_SetVarVal, _INR(0,4), "UnixLib$MWC", NULL, -1, 0, 0);
}

int
main (int argc, char **argv)
{
  int env1 = argc > 1 && strcmp (argv[1], "env1") == 0;
  char old[64];
  int had = read_var (old, sizeof old);
  int expect = env1 || (had >= 0 && strcmp (old, "1") == 0);
  pthread_attr_t a;
  pthread_t t;
  void *r = NULL;
  int v;

  /* 1. The first pthread_create reads UnixLib$MWC.  */
  if (env1)
    set_var ("1");
  CHECK (__ul_mwc.env_read == 0, "nothing read before the first thread");
  CHECK (pthread_create (&t, NULL, ret7, NULL) == 0 && pthread_join (t, &r) == 0 && r == (void *) 7,
	 "first thread ran");
  if (env1)
    set_var (had >= 0 ? old : NULL);	/* put it back at once */
  CHECK (__ul_mwc.env_read == 1 && __ul_mwc.env == expect, "UnixLib$MWC read by pthread_create as %d (expected %d)",
	 __ul_mwc.env, expect);
  CHECK (__ul_mwc.asked == expect, "MWC looked for only when asked (%d)", __ul_mwc.asked);
  if (env1)
    CHECK (read_var (old, sizeof old) == had, "UnixLib$MWC put back as it was");

  /* 2. The attribute.  */
  memset (&a, 0xFF, sizeof a);	/* leftovers */
  pthread_attr_init (&a);
  CHECK (pthread_attr_getmwc_np (&a, &v) == 0 && v == 0, "pthread_attr_init: not asked");
  CHECK (pthread_attr_setmwc_np (&a, 1) == 0 && pthread_attr_getmwc_np (&a, &v) == 0 && v == 1, "set 1");
  CHECK (pthread_attr_getdetachstate (&a, &v) == 0 && v == PTHREAD_CREATE_JOINABLE, "detachstate still joinable beside the flag");
  CHECK (pthread_attr_setdetachstate (&a, PTHREAD_CREATE_DETACHED) == 0
	 && pthread_attr_getdetachstate (&a, &v) == 0 && v == PTHREAD_CREATE_DETACHED, "detached beside the flag");
  CHECK (pthread_attr_getmwc_np (&a, &v) == 0 && v == 1, "the flag kept by setdetachstate");
  CHECK (pthread_attr_setmwc_np (&a, 0) == 0 && pthread_attr_getmwc_np (&a, &v) == 0 && v == 0, "set 0");
  CHECK (pthread_attr_getdetachstate (&a, &v) == 0 && v == PTHREAD_CREATE_DETACHED, "set 0 keeps detached");
  CHECK (pthread_attr_setmwc_np (&a, 2) == EINVAL && pthread_attr_setmwc_np (NULL, 1) == EINVAL
	 && pthread_attr_getmwc_np (&a, NULL) == EINVAL, "bad arguments: EINVAL");
  a.detachstate = 0x100 | PTHREAD_CREATE_JOINABLE;	/* one stray bit */
  CHECK (pthread_attr_getmwc_np (&a, &v) == 0 && v == 0, "a stray bit doesn't ask for MWC");
  pthread_attr_destroy (&a);

  /* 3. Looking for MWC.  */
  CHECK (__ul_mwc_detect ("MWC_NoSuchSWI") == 0 && __ul_mwc.present == 0 && __ul_mwc.asked == 1, "no such SWI: no MWC");
  errno = 12345;
  int present = __ul_mwc_detect ("MWC_Info");
  CHECK (errno == 12345, "looking leaves errno alone");
  CHECK (__ul_mwc.env == expect, "looking doesn't change what UnixLib$MWC said");
  printf ("MWC: %s", present ? "present" : "not present");
  if (present)
    printf (", version %u, %u workers, counter %u Hz, start %08x%08x / %u cs, register %s, chunk &%X, level %u",
	    __ul_mwc.version, __ul_mwc.workers, __ul_mwc.freq, __ul_mwc.cnt_hi, __ul_mwc.cnt_lo, __ul_mwc.cs,
	    __ul_mwc.reg ? "TPIDRURW" : "TPIDRURO", __ul_mwc.chunk, __ul_mwc.level);
  putchar ('\n');
  if (present)
    CHECK (__ul_mwc.level >= 1 && __ul_mwc.workers >= 1 && __ul_mwc.freq != 0
	   && (__ul_mwc.reg == 0 || __ul_mwc.reg == 1), "MWC_Info's answer is sensible");

  /* 4. Who would go to MWC.  */
  CHECK (__pthread_mwc_wanted (NULL) == (expect && present), "a thread without the attribute");
  pthread_attr_init (&a);
  pthread_attr_setmwc_np (&a, 1);
  CHECK (__pthread_mwc_wanted (&a) == present, "a thread with the attribute: as MWC is present");

  /* 5. Threads asked for MWC still run here, join and detach.  */
  r = NULL;
  CHECK (pthread_create (&t, &a, ret7, NULL) == 0 && pthread_join (t, &r) == 0 && r == (void *) 7,
	 "joinable thread with the flag: ran and joined");
  pthread_attr_setdetachstate (&a, PTHREAD_CREATE_DETACHED);
  CHECK (pthread_create (&t, &a, mark, NULL) == 0, "detached thread with the flag: created");
  for (int i = 0; i < 100 && !ran; i++)
    usleep (10000);
  CHECK (ran, "detached thread with the flag: ran");
  CHECK (pthread_join (t, NULL) != 0, "detached thread: can't be joined");
  pthread_attr_destroy (&a);

  printf ("%d checks, %d wrong\n%s\n", checks, fails, fails ? "FAIL" : "PASS");
  return fails != 0;
}
