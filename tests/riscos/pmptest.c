/* Copyright (c) 2026 Andrew Youll.  */
/* pmptest: anonymous mappings in UnixLib's own area (riscos-unixlib-web W29).

   pmptest          the checks below, then a summary line
   pmptest fault    touches a PROT_NONE guard page: natively that must be
                    SIGSEGV (the handler prints it and exits 0)

   Checks: an anonymous mapping is in an area named "pmptest mmap", zeroed,
   writable; a 16 MB read/write/execute block with PROT_NONE guard pages
   at both ends (as JavaScriptCore's JIT pool), code written into it runs;
   mprotect to PROT_NONE and back keeps the contents; mremap grows in place
   and moves; munmap then mmap again reuses the space; and no area of that
   name is left from an earlier run (the area goes at exit).  */

#include <errno.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <swis.h>
#include <unixlib/local.h>

const char *const __dynamic_da_name = "pmptest Heap";

static int failures;
#define CHECK(c, ...) do { if (c) printf ("ok    " __VA_ARGS__); \
  else { printf ("FAIL  " __VA_ARGS__); failures++; } printf ("\n"); } while (0)

/* Areas whose name is NAME, and the one holding ADDR (if any).  */
static int
areas_named (const char *name, const void *addr, int *holding)
{
  int count = 0, area = -1;
  *holding = 0;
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
      if (n && !strcmp (n, name))
	{
	  count++;
	  if ((const char *) addr >= (const char *) base
	      && (const char *) addr < (const char *) base + max)
	    *holding = 1;
	}
    }
  return count;
}

static void
segv (int sig)
{
  printf ("ok    the guard page faulted (signal %d): protection works\n", sig);
  fflush (stdout);
  exit (0);
}

