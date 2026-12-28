/* Copyright (c) 2026 Andrew Youll.  */
/* bigmaptest: mappings bigger than UnixLib's own area, or more than fits
   in it, go in further areas of its own (riscos-unixlib-web W34), not in
   ARMEABISupport's "mmap#N" areas (which can't be removed once made).
   (riscos-unixlib 5.0.3.13, P54: from the web tree; its check of W35's
   __unixlib_at_any_exit left out, and the default area is 64 MB.)

   bigmaptest           checks, then exits normally
   bigmaptest crash     the same, then dies of SIGSEGV: run "bigmaptest
                        areas" afterwards to see that the areas went anyway
   bigmaptest areas     lists the areas named "bigmaptest mmap..." and
                        "mmap#N" only  */

#include <fcntl.h>
#include <signal.h>
#include <unistd.h>
#include <unixlib/local.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <swis.h>

const char *const __dynamic_da_name = "bigmaptest Heap";

static int failures;
#define CHECK(c, ...) do { if (c) printf ("ok    " __VA_ARGS__); \
  else { printf ("FAIL  " __VA_ARGS__); failures++; } printf ("\n"); } while (0)

/* Areas whose name starts with PREFIX; *HOLDING the number of the one
   holding ADDR (or -1).  LIST: print them.  */
static int
areas (const char *prefix, const void *addr, int *holding, int list)
{
  int count = 0, area = -1;
  if (holding)
    *holding = -1;
  for (;;)
    {
      if (_swix (OS_DynamicArea, _INR (0, 1) | _OUT (1), 3, area, &area)
	  || area == -1)
	break;
      int size, base, flags, max, phys, pmax;
      const char *n;
      if (_swix (OS_DynamicArea, _INR (0, 1) | _OUTR (2, 8), 24, area,
		 &size, &base, &flags, &max, &phys, &pmax, &n))
	continue;
      if (!n || strncmp (n, prefix, strlen (prefix)))
	continue;
      count++;
      if (list)
	printf ("      area %d \"%s\": %d KB reserved, %d KB in use\n", area, n,
		max / 1024, phys / 1024);
      if (holding && (const char *) addr >= (const char *) base
	  && (const char *) addr < (const char *) base + max)
	*holding = area;
    }
  return count;
}

int
main (int argc, char **argv)
{
  if (argc > 1 && !strcmp (argv[1], "areas"))
    {
      int ours = areas ("bigmaptest mmap", NULL, NULL, 1);
      int arm = areas ("mmap#", NULL, NULL, 1);
      int fsize = 0;
      _swix (OS_ReadDynamicArea, _IN (0) | _OUT (1), 6, &fsize);
      printf ("bigmaptest: %d own areas, %d mmap#N areas; free memory %d MB\n",
	      ours, arm, fsize >> 20);
      return ours != 0;
    }

  int mmaps_before = areas ("mmap#", NULL, NULL, 0);

  /* 1: 40 MB, in the first area.  */
  size_t n1 = 40u << 20;
  char *p1 = mmap (NULL, n1, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
  CHECK (p1 != MAP_FAILED, "40 MB mapping at %p", p1);
  int a1;
  areas ("bigmaptest mmap", p1, &a1, 0);
  CHECK (a1 >= 0, "it is in an area of bigmaptest's own (%d)", a1);

  /* 2: 128 MB (Octane's zlib test asks for this): bigger than an area.  */
  size_t n2 = 128u << 20;
  char *p2 = mmap (NULL, n2, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
  CHECK (p2 != MAP_FAILED, "128 MB mapping at %p", p2);
  int a2 = -1;
  if (p2 != MAP_FAILED)
    {
      areas ("bigmaptest mmap", p2, &a2, 0);
      CHECK (a2 >= 0 && a2 != a1, "it is in another area of bigmaptest's own (%d)", a2);
      p2[0] = 1;
      p2[n2 - 1] = 2;
      CHECK (p2[0] == 1 && p2[n2 - 1] == 2 && p2[n2 / 2] == 0,
	     "its first and last bytes can be written, the middle reads 0");
    }

  /* 3: 70 MB more: doesn't fit in what's left of the first.  */
  size_t n3 = 70u << 20;
  char *p3 = mmap (NULL, n3, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
  CHECK (p3 != MAP_FAILED, "70 MB more at %p", p3);
  int a3 = -1;
  if (p3 != MAP_FAILED)
    {
      areas ("bigmaptest mmap", p3, &a3, 0);
      CHECK (a3 >= 0 && a3 != a1, "it is in a third area of bigmaptest's own (%d)", a3);
      memset (p3, 0x5A, 4096);
      CHECK (p3[4095] == 0x5A, "it can be written");
    }

  /* munmap and mprotect work in the further areas.  */
  if (p2 != MAP_FAILED)
    {
      CHECK (mprotect (p2, 4096, PROT_READ) == 0, "mprotect in the second area");
      CHECK (munmap (p2, n2) == 0, "munmap of the 128 MB");
    }
  /* After that, 100 MB fits again (in the second area).  */
  char *p4 = mmap (NULL, 100u << 20, PROT_READ | PROT_WRITE,
		   MAP_PRIVATE | MAP_ANON, -1, 0);
  CHECK (p4 != MAP_FAILED, "100 MB again at %p", p4);
  int a4 = -1;
  if (p4 != MAP_FAILED)
    areas ("bigmaptest mmap", p4, &a4, 0);
  CHECK (a4 == a2, "in the area the 128 MB left (%d)", a4);

  printf ("      areas now:\n");
  int ours = areas ("bigmaptest mmap", NULL, NULL, 1);
  CHECK (ours == 3, "three areas of bigmaptest's own (%d)", ours);
  int mmaps_after = areas ("mmap#", NULL, NULL, 0);
  CHECK (mmaps_after == mmaps_before,
	 "no ARMEABISupport \"mmap#N\" area made (%d before, %d now)",
	 mmaps_before, mmaps_after);

  printf ("bigmaptest: %s (%d failed)\n", failures ? "FAILED" : "all ok", failures);
  fflush (stdout);
  if (argc > 1 && !strcmp (argv[1], "crash"))
    {
      printf ("bigmaptest: now dying of SIGSEGV; run \"bigmaptest areas\" next\n");
      fflush (stdout);
      raise (SIGSEGV);
    }
  return failures != 0;
}
