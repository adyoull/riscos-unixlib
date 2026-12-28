/* renameat ()
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P70): POSIX.1-2008; see unix/atpath.c for DIRFD.  One function
   to a file, so a program with its own copy of one (gnulib's) still
   links with the rest.  */

#include <stdio.h>

#include <internal/at.h>

int
renameat (int olddirfd, const char *oldname, int newdirfd,
	  const char *newname)
{
  char obuf[AT_BUF], nbuf[AT_BUF];
  const char *o = __ul_at_path (olddirfd, oldname, obuf, sizeof (obuf));
  if (o == NULL)
    return -1;
  const char *n = __ul_at_path (newdirfd, newname, nbuf, sizeof (nbuf));
  if (n == NULL)
    return -1;
  return rename (o, n);
}
