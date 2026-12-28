/* Copyright (c) 2026 Andrew Youll.  */
/* A heap past 128 MB (riscos-unixlib 5.0.3.1-rc3).

   RISC OS 5 gives a dynamic area at most 128 MB, so a heap in one area
   stopped there.  UnixLib now carries on in more areas ("<name> 2"...).

   heaptest        allocates 16 MB blocks up to 320 MB (or until memory
                   runs out), fills and checks them, lists the heap's
                   areas, frees them and allocates one 200 MB block
                   (more than one area holds).  PASS if it got past
                   160 MB, the 200 MB block was allocated, and all the
                   memory kept its contents.
   heaptest -check run after the first has quit: PASS if none of its
                   areas are left (this run's own heap area, which has the
                   same name, isn't counted).  */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <kernel.h>
#include <swis.h>

const char *const __dynamic_da_name = "UnixLibTest Heap";
int __dynamic_da_max_size = 512 << 20;

#define BLOCK (16 << 20)
#define MAXBLOCKS 20

/* An address in this program's own heap (set by -check), or NULL.  */
static const char *own_heap;

static int
list_areas (int quiet)
{
  int area = -1, n = 0;
  for (;;)
    {
      _kernel_oserror *e;
      int size, max;
      const char *name, *base;
      e = _swix (OS_DynamicArea, _INR(0,1) | _OUT(1), 3, area, &area);
      if (e || area == -1)
	break;
      if (_swix (OS_DynamicArea, _INR(0,1) | _OUTR(2,3) | _OUT(5) | _OUT(8),
		 2, area, &size, &base, &max, &name))
	continue;
      if (own_heap && strncmp (name, "UnixLibTest Heap", 16) == 0
	  && own_heap >= base && own_heap < base + size)
	{
	  if (!quiet)
	    printf ("  (area %d \"%s\" is this program's own heap)\n",
		    area, name);
	  continue;
	}
      if (strncmp (name, "UnixLibTest Heap", 16) == 0)
	{
	  n++;
	  if (!quiet)
	    printf ("  area %d \"%s\": %d K of %d K\n", area, name,
		    size / 1024, max / 1024);
	}
      else if (!quiet && strncmp (name, "mmap#", 5) == 0)
	printf ("  (also \"%s\": %d K)\n", name, size / 1024);
    }
  return n;
}

int
main (int argc, char **argv)
{
  static unsigned char *b[MAXBLOCKS];
  int i, got = 0, ok = 1, areas;
  void *big;

  if (argc > 1 && strcmp (argv[1], "-check") == 0)
    {
      own_heap = malloc (16);
      areas = list_areas (0);
      printf ("%s: %d UnixLibTest Heap areas left after exit\n",
	      areas ? "FAIL" : "PASS", areas);
      return areas != 0;
    }

  for (i = 0; i < MAXBLOCKS; i++)
    {
      b[i] = malloc (BLOCK);
      if (!b[i])
	break;
      memset (b[i], i + 1, BLOCK);
      got++;
      printf ("\r%d MB", got * 16);
      fflush (stdout);
    }
  printf ("\nallocated %d MB in 16 MB blocks\n", got * 16);
  for (i = 0; i < got; i++)
    {
      size_t j;
      for (j = 0; j < BLOCK; j += 4093)
	if (b[i][j] != (unsigned char) (i + 1))
	  {
	    printf ("block %d changed at %u\n", i, (unsigned) j);
	    ok = 0;
	    break;
	  }
    }
  areas = list_areas (0);
  printf ("%d heap areas\n", areas);

  /* Free the 16 MB blocks first, then one block bigger than an area (a
     4096x4096 OpenTTD map needs 128 MB + 16 bytes).  */
  for (i = 0; i < got; i++)
    free (b[i]);
  big = malloc ((200 << 20));
  printf ("one 200 MB block: %s\n", big ? "allocated" : "refused");
  if (big)
    {
      size_t j;
      memset (big, 0x5a, 200 << 20);
      for (j = 0; j < (200u << 20); j += 4093)
	if (((unsigned char *) big)[j] != 0x5a)
	  {
	    printf ("200 MB block changed at %u\n", (unsigned) j);
	    ok = 0;
	    break;
	  }
      list_areas (0);
    }
  free (big);

  if (got * 16 > 160 && areas > 1 && big && ok)
    printf ("PASS (now run HeapCheck after this has quit)\n");
  else
    printf ("FAIL (%d MB, %d areas, contents %s)\n", got * 16, areas,
	    ok ? "ok" : "changed");
  return 0;
}
