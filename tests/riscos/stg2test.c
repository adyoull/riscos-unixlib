/* Copyright (c) 2026 Andrew Youll.  */
/* Strada's stage 2 in small (2026-12-02): a Wimp task whose first thread
   is the pump (Wimp_PollIdle with MWC 0.09's forward word as its poll
   word), and whose busy thread runs on another core (MWC) and faults.
   UnixLib should report the fault, raise SIGSEGV on core 0 and end the
   program, and the desktop should carry on.

   "stg2test free"  the aux thread faults holding nothing.
   "stg2test lock"  it faults holding UnixLib's big lock.
   "stg2test exit"  it calls _exit (3) instead (no fault).
   "stg2test exitfn" it calls exit (3); an atexit handler (as riscos-gtk's)
                    calls Wimp_CloseDown first.
   "stg2test exitmap" as exitfn, and the atexit handler also munmaps two
                    1 MB mappings (P31: with UnixLib$MWCTrace set, the
                    trace names them and counts them).  */

#define _GNU_SOURCE 1
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <swis.h>
#include <unistd.h>
#include <sys/mman.h>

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
extern void __ul_mwc_trace (const char *, unsigned int, unsigned int);
extern void __pthread_disable_ints (void);

#define MWC_SetForwardWord 24

static const char *mode;
static int wimp_handle;

static void *maps[2];

static void
close_down (void)
{
  for (int i = 0; i < 2; i++)
    if (maps[i] != NULL)
      printf ("atexit: munmap %p: %d\n", maps[i], munmap (maps[i], 1 << 20));
  printf ("atexit: Wimp_CloseDown\n");
  _swix (Wimp_CloseDown, _INR(0,1), wimp_handle, 0x4B534154);
}

static void *
worker (void *arg)
{
  (void) arg;
  usleep (100000);
  __ul_mwc_trace ("stg2: worker acts", 0, 0);
  if (strcmp (mode, "exit") == 0)
    _exit (3);
  if (strcmp (mode, "exitfn") == 0 || strcmp (mode, "exitmap") == 0)
    exit (3);
  /* Its guard page: a data abort (address 0 may be readable here, as
     the ZeroPain module allows).  */
  pthread_attr_t a;
  pthread_getattr_np (pthread_self (), &a);
  volatile char *g = (volatile char *) a.stackaddr - 4096;
  if (strcmp (mode, "lock") == 0)
    __pthread_disable_ints ();		/* takes the big lock, never let go */
  return (void *) (int) *g;		/* data abort */
}

int
main (int argc, char **argv)
{
  mode = argc > 1 ? argv[1] : "free";
  setvbuf (stdout, NULL, _IOLBF, 0);
  int mwc = __ul_mwc_detect ("MWC_Info");
  printf ("stg2test %s: MWC %s, level %u\n", mode, mwc ? "present" : "absent",
	  mwc ? __ul_mwc.level : 0);

  int handle = 0;
  int msgs[1] = { 0 };
  if (_swix (Wimp_Initialise, _INR(0,3) | _OUT(1), 310, 0x4B534154,
	     "stg2test", msgs, &handle) != NULL)
    {
      printf ("Wimp_Initialise failed\n");
      return 1;
    }
  wimp_handle = handle;
  if (strcmp (mode, "exitmap") == 0)
    for (int i = 0; i < 2; i++)
      {
	maps[i] = mmap (NULL, 1 << 20, PROT_READ | PROT_WRITE,
			MAP_PRIVATE | MAP_ANON, -1, 0);
	if (maps[i] == MAP_FAILED)
	  maps[i] = NULL;
	else
	  memset (maps[i], 1, 1 << 20);
      }
  atexit (close_down);

  volatile unsigned int *word = NULL;
  if (_swix (OS_Module, _IN(0) | _IN(3) | _OUT(2), 6, 4, &word) != NULL)
    return 1;
  *word = 0;
  int fw = 0;
  if (mwc && __ul_mwc.level >= 7)
    fw = _swix ((__ul_mwc.chunk + MWC_SetForwardWord) | (1 << 17), _IN(0),
		word) == NULL;
  printf ("forward word %p %s\n", (void *) word, fw ? "set" : "not set");

  pthread_attr_t a;
  pthread_attr_init (&a);
  pthread_attr_setmwc_np (&a, 1);
  pthread_attr_setstacksize (&a, 8 * 1024 * 1024);
  pthread_t t;
  if (pthread_create (&t, &a, worker, NULL) != 0)
    {
      printf ("pthread_create failed\n");
      return 1;
    }

  unsigned int block[64], start, now, polls = 0, pollwords = 0;
  _swix (OS_ReadMonotonicTime, _OUT(0), &start);
  do
    {
      for (int i = 0; i < 5; i++)
	usleep (1000);
      _swix (OS_ReadMonotonicTime, _OUT(0), &now);
      int reason = -1;
      _swix (Wimp_PollIdle, _INR(0,3) | _OUT(0),
	     (1 << 22) | (1 << 23), block, now + 1, word, &reason);
      polls++;
      if (reason == 13)
	{
	  *word = 0;
	  pollwords++;
	}
      if (reason == 17 || reason == 18)
	if (block[4] == 0)		/* Message_Quit */
	  break;
      _swix (OS_ReadMonotonicTime, _OUT(0), &now);
    }
  while (now - start < 1000);

  printf ("WRONG: still running after 10 s (%u polls, %u poll-word events)\n",
	  polls, pollwords);
  if (fw)
    _swix ((__ul_mwc.chunk + MWC_SetForwardWord) | (1 << 17), _IN(0), 0);
  _swix (Wimp_CloseDown, _INR(0,1), handle, 0x4B534154);
  return 1;
}
