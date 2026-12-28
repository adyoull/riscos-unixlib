/* fchmodat ()
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P70): POSIX.1-2008; see unix/atpath.c for DIRFD.  One function
   to a file, so a program with its own copy of one (gnulib's) still
   links with the rest.  */

#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>

#include <internal/at.h>
#include <internal/unix.h>

/* AT_SYMLINK_NOFOLLOW: the link itself can't be changed (as glibc's
   Linux answer, EOPNOTSUPP).  */
int
fchmodat (int dirfd, const char *file, mode_t mode, int flags)
{
  char buf[AT_BUF];
  if (flags & ~AT_SYMLINK_NOFOLLOW)
    return __set_errno (EINVAL);
  if (flags & AT_SYMLINK_NOFOLLOW)
    return __set_errno (EOPNOTSUPP);
  const char *p = __ul_at_path (dirfd, file, buf, sizeof (buf));
  if (p == NULL)
    return -1;
  return chmod (p, mode);
}
