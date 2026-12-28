/* mkostemp ()
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P68): GNU and POSIX 2024: mkstemp with FLAGS (O_APPEND,
   O_CLOEXEC, O_SYNC ...) added to open's.  A file of its own, so a
   program with its own mkostemp (gnulib's) still links with mkstemp.  */

#include <fcntl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/types.h>

int
mkostemp (char *file_template, int flags)
{
  return open (mktemp (file_template),
	       (flags & ~O_ACCMODE) | O_RDWR | O_CREAT | O_EXCL, 0600);
}
#if !__UNIXLIB_LFS64_SUPPORT
strong_alias (mkostemp, mkostemp64)
#endif
