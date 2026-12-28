/* timespec_get ()
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P68): C11.  <time.h> defined TIME_UTC but declared timespec_get
   only for the SharedCLibrary build, which has it from the SCL; UnixLib
   itself had none (found by the GNU Octave port's configure).  */

#include <time.h>

int
timespec_get (struct timespec *ts, int base)
{
  if (base != TIME_UTC)
    return 0;
  if (clock_gettime (CLOCK_REALTIME, ts) != 0)
    return 0;
  return base;
}
