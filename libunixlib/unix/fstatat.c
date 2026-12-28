/* fstatat (), __unixlib_fstatat64 ()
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

int
fstatat (int dirfd, const char *__restrict file, struct stat *__restrict buf,
	 int flags)
{
  char pbuf[AT_BUF];
  if (flags & ~AT_SYMLINK_NOFOLLOW)
    return __set_errno (EINVAL);
  const char *p = __ul_at_path (dirfd, file, pbuf, sizeof (pbuf));
  if (p == NULL)
    return -1;
  return (flags & AT_SYMLINK_NOFOLLOW) ? lstat (p, buf) : stat (p, buf);
}

int
__unixlib_fstatat64 (int dirfd, const char *__restrict file,
		     struct stat64 *__restrict buf, int flags)
{
  char pbuf[AT_BUF];
  if (flags & ~AT_SYMLINK_NOFOLLOW)
    return __set_errno (EINVAL);
  const char *p = __ul_at_path (dirfd, file, pbuf, sizeof (pbuf));
  if (p == NULL)
    return -1;
  return (flags & AT_SYMLINK_NOFOLLOW) ? __unixlib_lstat64 (p, buf)
				       : __unixlib_stat64 (p, buf);
}
