/* readlinkat ()
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P70): POSIX.1-2008; see unix/atpath.c for DIRFD.  One function
   to a file, so a program with its own copy of one (gnulib's) still
   links with the rest.  */

#include <unistd.h>

#include <internal/at.h>

ssize_t
readlinkat (int dirfd, const char *__restrict path, char *__restrict buf,
	    size_t len)
{
  char pbuf[AT_BUF];
  const char *p = __ul_at_path (dirfd, path, pbuf, sizeof (pbuf));
  if (p == NULL)
    return -1;
  return readlink (p, buf, len);
}
