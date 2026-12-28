/* UnixLib __freadptr () and __freadptrinc () implementation (<stdio_ext.h>).
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P65): from glibc's and musl's interface; see <stdio_ext.h>.
   One function in each file, so that a program with its own copy of
   another of them (gnulib's __fpending, for one) still links.  */

#include <stdio.h>
#include <stdio_ext.h>

#include <pthread.h>
#include <internal/unix.h>

const char *
__freadptr (FILE *fp, size_t *sizep)
{
  if (!__validfp (fp) || !fp->__mode.__bits.__read)
    return NULL;
  /* A character pushed back by ungetc comes first, on its own.  */
  if (fp->__pushedback)
    {
      *sizep = 1;
      return (const char *) &fp->__pushedchar;
    }
  if (fp->i_cnt <= 0 || fp->i_ptr == NULL)
    return NULL;
  *sizep = fp->i_cnt;
  return (const char *) fp->i_ptr;
}

void
__freadptrinc (FILE *fp, size_t inc)
{
  if (inc == 0 || !__validfp (fp))
    return;
  if (fp->__pushedback)
    {
      /* As __filbuf does when it returns the pushed-back character.  */
      fp->__pushedback = 0;
      fp->i_cnt = fp->__pushedi_cnt;
      inc--;
      if (inc == 0)
	return;
    }
  if (inc > (size_t) (fp->i_cnt > 0 ? fp->i_cnt : 0))
    inc = fp->i_cnt > 0 ? fp->i_cnt : 0;
  fp->i_ptr += inc;
  fp->i_cnt -= inc;
}
