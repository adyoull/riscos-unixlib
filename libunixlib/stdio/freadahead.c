/* UnixLib __freadahead () implementation (<stdio_ext.h>).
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
__freadahead (FILE *fp)
{
  if (!__validfp (fp) || !fp->__mode.__bits.__read)
    return 0;
  /* ungetc keeps i_cnt aside in __pushedi_cnt (stdio/ungetc.c).  */
  if (fp->__pushedback)
    return 1 + (fp->__pushedi_cnt > 0 ? fp->__pushedi_cnt : 0);
  return fp->i_cnt > 0 ? fp->i_cnt : 0;
}
