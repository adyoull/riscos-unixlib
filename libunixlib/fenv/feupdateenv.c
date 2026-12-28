/* feupdateenv (C99).
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

/* 2026 (P123, the GNU Octave port's gap 28): <fenv.h> declared it (as
   returning void), but the library didn't have it (HDF5's
   H5Tinit_float.c, which saves and restores the environment around its
   type probes).  As C99 says: the exceptions raised now are kept, the
   environment ENVP is installed, then those exceptions are raised in it
   (so a trap it enables is taken, as for feraiseexcept).  */

#include <fenv.h>

int
feupdateenv (const fenv_t *envp)
{
  int raised = fetestexcept (FE_ALL_EXCEPT);
  if (fesetenv (envp) != 0)
    return -1;
  if (raised != 0 && feraiseexcept (raised) != 0)
    return -1;
  return 0;
}