int
main (int argc, char **argv)
{
  int holding;
  int before = areas_named ("pmptest mmap", NULL, &holding);

  if (argc > 1 && !strcmp (argv[1], "aps"))
    {
      /* The access privileges this machine has (OS_Memory 17), and what
         OS_Memory 18 picks for each PROT_ combination (both modes alike).  */
      int ap = -1, perm;
      for (;;)
	{
	  ap++;
	  if (_swix (OS_Memory, _INR (0, 1) | _OUTR (1, 2), 17, ap, &ap, &perm) || ap == -1)
	    break;
	  printf ("AP %d: permissions &%02X\n", ap, perm);
	}
      for (int prot = 0; prot < 8; prot++)
	{
	  unsigned want = 0;
	  if (prot & PROT_EXEC) want |= 1 | 8;
	  if (prot & PROT_WRITE) want |= 2 | 16;
	  if (prot & PROT_READ) want |= 4 | 32;
	  if (want & 27) want |= 4 | 32;
	  int got = -1, gperm = 0;
	  _kernel_oserror *e = _swix (OS_Memory, _INR (0, 2) | _OUT (0) | _OUT (2), 18, want, 0x3F, &got, &gperm);
	  printf ("prot %d: want &%02X -> %s AP %d perm &%02X\n", prot, want, e ? e->errmess : "", e ? -1 : got, e ? 0 : gperm);
	}
      return 0;
    }

  if (argc > 1 && !strcmp (argv[1], "fault"))
    {
      char *p = mmap (NULL, 3 * 4096, PROT_READ | PROT_WRITE,
		      MAP_ANON | MAP_PRIVATE, -1, 0);
      mprotect (p + 4096, 4096, PROT_NONE);
      signal (SIGSEGV, segv);
      printf ("touching the PROT_NONE page at %p\n", p + 4096);
      fflush (stdout);
      p[4096] = 1;
      printf ("FAIL  wrote to a PROT_NONE page without a fault (RISC OS on Linux "
	      "doesn't enforce page access yet: ROL handoff 2026-11-11)\n");
      return 1;
    }

  /* 2026 (P77): a PROT_NONE MAP_FIXED over read/write pages keeps their
     memory now (STALE), mapped out: a touch must still fault.  As with
     "fault", the abort ends the program (on the Pi, rc47 and rc48 alike:
     "Fatal signal received: EMT trap", the handler isn't reached); a
     pass is that fault, not the FAIL line after it.  */
  if (argc > 1 && !strcmp (argv[1], "fixfault"))
    {
      char *p = mmap (NULL, 3 * 4096, PROT_READ | PROT_WRITE,
		      MAP_ANON | MAP_PRIVATE, -1, 0);
      memset (p, 0x33, 3 * 4096);
      if (mmap (p + 4096, 4096, PROT_NONE,
		MAP_FIXED | MAP_ANON | MAP_PRIVATE, -1, 0) != p + 4096)
	{
	  printf ("FAIL  MAP_FIXED\n");
	  return 1;
	}
      signal (SIGSEGV, segv);
      printf ("touching the page a PROT_NONE MAP_FIXED replaced at %p\n",
	      p + 4096);
      fflush (stdout);
      p[4096] = 1;
      printf ("FAIL  wrote to it without a fault\n");
      return 1;
    }

  /* 1. A plain mapping.  */
  char *a = mmap (NULL, 1024 * 1024, PROT_READ | PROT_WRITE,
		  MAP_ANON | MAP_PRIVATE, -1, 0);
  CHECK (a != MAP_FAILED, "1 MB mapped at %p", a);
  if (a == MAP_FAILED)
    return 1;
  int after = areas_named ("pmptest mmap", a, &holding);
  CHECK (holding, "it is in this program's own area (\"pmptest mmap\")");
  CHECK (before == 0, "no area of that name left from an earlier run (%d)", before);
  int zero = 1;
  for (int i = 0; i < 1024 * 1024; i++)
    if (a[i])
      zero = 0;
  CHECK (zero, "it reads as zeros");
  memset (a, 0x5A, 1024 * 1024);
  CHECK (a[12345] == 0x5A, "it can be written");
  (void) after;

  /* 2. A JIT-style pool: 16 MB read/write/execute, guard pages.  */
  size_t pool = 16 * 1024 * 1024;
  char *j = mmap (NULL, pool, PROT_READ | PROT_WRITE | PROT_EXEC,
		  MAP_ANON | MAP_PRIVATE, -1, 0);
  CHECK (j != MAP_FAILED, "16 MB read/write/execute at %p", j);
  void *g1 = mmap (j, 4096, PROT_NONE, MAP_FIXED | MAP_PRIVATE | MAP_ANON, -1, 0);
  void *g2 = mmap (j + pool - 4096, 4096, PROT_NONE,
		   MAP_FIXED | MAP_PRIVATE | MAP_ANON, -1, 0);
  CHECK (g1 == j && g2 == j + pool - 4096, "guard pages at both ends (MAP_FIXED, PROT_NONE)");
  unsigned *code = (unsigned *) (j + 8192);
  code[0] = 0xE3A0002A;		/* MOV r0, #42 */
  code[1] = 0xE1A0F00E;		/* MOV pc, lr */
  _swix (OS_SynchroniseCodeAreas, _INR (0, 2), 1, code, code + 1);
  int (*f) (void) = (int (*) (void)) code;
  int r1 = f ();
  code[0] = 0xE3A0002B;		/* MOV r0, #43 */
  _swix (OS_SynchroniseCodeAreas, _INR (0, 2), 1, code, code + 1);
  int r2 = f ();
  CHECK (r1 == 42 && r2 == 43, "code written there runs (%d then %d)", r1, r2);

  /* 3. mprotect keeps the contents.  */
  a[4096] = 0x77;
  int p1 = mprotect (a + 4096, 4096, PROT_NONE);
  int p2 = mprotect (a + 4096, 4096, PROT_READ | PROT_WRITE);
  CHECK (!p1 && !p2 && a[4096] == 0x77, "PROT_NONE then back: contents kept");
  errno = 0;
  int p3 = mprotect (a, 4096, PROT_READ);
  extern char __pmp_mmap_error[];
  CHECK (!p3 && a[0] == 0x5A, "made read-only, still readable (mprotect %d, errno %d %s)", p3, errno, __pmp_mmap_error);
  mprotect (a, 4096, PROT_READ | PROT_WRITE);

  /* 3b. (P77) MAP_FIXED over committed pages: what was there goes (zeros
     after), but the pages are kept: a PROT_NONE one maps them out (one
     SWI for 64 pages, was two), mprotect back maps them in (one, was
     two); a read/write one over read/write pages makes none (was four).  */
  {
    extern int __pmp_stats (unsigned int *);
    unsigned v0[8], v1[8], v2[8], v3[8];
    char *f = a + 256 * 1024;
    size_t fl = 64 * 4096;
    memset (f, 0x66, fl);
    __pmp_stats (v0);
    char *f1 = mmap (f, fl, PROT_NONE, MAP_FIXED | MAP_ANON | MAP_PRIVATE, -1, 0);
    __pmp_stats (v1);
    int m1 = mprotect (f, fl, PROT_READ | PROT_WRITE);
    __pmp_stats (v2);
    int z = 1;
    for (size_t i = 0; i < fl; i += 997)
      z &= f[i] == 0;
    CHECK (f1 == f && !m1 && z,
	   "PROT_NONE MAP_FIXED over 64 read/write pages, then mprotect back:"
	   " zeros (SWIs %u then %u)", v1[5] - v0[5], v2[5] - v1[5]);
    CHECK (v1[5] - v0[5] <= 1 && v2[5] - v1[5] <= 1,
	   "one SWI each, or none (P77; it was two each)");
    memset (f, 0x67, fl);
    char *f2 = mmap (f, fl, PROT_READ | PROT_WRITE,
		     MAP_FIXED | MAP_ANON | MAP_PRIVATE, -1, 0);
    __pmp_stats (v3);
    z = 1;
    for (size_t i = 0; i < fl; i += 997)
      z &= f[i] == 0;
    CHECK (f2 == f && z && v3[5] == v2[5],
	   "read/write MAP_FIXED over read/write pages: zeros, SWIs %u (P77: none)",
	   v3[5] - v2[5]);
    memset (f, 0x68, fl);
    char *f3 = mmap (f, fl, PROT_READ, MAP_FIXED | MAP_ANON | MAP_PRIVATE, -1, 0);
    z = 1;
    for (size_t i = 0; i < fl; i += 997)
      z &= f[i] == 0;
    CHECK (f3 == f && z, "read-only MAP_FIXED over read/write pages: zeros");
    char *f4 = mmap (f, fl, PROT_NONE, MAP_FIXED | MAP_ANON | MAP_PRIVATE, -1, 0);
    int m4 = mprotect (f, fl, PROT_READ | PROT_WRITE | PROT_EXEC);
    z = 1;
    for (size_t i = 0; i < fl; i += 997)
      z &= f[i] == 0;
    CHECK (f4 == f && !m4 && z,
	   "PROT_NONE MAP_FIXED over read-only pages, then read/write/execute: zeros");
    memset (f, 0x5A, fl);
  }

  /* 4. mremap.  */
  char *b = mmap (NULL, 8192, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
  b[0] = 1; b[8191] = 2;
  char *c = mremap (b, 8192, 65536, MREMAP_MAYMOVE);
  CHECK (c != MAP_FAILED && c[0] == 1 && c[8191] == 2 && c[65535] == 0,
	 "mremap to 64 KB (%s), contents kept, new part zero",
	 c == b ? "in place" : "moved");
  char *d = mmap (c + 65536, 4096, PROT_READ | PROT_WRITE,
		  MAP_ANON | MAP_PRIVATE | MAP_FIXED, -1, 0);
  char *e = mremap (c, 65536, 1024 * 1024, MREMAP_MAYMOVE);
  CHECK (e != MAP_FAILED && e[0] == 1 && e[8191] == 2,
	 "mremap to 1 MB with the next page taken (%s)", e == c ? "in place?" : "moved");
  (void) d;

  /* 5. munmap, then the space again.  */
  CHECK (!munmap (a, 1024 * 1024), "munmap");
  char *a2 = mmap (NULL, 1024 * 1024, PROT_READ | PROT_WRITE,
		   MAP_ANON | MAP_PRIVATE, -1, 0);
  CHECK (a2 != MAP_FAILED && a2[0] == 0 && a2[99999] == 0,
	 "mapped again at %p (was %p), zeros", a2, a);

  /* 6. MAP_SHARED|MAP_ANON is in the own area too (W34): ARMEABISupport
     left a "mmap#N" area behind for it.  */
  char *s = mmap (NULL, 4096, PROT_READ | PROT_WRITE, MAP_ANON | MAP_SHARED, -1, 0);
  areas_named ("pmptest mmap", s, &holding);
  CHECK (s != MAP_FAILED && holding, "MAP_SHARED|MAP_ANON is in the own area (%p)", s);
  if (s != MAP_FAILED)
    {
      s[0] = 7;
      CHECK (s[0] == 7 && s[4095] == 0, "it can be written, and reads 0 elsewhere");
      CHECK (munmap (s, 4096) == 0, "munmap");
    }

  printf ("%s: %d failure%s\n", failures ? "FAILED" : "PASSED", failures,
	  failures == 1 ? "" : "s");
  return failures != 0;
}
