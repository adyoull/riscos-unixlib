/* Copyright (c) 2026 Andrew Youll.  */
/* mchktest: UnixLib$MallocCheck (P159).
   mchktest ok      many mallocs, reallocs and frees on 4 threads (two
                    asked for other cores): must print PASS with the
                    check on (no false reports), and show the fills.
   mchktest double  frees a block twice: with UnixLib$MallocCheck 1 it
                    must stop with "UnixLib$MallocCheck: free of a bad
                    block" (and an abort); without, nothing is reported.
   mchktest double2 the same with blocks after it, so it isn't the heap's
                    top.
   mchktest wild    frees a pointer into the middle of a block: the same.  */
#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void *
churn (void *arg)
{
  unsigned seed = (unsigned) (size_t) arg;
  void *b[64] = { 0 };
  int bad = 0;
  for (int i = 0; i < 20000; i++)
    {
      seed = seed * 1103515245u + 12345u;
      int k = (seed >> 16) % 64;
      if (b[k])
	{
	  if (seed & 0x100)
	    {
	      char *n = realloc (b[k], 1 + (seed >> 8) % 3000);
	      if (n)
		b[k] = n;
	    }
	  else
	    {
	      free (b[k]);
	      b[k] = NULL;
	    }
	}
      else
	{
	  size_t sz = 1 + (seed >> 8) % (seed & 1 ? 200000 : 3000);
	  b[k] = malloc (sz);
	  if (!b[k])
	    bad++;
	  else
	    memset (b[k], k, sz < 64 ? sz : 64);
	}
    }
  for (int k = 0; k < 64; k++)
    free (b[k]);
  return (void *) (size_t) bad;
}

int
main (int argc, char **argv)
{
  const char *mode = argc > 1 ? argv[1] : "ok";
  const char *v = getenv ("UnixLib$MallocCheck");
  printf ("mchktest %s, UnixLib$MallocCheck %s\n", mode, v ? v : "unset");
  if (strcmp (mode, "ok") == 0)
    {
      unsigned char *p = malloc (100);
      printf ("  new block's first byte &%02X (AA with the check)\n", p[0]);
      free (p);
      unsigned char *c = calloc (100, 1);
      printf ("  calloc's first byte &%02X (always 00)\n", c[0]);
      free (c);
      pthread_t t[4];
      pthread_attr_t at[4];
      int bad = 0;
      for (int i = 0; i < 4; i++)
	{
	  pthread_attr_init (&at[i]);
	  pthread_attr_setmwc_np (&at[i], i >= 2);
	  pthread_create (&t[i], &at[i], churn, (void *) (size_t) (i + 1));
	}
      for (int i = 0; i < 4; i++)
	{
	  void *r;
	  pthread_join (t[i], &r);
	  bad += (int) (size_t) r;
	}
      printf ("%s: 4 threads x 20000 malloc/realloc/free\n",
	      bad ? "FAIL" : "PASS");
      return bad != 0;
    }
  char *p = malloc (64);
  if (strcmp (mode, "double2") == 0)
    (void) malloc (64);		/* p isn't next to the heap's top */
  if (strcmp (mode, "double") == 0 || strcmp (mode, "double2") == 0)
    {
      free (p);
      printf ("  freeing it again...\n");
      fflush (stdout);
      free (p);
    }
  else
    {
      printf ("  freeing p+16...\n");
      fflush (stdout);
      free (p + 16);
    }
  printf ("  not stopped (expected only without the check)\n");
  return 0;
}
