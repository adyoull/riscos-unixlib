/* The path a *at function's DIRFD and PATH name.
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P70): for openat, fstatat, faccessat, fchmodat, fchownat,
   mkdirat, unlinkat, renameat, readlinkat, symlinkat and utimensat
   (unix/at*.c).  Requested by the GNU Octave port and Multicore's
   sysbench and 7-Zip builds.

   PATH as it is when it is absolute or DIRFD is AT_FDCWD; otherwise the
   directory DIRFD has open (a RISC OS directory opened with open (), or
   one of opendir's), as a Unix path, then "/" and PATH.  Absolute means
   starting with '/', or a RISC OS path UnixLib takes as one: a filing
   system or path variable ("SDFS::Disc.$.x", "Prefix:x"), '$', '<' (a
   system variable), '%', '&', '@', '\\' or '^'.  */

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unixlib/local.h>

#include <internal/dev.h>
#include <internal/unix.h>
#include <internal/at.h>

static int
absolute (const char *path)
{
  if (strchr ("/$<%&@\\^", path[0]) != NULL)
    return 1;
  /* A filing system or path variable: a ':' before any '/'.  */
  for (const char *p = path; *p != '\0' && *p != '/'; p++)
    if (*p == ':')
      return 1;
  return 0;
}

const char *
__ul_at_path (int dirfd, const char *path, char *buf, size_t size)
{
  if (path == NULL)
    return (const char *) (__set_errno (EFAULT), NULL);
  if (path[0] == '\0')
    return (const char *) (__set_errno (ENOENT), NULL);
  if (dirfd == AT_FDCWD || absolute (path))
    return path;

  if (BADF (dirfd))
    return (const char *) (__set_errno (EBADF), NULL);
  const struct __unixlib_fd *file_desc = getfd (dirfd);
  if (file_desc->devicehandle->type != DEV_RISCOS
      || (file_desc->dflag & FILE_ISDIR) == 0)
    return (const char *) (__set_errno (ENOTDIR), NULL);
  const char *dir = ((const DIR *) file_desc->devicehandle->handle.ptr)->dd_name_can;

  if (__unixify_std (dir, buf, size, 0) == NULL)
    return (const char *) (__set_errno (ENAMETOOLONG), NULL);
  size_t len = strlen (buf), plen = strlen (path);
  if (len + 1 + plen + 1 > size)
    return (const char *) (__set_errno (ENAMETOOLONG), NULL);
  if (len == 0 || buf[len - 1] != '/')
    buf[len++] = '/';
  memcpy (buf + len, path, plen + 1);
  return buf;
}
