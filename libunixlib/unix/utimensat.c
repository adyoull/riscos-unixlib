/* utimensat ()
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P70): POSIX.1-2008; see unix/atpath.c for DIRFD.  One function
   to a file, so a program with its own copy of one (gnulib's) still
   links with the rest.  */

#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/time.h>

#include <internal/at.h>
#include <internal/unix.h>

extern int __ul_utimens (const char *path, const struct timespec times[2]);

/* RISC OS keeps one time, the modification time (to the centisecond),
   so TIMES[1] decides: UTIME_OMIT leaves the file alone (once it is
   known to exist), UTIME_NOW (or TIMES NULL) sets it to now.
   AT_SYMLINK_NOFOLLOW: a link's own time can't be set (UnixLib's links
   are files whose time is the link's), so it is set as without.  */
int
__ul_utimens (const char *path, const struct timespec times[2])
{
  if (times == NULL)
    return utimes (path, NULL);
  for (int i = 0; i < 2; i++)
    if (times[i].tv_nsec != UTIME_NOW && times[i].tv_nsec != UTIME_OMIT
	&& (times[i].tv_nsec < 0 || times[i].tv_nsec >= 1000000000))
      return __set_errno (EINVAL);
  if (times[1].tv_nsec == UTIME_OMIT)
    {
      struct stat st;
      return stat (path, &st);
    }
  if (times[1].tv_nsec == UTIME_NOW)
    return utimes (path, NULL);
  struct timeval tv[2];
  tv[0].tv_sec = tv[1].tv_sec = times[1].tv_sec;
  tv[0].tv_usec = tv[1].tv_usec = times[1].tv_nsec / 1000;
  return utimes (path, tv);
}

int
utimensat (int dirfd, const char *path, const struct timespec times[2],
	   int flags)
{
  char buf[AT_BUF];
  if (flags & ~AT_SYMLINK_NOFOLLOW)
    return __set_errno (EINVAL);
  const char *p = __ul_at_path (dirfd, path, buf, sizeof (buf));
  if (p == NULL)
    return -1;
  return __ul_utimens (p, times);
}
