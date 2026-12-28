/* Copyright (c) 2026 Andrew Youll.  */
/* cvttest (5.0.3.15-rc10): rint, nearbyint, lrint, llrint and their float
   versions against rounding done here with integers, on halves, around
   powers of two and on 200000 pseudo-random values (P164: lrint (0.5)
   gave 2; P166: rint (262144.75) gave 262144); asprintf against snprintf, with 64-bit arguments before a
   %s (P165: it crashed), %a, %zu, %*.*f, long strings and an empty one.
   Prints PASS or FAIL.  Also run on the host (tests/host/cvt).  */
#define _GNU_SOURCE
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef CVT_HOST		/* the library's, renamed */
extern long int ul_lrint (double), ul_lrintf (float);
extern long long int ul_llrint (double), ul_llrintf (float);
extern double ul_rint (double), ul_nearbyint (double);
extern float ul_rintf (float), ul_nearbyintf (float);
extern int ul_vasprintf (char **, const char *, __builtin_va_list);
static int
ul_asprintf (char **s, const char *f, ...)
{
  __builtin_va_list ap;
  __builtin_va_start (ap, f);
  int r = ul_vasprintf (s, f, ap);
  __builtin_va_end (ap);
  return r;
}
#define rint ul_rint
#define rintf ul_rintf
#define nearbyint ul_nearbyint
#define nearbyintf ul_nearbyintf
#define lrint ul_lrint
#define lrintf ul_lrintf
#define llrint ul_llrint
#define llrintf ul_llrintf
#define asprintf ul_asprintf
#endif

static int bad, checks;

/* V to the nearest integer, halves to even, with integers (|V| < 2^63;
   exact, as a float is a double).  */
static double
nearest (double v)
{
  double a = fabs (v);
  if (a >= 4503599627370496.0)
    return v;
  long long t = (long long) a;
  double f = a - (double) t;
  if (f > 0.5 || (f == 0.5 && (t & 1)))
    t++;
  return copysign ((double) t, v);
}

static void
same (const char *fn, double arg, double got, double should)
{
  if (got == should && !signbit (got) == !signbit (should))
    return;
  if (bad++ < 20)
    printf ("WRONG: %s (%.17g) %.17g, not %.17g\n", fn, arg, got, should);
}

static void
one (double v)
{
  volatile double d = v;
  volatile float f = (float) v;
  double r = nearest (d);
  float rf = (float) nearest (f);
  checks++;
  same ("rint", d, rint (d), r);
  same ("nearbyint", d, nearbyint (d), r);
  same ("rintf", f, rintf (f), rf);
  same ("nearbyintf", f, nearbyintf (f), rf);
  if (fabs (r) < 2147483647.0 && (double) lrint (d) != r)
    if (bad++ < 20)
      printf ("WRONG: lrint (%.17g) %ld, not %.0f\n", d, lrint (d), r);
  if (fabs (r) < 9e18 && (double) llrint (d) != r)
    if (bad++ < 20)
      printf ("WRONG: llrint (%.17g) %lld, not %.0f\n", d, llrint (d), r);
  if (fabsf (rf) < 2147483648.0f && (float) lrintf (f) != rf)
    if (bad++ < 20)
      printf ("WRONG: lrintf (%.9g) %ld, not %.0f\n", f, lrintf (f), rf);
  if (fabsf (rf) < 9e18f && (float) llrintf (f) != rf)
    if (bad++ < 20)
      printf ("WRONG: llrintf (%.9g) %lld, not %.0f\n", f, llrintf (f), rf);
}

static char want[5000];
#define FMT(...) do { \
  char *s = (char *) 1; \
  int n = snprintf (want, sizeof (want), __VA_ARGS__); \
  int r = asprintf (&s, __VA_ARGS__); \
  checks++; \
  if (r != n || s == NULL || strcmp (s, want) != 0) \
    { printf ("WRONG: asprintf %d '%s', not %d '%s'\n", r, s ? s : "(null)", n, want); bad++; } \
  free (s); } while (0)

int
main (void)
{
  static const double v[] = { 0, 0.25, 0.4999999999, 0.5, 0.5000000001,
    0.75, 1, 1.5, 2.5, 3.5, 254.5, 255.5 };
  for (unsigned int i = 0; i < sizeof (v) / sizeof (v[0]); i++)
    one (v[i]), one (-v[i]);
  for (int e = -4; e < 62; e++)
    for (int k = -4; k <= 4; k++)
      one (ldexp (1, e) + k * 0.25), one (-ldexp (1, e) + k * 0.25);
  uint32_t x = 12345;
  for (int i = 0; i < 200000; i++)
    {
      x = x * 1664525 + 1013904223;
      double m = (int32_t) x / 2147483648.0;
      x = x * 1664525 + 1013904223;
      one (ldexp (m, (int) (x >> 16) % 64));
    }

  volatile unsigned long long mod = 0x0800000000000041ull;
  FMT ("%s format=%s extent=%ux%ux%u modifier=0x%llx%s%s", "label", "RGBA8",
       640u, 480u, 1u, mod, " tiled", "");
  FMT ("%d %lld %s %llu %s", -1, -5000000000ll, "a", mod, "b");
  FMT ("%jd %s %zu %s %td %s", (intmax_t) -7, "j", (size_t) 9, "z",
       (ptrdiff_t) 3, "t");
  FMT ("%a %s %F %s", 1.5, "after a", 2.5, "after F");
  FMT ("%*d %-*s| %.*f %s", 12, 34, 9, "left", 3, 3.14159, "end");
  FMT ("%hhd %hd %c %% %s", 200, 70000, 'x', "short");
  FMT ("%.3s %s", "abcdef", "cut");
  FMT ("%f %s", 1e300, "big");
  FMT ("%s", "");
  static char lng[4001];
  for (int n = 250; n <= 260; n++)	/* around its buffer's size */
    {
      memset (lng, 'q', n);
      lng[n] = '\0';
      FMT ("%s", lng);
    }
  memset (lng, 'w', 4000);
  FMT ("%llx %s %s", mod, lng, "after long");

  printf ("cvttest: %d checks, %d wrong\n%s\n", checks, bad,
	  bad ? "FAIL" : "PASS");
  return bad != 0;
}
