/* Copyright (c) 2026 Andrew Youll.  */
/* Host test for stdlib/alloc.c (dlmalloc 2.7.2 with UnixLib's changes),
   for P53: the large bins' ring of sizes (fd_nextsize) and 128 bins.
   alloc.c is included, so its bins can be checked directly: after
   every so many operations, each large bin must be in order (largest
   first), the first chunk of each size must be in the ring and the
   others not, the ring must go through the sizes in order both ways,
   and every chunk in the unsorted list must be out of it.  Random
   mallocs, frees, reallocs, callocs and memaligns of 1 byte to 300 KB,
   each block filled with a pattern checked before it goes.  Also: a
   load like Strada's Speedometer (thousands of free large chunks of
   different sizes) takes a few steps per insert, not thousands.  */
#include "../../../libunixlib/stdlib/alloc.c"

#include <stdio.h>
#include <stdlib.h>

struct ul_global __ul_global = { 0, 0, 1, 4096 };
int __heap_new_area_ok, __heap_areas_made;
int __heap_needs_new_area (int incr) { (void) incr; return 0; }
void __pthread_enable_ints (void) {}
void __pthread_disable_ints (void) {}
void
__ul_heap_info (unsigned int *out, const char **what, unsigned int *num,
		const char **mess)
{
  memset (out, 0, 8 * sizeof (*out));
  *what = *mess = NULL;
  *num = 0;
}
_kernel_oserror *
_swix (int swi, unsigned int regs, ...)
{
  static _kernel_oserror e = { 1, "fake" };
  (void) swi; (void) regs;
  return &e;
}

#define ARENA (1u << 30)
static char *arena;
static size_t brk_used;
void *
__internal_sbrk (int incr)
{
  if (incr < 0 || brk_used + incr > ARENA)
    return (void *) -1;
  void *p = arena + brk_used;
  brk_used += incr;
  return p;
}

static int bad;
#define FAIL(...) do { if (bad++ < 10) { printf ("WRONG: " __VA_ARGS__); putchar ('\n'); } } while (0)

static void
check_bins (void)
{
  mstate av = &gbl_state;
  for (mchunkptr q = last (unsorted_chunks (av)); q != unsorted_chunks (av);
       q = q->bk)
    if (!in_smallbin_range (chunksize (q)) && q->fd_nextsize != 0)
      FAIL ("unsorted chunk %p (size %lu) in a ring", (void *) q,
	    (unsigned long) chunksize (q));
  for (int i = NSMALLBINS; i < NBINS; i++)
    {
      mbinptr b = bin_at (av, i);
      if (first (b) == b)
	continue;
      mchunkptr prevhead = 0, firsthead = first (b);
      size_t prev = (size_t) -1;
      int heads = 0;
      for (mchunkptr q = first (b); q != b; q = q->fd)
	{
	  size_t sz = chunksize (q);
	  if (largebin_index (sz) != i)
	    FAIL ("bin %d holds size %zu (bin %d)", i, sz, largebin_index (sz));
	  if (q->fd->bk != q)
	    FAIL ("bin %d: broken fd/bk at %p", i, (void *) q);
	  if (sz > prev)
	    FAIL ("bin %d out of order: %zu after %zu", i, sz, prev);
	  int head = sz != prev;
	  if (head != (q->fd_nextsize != 0))
	    FAIL ("bin %d: chunk of %zu %s", i, sz,
		  head ? "first of its size, not in the ring"
		       : "not first of its size, but in the ring");
	  if (head)
	    {
	      heads++;
	      if (prevhead && prevhead->fd_nextsize != q)
		FAIL ("bin %d: ring skips size %zu", i, sz);
	      if (prevhead && q->bk_nextsize != prevhead)
		FAIL ("bin %d: ring back link wrong at %zu", i, sz);
	      prevhead = q;
	    }
	  prev = sz;
	}
      if (prevhead->fd_nextsize != firsthead
	  || firsthead->bk_nextsize != prevhead)
	FAIL ("bin %d: ring not closed (%d sizes)", i, heads);
    }
}

#define SLOTS 6000
static unsigned char *slot[SLOTS];
static size_t slen[SLOTS];
static unsigned char sval[SLOTS];
static unsigned int seed = 1;
static unsigned int
rnd (void)
{
  seed = seed * 1103515245u + 12345u;
  return seed >> 4;
}

static size_t
pick_size (void)
{
  unsigned int r = rnd () % 100;
  if (r < 55)
    return 1 + rnd () % 250;
  if (r < 92)
    return 250 + rnd () % 20000;
  if (r < 99)
    return 20000 + rnd () % 100000;
  return 100000 + rnd () % 200000;
}

static void
fill (int i)
{
  for (size_t k = 0; k < slen[i]; k += 61)
    slot[i][k] = sval[i] + (unsigned char) k;
  if (slen[i])
    slot[i][slen[i] - 1] = sval[i] ^ 0x5A;
}

