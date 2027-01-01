/* Copyright (c) 2026 Andrew Youll.  */
/* fdopendir.
   2026 (P93): new, for the OpenJDK port (Files.walk with
   SecureDirectoryStream).  A directory stream on the directory FD was
   opened on (open (dir, O_RDONLY)); the stream owns FD from then on:
   dirfd () gives it back and closedir () closes it.  */

#include <dirent.h>
#include <errno.h>

#include <internal/dev.h>
#include <internal/fd.h>
#include <internal/unix.h>
#include <unixlib/local.h>
#include <pthread.h>

DIR *
fdopendir (int fd)
{
  PTHREAD_UNSAFE

  if (BADF (fd))
    {
      (void) __set_errno (EBADF);
      return NULL;
    }
  const struct __unixlib_fd *file_desc = getfd (fd);
  if (file_desc->devicehandle->type != DEV_RISCOS
      || !(file_desc->dflag & FILE_ISDIR))
    {
      (void) __set_errno (ENOTDIR);
      return NULL;
    }
  /* The directory's RISC OS name, as open () kept it.  */
  const DIR *d = (const DIR *) file_desc->devicehandle->handle.ptr;
  DIR *stream = opendir (d->dd_name_can);
  if (stream != NULL)
    stream->fd = fd;
  return stream;
}
