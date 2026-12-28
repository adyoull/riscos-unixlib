/* symlinkat ()
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P70): POSIX.1-2008; see unix/atpath.c for DIRFD.  One function
   to a file, so a program with its own copy of one (gnulib's) still
   links with the rest.  */

#include <unistd.h>

#include <internal/at.h>

/* FROM is the link's contents, kept as it is.  */
int
symlinkat (const char *from, int tofd, const char *to)
{
  char buf[AT_BUF];
  const char *p = __ul_at_path (tofd, to, buf, sizeof (buf));
  if (p == NULL)
    return -1;
  return symlink (from, p);
}