static void
verify (int i)
{
  for (size_t k = 0; k + 1 < slen[i]; k += 61)
    if (slot[i][k] != (unsigned char) (sval[i] + (unsigned char) k))
      {
	FAIL ("slot %d (%zu bytes) corrupt at %zu", i, slen[i], k);
	return;
      }
  if (slen[i] && slot[i][slen[i] - 1] != (sval[i] ^ 0x5A))
    FAIL ("slot %d corrupt at its end", i);
}

int
main (void)
{
  arena = mmap (NULL, ARENA, PROT_READ | PROT_WRITE,
		MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
  if (arena == MAP_FAILED)
    return 2;
  __ul_malloc_init ();

  /* Bins: every large size maps into 32..127, in order.  */
  int last = NSMALLBINS;
  for (unsigned int sz = MIN_LARGE_SIZE; sz < (64u << 20); sz += 8)
    {
      int b = largebin_index (sz);
      if (b < last || b >= NBINS)
	{
	  FAIL ("size %u in bin %d after %d", sz, b, last);
	  break;
	}
      last = b;
    }
  printf ("bins: 256 bytes..64 MB in bins 32..%d\n", last);

  long ops = 0;
  for (int round = 0; round < 400; round++)
    {
      for (int n = 0; n < 5000; n++, ops++)
	{
	  int i = rnd () % SLOTS;
	  unsigned int op = rnd () % 10;
	  if (slot[i])
	    verify (i);
	  if (op < 5 || !slot[i])
	    {
	      __free (slot[i]);
	      slen[i] = pick_size ();
	      unsigned int how = rnd () % 10;
	      if (how == 0)
		slot[i] = __calloc (1, slen[i]);
	      else if (how == 1)
		slot[i] = __memalign (64u << (rnd () % 8), slen[i]);
	      else
		slot[i] = __malloc (slen[i]);
	      if (!slot[i])
		{
		  FAIL ("malloc %zu failed", slen[i]);
		  slen[i] = 0;
		  continue;
		}
	      if (how == 0)
		for (size_t k = 0; k < slen[i]; k += 97)
		  if (slot[i][k])
		    FAIL ("calloc not zero");
	    }
	  else if (op < 8)
	    {
	      size_t ns = pick_size ();
	      unsigned char *p = __realloc (slot[i], ns);
	      if (!p)
		{
		  FAIL ("realloc failed");
		  continue;
		}
	      size_t keep = ns < slen[i] ? ns : slen[i];
	      slot[i] = p;
	      for (size_t k = 0; k + 1 < keep; k += 61)
		if (p[k] != (unsigned char) (sval[i] + (unsigned char) k))
		  {
		    FAIL ("realloc lost data");
		    break;
		  }
	      slen[i] = ns;
	    }
	  else
	    {
	      __free (slot[i]);
	      slot[i] = NULL;
	      slen[i] = 0;
	      continue;
	    }
	  sval[i] = rnd ();
	  fill (i);
	}
      check_bins ();
      struct mallinfo mi = __mallinfo ();
      if (mi.uordblks + mi.fordblks != mi.arena)
	FAIL ("mallinfo: %d + %d != %d", mi.uordblks, mi.fordblks, mi.arena);
      if (bad)
	break;
    }
  printf ("random: %ld operations, bins checked 400 times; sorted inserts"
	  " %u steps %u, scans %u steps %u\n", ops, mst.sort_ins,
	  mst.sort_steps, mst.scans, mst.scan_steps);
  for (int i = 0; i < SLOTS; i++)
    {
      if (slot[i])
	verify (i);
      __free (slot[i]);
      slot[i] = NULL;
    }

  /* Speedometer-like: thousands of free large chunks of different sizes
     in the same bins, then many inserts and searches.  */
  static void *keep[20000], *hole[20000];
  for (int i = 0; i < 20000; i++)
    {
      hole[i] = __malloc (3000 + (rnd () % 1000) * 8);
      keep[i] = __malloc (16);
    }
  for (int i = 0; i < 20000; i++)
    __free (hole[i]);
  __free (__malloc (100));	/* bins the unsorted chunks */
  unsigned int ins0 = mst.sort_ins, st0 = mst.sort_steps;
  unsigned int sc0 = mst.scans, ss0 = mst.scan_steps;
  for (int r = 0; r < 20000; r++)
    {
      void *p = __malloc (3000 + (rnd () % 1000) * 8);
      __free (p);
    }
  check_bins ();
  double per_ins = (double) (mst.sort_steps - st0)
		   / (mst.sort_ins - ins0 ? mst.sort_ins - ins0 : 1);
  double per_scan = (double) (mst.scan_steps - ss0)
		    / (mst.scans - sc0 ? mst.scans - sc0 : 1);
  printf ("fragmented: 20,000 free chunks of 1,000 sizes; %.1f steps an "
	  "insert, %.1f a search\n", per_ins, per_scan);
  if (per_ins > 200 || per_scan > 200)
    FAIL ("too many steps");
  for (int i = 0; i < 20000; i++)
    __free (keep[i]);
  check_bins ();

  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad != 0;
}
