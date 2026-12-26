/* mwcstktest: a program whose threads run on MWC's worker cores leaves no
   dynamic area behind.
   Copyright (c) 2026 David Sharp and UnixLib Developers.

   Their stacks came from ARMEABISupport_MMapOp, whose "mmap#N" areas can't
   be removed: one of 100 MB stayed after each such program, until programs
   couldn't get the address space they needed.  Counts those areas before
   and after making and joining threads on the workers.  Load MWC first. */
#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <swis.h>

#define THREADS 8
#define ROUNDS 5

static int
areas (void)
{
  int n = 0, a = -1;
  while (_swix (OS_DynamicArea, _INR (0, 1) | _OUT (1), 3, a, &a) == NULL
	 && a != -1)
    {
      const char *name = NULL;
      if (_swix (OS_DynamicArea, _INR (0, 1) | _OUT (8), 2, a, &name) == NULL
	  && name != NULL && strncmp (name, "mmap#", 5) == 0)
	n++;
    }
  return n;
}

static void *
work (void *x)
{
  char big[64 * 1024];			/* use the stack */
  memset (big, (int) (long) x + 1, sizeof (big));
  unsigned sum = 0;
  for (unsigned i = 0; i < sizeof (big); i++)
    sum += ((volatile char *) big)[i];
  return (void *) (long) sum;
}

int
main (void)
{
  int before = areas (), bad = 0;
  int workers = pthread_mwc_workers_np ();
  if (workers == 0)
    printf ("mwcstktest: no MWC: ordinary threads only\n");
  pthread_mwc_default_np (1);
  for (int r = 0; r < ROUNDS; r++)
    {
      pthread_t t[THREADS];
      int made[THREADS];
      for (long i = 0; i < THREADS; i++)
	made[i] = pthread_create (&t[i], NULL, work, (void *) i) == 0;
      for (long i = 0; i < THREADS; i++)
	{
	  void *v;
	  if (!made[i] || pthread_join (t[i], &v) != 0
	      || (long) v != (i + 1) * 64 * 1024)
	    bad++;
	}
    }
  int after = areas ();
  printf ("mwcstktest: %d workers; \"mmap#\" areas: %d before, %d after; "
	  "%d threads wrong\n%s\n", workers, before, after, bad,
	  after == before && bad == 0 ? "PASS" : "FAIL");
  return !(after == before && bad == 0);
}
