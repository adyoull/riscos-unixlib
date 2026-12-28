/* Copyright (c) 2026 Andrew Youll.  */
/* fenvtest: fegetexceptflag and feupdateenv (2026, P123, the GNU Octave
   port's gap 28: HDF5 needs them), and /dev/dsp refusing a read-only open
   (gap 30).  Prints PASSED if all is well.  */

#include <errno.h>
#include <fcntl.h>
#include <fenv.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int bad;
#define CHK(c, ...) do { if (!(c)) { bad++; printf ("WRONG: "); printf (__VA_ARGS__); printf ("\n"); } else { printf ("ok    "); printf (__VA_ARGS__); printf ("\n"); } } while (0)

static volatile double zero = 0.0, one = 1.0, three = 3.0, sink;

int
main (void)
{
  fenv_t env;
  fexcept_t flags = 12345;

  feclearexcept (FE_ALL_EXCEPT);
  sink = one / zero;			/* FE_DIVBYZERO */
  CHK (fetestexcept (FE_ALL_EXCEPT) == FE_DIVBYZERO,
       "1/0 raises FE_DIVBYZERO alone (%#x)", fetestexcept (FE_ALL_EXCEPT));
  CHK (fegetexceptflag (&flags, FE_ALL_EXCEPT) == 0 && flags == FE_DIVBYZERO,
       "fegetexceptflag gives it (%#x)", (unsigned) flags);
  CHK (fegetexceptflag (&flags, FE_INEXACT) == 0 && flags == 0,
       "fegetexceptflag (FE_INEXACT) gives none (%#x)", (unsigned) flags);

  CHK (feholdexcept (&env) == 0 && fetestexcept (FE_ALL_EXCEPT) == 0,
       "feholdexcept clears the flags");
  sink = one / three;			/* FE_INEXACT */
  CHK (fetestexcept (FE_ALL_EXCEPT) == FE_INEXACT, "1/3 raises FE_INEXACT");
  CHK (feupdateenv (&env) == 0, "feupdateenv returns 0");
  CHK (fetestexcept (FE_ALL_EXCEPT) == (FE_DIVBYZERO | FE_INEXACT),
       "after it: the saved FE_DIVBYZERO and the new FE_INEXACT (%#x)",
       fetestexcept (FE_ALL_EXCEPT));
  CHK (fegetround () == FE_TONEAREST, "rounding still to nearest");

  /* The pattern HDF5 uses.  */
  if (feupdateenv (&env) < 0)
    bad++;

  feclearexcept (FE_ALL_EXCEPT);
  fegetexceptflag (&flags, FE_ALL_EXCEPT);
  CHK (flags == 0, "after feclearexcept: none");

  /* /dev/dsp: playback only.  */
  errno = 0;
  int fd = open ("/dev/dsp", O_RDONLY);
  int e = errno;
  CHK (fd < 0 && e == ENODEV, "/dev/dsp O_RDONLY refused, ENODEV (fd %d, %s)",
       fd, strerror (e));
  if (fd >= 0)
    close (fd);

  printf (bad ? "FAILED: %d\n" : "PASSED\n", bad);
  return bad != 0;
}
