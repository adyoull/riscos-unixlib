/* Copyright (c) 2026 Andrew Youll.  */
/* mcachetest: a program's own limit for the own mmap area's page cache
   (P60): `int __unixlib_mmap_cache_mb = 4;' here.  8 mappings of 1 MB
   are made, written and unmapped: at most 4 MB stay cached, unless
   UnixLib$MMapCache is set, which overrides the program's limit (run
   with it at 16: then all 8 MB stay).  Then 200 maps and unmaps of 2 MB
   come from the cache with no SWI.  */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

int __unixlib_mmap_cache_mb = 4;
extern int __pmp_stats (unsigned int *);

int
main (void)
{
  unsigned int v0[8], v1[8];
  const char *env = getenv ("UnixLib$MMapCache");
  unsigned limit_kb = (env ? atoi (env) : 4) * 1024;
  char *p[8];
  int bad = 0;
  for (int i = 0; i < 8; i++)
    {
      p[i] = mmap (NULL, 1 << 20, PROT_READ | PROT_WRITE,
		   MAP_PRIVATE | MAP_ANON, -1, 0);
      if (p[i] == MAP_FAILED)
	return printf ("FAIL: mmap\n"), 1;
      memset (p[i], i, 1 << 20);
    }
  if (!__pmp_stats (v0))
    return printf ("FAIL: no own mmap area\n"), 1;
  for (int i = 0; i < 8; i++)
    munmap (p[i], 1 << 20);
  __pmp_stats (v1);
  unsigned cached_kb = v1[6] * 4;
  unsigned want_kb = limit_kb < 8192 ? limit_kb : 8192;
  printf ("mcachetest: limit %u KB (%s); 8 MB unmapped: %u KB cached\n",
	  limit_kb, env ? "UnixLib$MMapCache" : "__unixlib_mmap_cache_mb",
	  cached_kb);
  if (cached_kb > want_kb || cached_kb < want_kb / 2)
    bad++;
  __pmp_stats (v0);
  for (int i = 0; i < 200; i++)
    {
      char *q = mmap (NULL, 2 << 20, PROT_READ | PROT_WRITE,
		      MAP_PRIVATE | MAP_ANON, -1, 0);
      if (q == MAP_FAILED || q[12345] != 0)
	bad++;
      else
	{
	  q[12345] = 1;
	  munmap (q, 2 << 20);
	}
    }
  __pmp_stats (v1);
  printf ("mcachetest: 200 maps of 2 MB: from the cache %u, SWIs %u\n",
	  v1[2] - v0[2], v1[5] - v0[5]);
  if (v1[2] - v0[2] < 199 || v1[5] - v0[5] > 10)
    bad++;
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad != 0;
}
