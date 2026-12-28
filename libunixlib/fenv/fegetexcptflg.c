/* fegetexceptflag (C99).
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

/* 2026 (P123, the GNU Octave port's gap 28): <fenv.h> declared it, but
   the library didn't have it (HDF5's H5Tinit_float.c).  The flags are the
   ones fetestexcept reads (the VFP's FPSCR, or the FPA's FPSR), stored as
   their FE_* bits.  */

#include <fenv.h>

int
fegetexceptflag (fexcept_t *flagp, int excepts)
{
  *flagp = (fexcept_t) fetestexcept (excepts & FE_ALL_EXCEPT);
  return 0;
}
