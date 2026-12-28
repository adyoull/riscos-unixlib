/* fchownat ()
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

/* chown, or lchown with AT_SYMLINK_NOFOLLOW (both ENOSYS on RISC OS).  */
int
fchownat (int dirfd, const char *file, uid_t owner, gid_t group, int flags)
{
  char buf[AT_BUF];
  if (flags & ~AT_SYMLINK_NOFOLLOW)
    return __set_errno (EINVAL);
  const char *p = __ul_at_path (dirfd, file, buf, sizeof (buf));
  if (p == NULL)
    return -1;
  return (flags & AT_SYMLINK_NOFOLLOW) ? lchown (p, owner, group)
				       : chown (p, owner, group);
}
