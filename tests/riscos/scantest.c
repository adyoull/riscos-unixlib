/* Copyright (c) 2026 Andrew Youll.  */
/* scantest: 5.0.3.13-rc2's copies and scans.
   C10: memcpy and memmove of 0-40 bytes, at every pair of alignments
   0-15, and memmove overlapping by every amount both ways, give exactly
   the expected bytes and touch nothing outside the destination.
   C11: memchr and memcmp of 0-600 bytes at every alignment 0-31, with
   the NEON loops (when the processor has NEON) and with them switched
   off, give the expected results.
   Then times: memcpy of 16 bytes, memchr and memcmp of 1000 bytes.
   Must print PASS.  */
#include <stdio.h>
#include <string.h>
#include <time.h>

extern int __ul_neon_state;

static void *(*volatile p_memcpy) (void *, const void *, size_t) = memcpy;
static void *(*volatile p_memmove) (void *, const void *, size_t) = memmove;
static void *(*volatile p_memchr) (const void *, int, size_t) = memchr;
static int (*volatile p_memcmp) (const void *, const void *, size_t) = memcmp;

static long checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c) && fails++ < 10) { printf ("WRONG: " __VA_ARGS__); putchar ('\n'); } } while (0)

static unsigned seed = 1;
static unsigned
rnd (void)
{
  seed = seed * 1103515245 + 12345;
  return seed >> 16;
}

static double
secs (void)
{
  struct timespec t;
  clock_gettime (CLOCK_MONOTONIC, &t);
  return t.tv_sec + t.tv_nsec / 1e9;
}

static unsigned char a[1024], b[1024], want[1024];

static void
copies (void)
{
  for (int sa = 0; sa < 16; sa++)
    for (int da = 0; da < 16; da++)
      for (int n = 0; n <= 40; n++)
	{
	  for (int i = 0; i < 128; i++)
	    a[i] = (unsigned char) rnd (), b[i] = 0xEE;
	  memcpy (want, b, 128);
	  for (int i = 0; i < n; i++)
	    want[32 + da + i] = a[sa + i];
	  void *r = p_memcpy (b + 32 + da, a + sa, n);
	  CHECK (r == b + 32 + da && !memcmp (b, want, 128), "memcpy n %d src +%d dst +%d", n, sa, da);
	}
  /* memmove, overlapping both ways */
  for (int n = 0; n <= 40; n++)
    for (int shift = -40; shift <= 40; shift++)
      {
	for (int i = 0; i < 128; i++)
	  a[i] = want[i] = (unsigned char) rnd ();
	int src = 44, dst = 44 + shift;
	for (int i = 0; i < n; i++)
	  want[dst + i] = a[src + i];
	void *r = p_memmove (a + dst, a + src, n);
	CHECK (r == a + dst && !memcmp (a, want, 128), "memmove n %d shift %d", n, shift);
      }
}

static void
scans (const char *how)
{
  for (int off = 0; off < 32; off++)
    for (int n = 0; n <= 600; n += (n < 200 ? 1 : 7))
      {
	for (int i = 0; i < n + 64; i++)
	  a[off + i] = (unsigned char) (1 + rnd () % 250);
	int pos = n ? (int) (rnd () % n) : 0;
	int present = n && (rnd () & 1);
	if (present)
	  a[off + pos] = 0xFE;
	unsigned char *r = p_memchr (a + off, 0xFE, n);
	CHECK (r == (present ? a + off + pos : NULL), "%s memchr n %d off %d", how, n, off);
	/* memcmp: b a copy at another alignment, with one difference or none */
	int boff = (off * 7) % 32;
	memcpy (b + boff, a + off, n);
	int diff = n && (rnd () % 3);
	if (diff)
	  b[boff + pos] ^= (unsigned char) (1 + rnd () % 255);
	int e = diff ? (int) a[off + pos] - (int) b[boff + pos] : 0;
	int got = p_memcmp (a + off, b + boff, n);
	CHECK (got == e, "%s memcmp n %d offs %d %d: %d, want %d", how, n, off, boff, got, e);
      }
}

int
main (void)
{
  copies ();
  scans ("NEON");
  int had = __ul_neon_state;
  __ul_neon_state = -1;
  scans ("no NEON");
  __ul_neon_state = had;
  printf ("NEON: %s\n", had > 0 ? "yes" : had < 0 ? "no" : "not asked");
  printf ("%ld checks, %ld wrong\n", checks, fails);

  volatile long sink = 0;
  memset (a, 1, sizeof a);
  memset (b, 1, sizeof b);
  double t0 = secs ();
  for (int i = 0; i < 200000; i++)
    sink += (long) p_memcpy (b + 1, a + 3, 16);
  double t1 = secs ();
  for (int i = 0; i < 100000; i++)
    sink += (long) p_memchr (a, 0x55, 1000);
  double t2 = secs ();
  for (int i = 0; i < 100000; i++)
    sink += p_memcmp (a + 1, b + 2, 1000);
  double t3 = secs ();
  printf ("memcpy 16 %.0f ns, memchr 1000 %.0f ns, memcmp 1000 (unaligned) %.0f ns\n",
	  (t1 - t0) * 5e3, (t2 - t1) * 1e4, (t3 - t2) * 1e4);
  printf ("%s\n", fails ? "FAIL" : "PASS");
  return fails != 0;
}
