/* faccessat ()
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P70): POSIX.1-2008; see unix/atpath.c for DIRFD.  One function
   to a file, so a program with its own copy of one (gnulib's) still
   links with the rest.  */

#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

#include <internal/at.h>
#include <internal/unix.h>

/* AT_EACCESS makes no difference: RISC OS has one user.  */
int
faccessat (int dirfd, const char *file, int type, int flags)
{
  char buf[AT_BUF];
  if (flags & ~(AT_EACCESS | AT_SYMLINK_NOFOLLOW))
    return __set_errno (EINVAL);
  const char *p = __ul_at_path (dirfd, file, buf, sizeof (buf));
  if (p == NULL)
    return -1;
  return access (p, type);
}
