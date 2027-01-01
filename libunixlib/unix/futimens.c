/* futimens ()
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P70): POSIX.1-2008; see unix/atpath.c for DIRFD.  One function
   to a file, so a program with its own copy of one (gnulib's) still
   links with the rest.  */

#include <dirent.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <internal/dev.h>
#include <internal/local.h>
#include <internal/unix.h>

extern int __ul_utimens (const char *path, const struct timespec times[2]);

/* The times of the file FD has open: a RISC OS file or directory (by its
   canonical name, which utimes takes as it is).  Others: EBADF for none,
   ENOSYS otherwise.  */
int
futimens (int fd, const struct timespec times[2])
{
  if (BADF (fd))
    return __set_errno (EBADF);
  const struct __unixlib_fd *file_desc = getfd (fd);
  if (file_desc->devicehandle->type != DEV_RISCOS)
    return __set_errno (ENOSYS);
  char *name;
  if (file_desc->dflag & FILE_ISDIR)
    name = strdup (((const DIR *) file_desc->devicehandle->handle.ptr)->dd_name_can);
  else
    name = __canonicalise_handle (file_desc->devicehandle->handle.os);
  if (name == NULL)
    return -1;
  int r = __ul_utimens (name, times);
  free (name);
  return r;
}
