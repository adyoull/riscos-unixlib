/* openat (), openat64 ()
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P70): POSIX.1-2008; see unix/atpath.c for DIRFD.  One function
   to a file, so a program with its own copy of one (gnulib's) still
   links with the rest.  */

#include <fcntl.h>
#include <stdarg.h>
#include <sys/stat.h>

#include <internal/at.h>

int
openat (int dirfd, const char *file, int oflag, ...)
{
  char buf[AT_BUF];
  mode_t mode = 0;
  if (oflag & O_CREAT)
    {
      va_list ap;
      va_start (ap, oflag);
      mode = va_arg (ap, int);
      va_end (ap);
    }
  const char *p = __ul_at_path (dirfd, file, buf, sizeof (buf));
  if (p == NULL)
    return -1;
  return open (p, oflag, mode);
}
strong_alias (openat, openat64)
