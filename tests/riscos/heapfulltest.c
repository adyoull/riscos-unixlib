/* Copyright (c) 2026 Andrew Youll.  */
/* heapfulltest: malloc past the end of the heap's dynamic area (W37).

   The heap is capped at 8 MB, so malloc soon has to take memory through
   mmap.  Before W37 the mmap areas' bookkeeping came from calloc, which
   went back into malloc -> mmap until the stack overflowed (seen as
   "UnixLib detected stack overflow" in WebKit 2.52's jsc).  Now each
   allocation either succeeds or returns NULL.

   Allocates 64 KB blocks (and a 100-byte calloc after each) up to 200 MB,
   checks every block is usable, frees everything, allocates again.
   Prints PASS or FAIL lines; run from an Obey with WimpSlot.  */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int __dynamic_da_max_size = 8 * 1024 * 1024;
const char * const __dynamic_da_name = "HeapFull Heap";

#define BLOCK (64 * 1024)
#define MAXBLOCKS 3200		/* 200 MB */

static char *blocks[MAXBLOCKS];
static char *smalls[MAXBLOCKS];

static int
fill (const char *pass)
{
  int n = 0, nulls = 0;
  for (n = 0; n < MAXBLOCKS; n++)
    {
      blocks[n] = malloc (BLOCK);
      if (!blocks[n])
	{
	  nulls++;
	  break;
	}
      memset (blocks[n], n & 0xFF, BLOCK);
      smalls[n] = calloc (1, 100);
      if (smalls[n])
	smalls[n][99] = (char) n;
    }
  int bad = 0;
  for (int i = 0; i < n; i++)
    {
      if (blocks[i][0] != (char) (i & 0xFF)
	  || blocks[i][BLOCK - 1] != (char) (i & 0xFF))
	bad++;
      if (smalls[i] && smalls[i][99] != (char) i)
	bad++;
    }
  printf ("%s: %d blocks of 64 KB (%d MB)%s, %d wrong\n", pass, n,
	  n / 16, nulls ? ", then malloc gave NULL" : "", bad);
  for (int i = 0; i < n; i++)
    {
      free (blocks[i]);
      free (smalls[i]);
    }
  return bad == 0 && n > 8 * 16;	/* more than the heap's 8 MB */
}

int
main (void)
{
  printf ("heapfulltest: heap capped at 8 MB, malloc past it\n");
  fflush (stdout);
  int ok1 = fill ("first");
  int ok2 = fill ("again");
  printf ("%s: past the heap's end, malloc goes on through mmap\n",
	  ok1 && ok2 ? "PASS" : "FAIL");
  return ok1 && ok2 ? 0 : 1;
}
