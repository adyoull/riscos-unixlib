/* UnixLib __freading () implementation (<stdio_ext.h>).
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P65): from glibc's and musl's interface; see <stdio_ext.h>.
   One function in each file, so that a program with its own copy of
   another of them (gnulib's __fpending, for one) still links.  */

#include <stdio.h>
#include <stdio_ext.h>

#include <pthread.h>
#include <internal/unix.h>

int
__freading (FILE *fp)
{
  if (!__validfp (fp))
    return 0;
  if (!fp->__mode.__bits.__read)
    return 0;
  return !fp->__mode.__bits.__write || fp->__pushedback || fp->i_cnt > 0;
}
