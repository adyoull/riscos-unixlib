/* Copyright (c) 2026 Andrew Youll.  */
/* getenv keeps a thread's last 8 values of RISC OS variables (P186, asked
   for by Strada).  Before threads, on core 0's threads, and on other cores
   if MWC is loaded.  */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <swis.h>
#include <unistd.h>

extern int pthread_attr_setmwc_np (pthread_attr_t *, int);
extern int pthread_mwc_default_np (int);
extern int pthread_mwc_workers_np (void);
static volatile int failures;

static void *
reads (void *arg)
{
  char *v[12], want[12][16];
  (void) arg;
  for (int round = 0; round < 200; round++)
    for (int i = 0; i < 12; i++)
      {
	char name[32];
	snprintf (name, sizeof name, "UnixLibTest$V%d", i);
	snprintf (want[i], sizeof want[i], "value %d", i * 1111);
	v[i] = getenv (name);
	if (getenv ("UnixLibTest$NotSet") != NULL)
	  failures++;
	free (malloc (256));	/* (takes a freed value's place) */
	for (int k = i < 7 ? 0 : i - 7; k <= i; k++)
	  if (v[k] == NULL || strcmp (v[k], want[k]) != 0)
	    {
	      if (failures++ < 5)
		printf ("WRONG: value %d after %d more: \"%s\"\n", k, i - k,
			v[k] ? v[k] : "(none)");
	    }
      }
  return NULL;
}

int
main (void)
{
  for (int i = 0; i < 12; i++)
    {
      char name[32], value[16];
      snprintf (name, sizeof name, "UnixLibTest$V%d", i);
      snprintf (value, sizeof value, "value %d", i * 1111);
      _swix (OS_SetVarVal, _INR(0,4), name, value, strlen (value), 0, 4);
    }
  /* (P187, asked for by QEMU) The workers can be counted without asking
     for them: sysconf's answer stays as it was, until the default is
     set.  UnixLib$MWC and UnixLib$Processors change it: not set here.  */
  if (getenv ("UnixLib$MWC") == NULL && getenv ("UnixLib$Processors") == NULL)
    {
      long s0 = sysconf (_SC_NPROCESSORS_ONLN);
      int w = pthread_mwc_workers_np ();
      long s1 = sysconf (_SC_NPROCESSORS_ONLN);
      pthread_mwc_default_np (1);
      long s2 = sysconf (_SC_NPROCESSORS_ONLN);
      pthread_mwc_default_np (0);
      unsigned int present = _swix (OS_SWINumberFromString, _IN(1),
				    "MWC_Info") == NULL;
      int ok = s0 == 1 && s1 == 1 && s2 == w + 1 && (w > 0) == present;
      printf ("getenvtest: %d worker cores; sysconf says %ld, %ld, and %ld"
	      " with the default set: %s\n", w, s0, s1, s2, ok ? "ok" : "WRONG");
      failures += !ok;
    }
  reads (NULL);
  printf ("getenvtest: before threads: %d wrong\n", failures);
  for (int mwc = 0; mwc < 2; mwc++)
    {
      pthread_t t[4];
      pthread_attr_t a;
      pthread_attr_init (&a);
      pthread_attr_setmwc_np (&a, mwc);
      for (int i = 0; i < 4; i++)
	pthread_create (&t[i], &a, reads, NULL);
      reads (NULL);
      for (int i = 0; i < 4; i++)
	pthread_join (t[i], NULL);
      printf ("getenvtest: 5 threads%s: %d wrong\n",
	      mwc ? ", 4 on other cores with MWC" : " on this core", failures);
    }
  for (int i = 0; i < 12; i++)
    {
      char name[32];
      snprintf (name, sizeof name, "UnixLibTest$V%d", i);
      _swix (OS_SetVarVal, _INR(0,4), name, 0, -1, 0, 0);
    }
  printf ("%s\n", failures ? "FAIL" : "PASS");
  return failures != 0;
}
