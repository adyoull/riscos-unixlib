/* UnixLib __fpending () implementation (<stdio_ext.h>).
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P65): from glibc's and musl's interface; see <stdio_ext.h>.
   One function in each file, so that a program with its own copy of
   another of them (gnulib's __fpending, for one) still links.  */

#include <stdio.h>
#include <stdio_ext.h>

#include <pthread.h>
#include <internal/unix.h>

size_t
__fpending (FILE *fp)
{
  if (!__validfp (fp) || !fp->__mode.__bits.__write || fp->o_base == NULL)
    return 0;
  return fp->o_ptr - fp->o_base;
}
