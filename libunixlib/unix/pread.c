/* pread (), pwrite (), pread64 (), pwrite64 ()
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

/* 2026 (W41, riscos-unixlib-web): read or write at a given offset without
   moving the descriptor's file position, atomically with respect to the
   program's other threads (unix/dev.c, __fspread).  Only for RISC OS
   files: pipes, sockets and other devices give ESPIPE, as POSIX asks.
   Before, programs had to lseek, read and lseek back (Skia's file streams
   in the web browser), which another thread could move in between.  */

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/types.h>
#include <unistd.h>

#include <internal/dev.h>
#include <internal/unix.h>
#include <internal/fd.h>

static struct __unixlib_fd *
pfile (int fd, int mode_wanted)
{
  if (BADF (fd))
    {
      (void) __set_errno (EBADF);
      return NULL;
    }
  struct __unixlib_fd *file_desc = getfd (fd);
  int mode = file_desc->fflag & O_ACCMODE;
  if (mode == mode_wanted)
    {
      (void) __set_errno (EBADF);	/* opened write-only / read-only */
      return NULL;
    }
  if (file_desc->devicehandle->type != DEV_RISCOS)
    {
      (void) __set_errno (ESPIPE);
      return NULL;
    }
  return file_desc;
}

ssize_t
pread64 (int fd, void *buf, size_t nbytes, __off64_t offset)
{
  PTHREAD_UNSAFE_CANCELLATION

  struct __unixlib_fd *file_desc = pfile (fd, O_WRONLY);
  if (file_desc == NULL)
    return -1;
  if (offset < 0)
    return __set_errno (EINVAL);
  if (nbytes == 0)
    return 0;
  if ((unsigned long long) offset > 0xffffffffull)
    return 0;			/* RISC OS files end before 4 GB */
  __u->usage.ru_inblock++;
  return __fspread (file_desc, buf, nbytes, (unsigned long long) offset);
}

ssize_t
pwrite64 (int fd, const void *buf, size_t nbytes, __off64_t offset)
{
  PTHREAD_UNSAFE_CANCELLATION

  struct __unixlib_fd *file_desc = pfile (fd, O_RDONLY);
  if (file_desc == NULL)
    return -1;
  if (offset < 0)
    return __set_errno (EINVAL);
  if (nbytes == 0)
    return 0;
  if ((unsigned long long) offset + nbytes > 0xffffffffull)
    return __set_errno (EFBIG);
  __u->usage.ru_oublock++;
  return __fspwrite (file_desc, buf, nbytes, (unsigned long long) offset);
}

ssize_t
pread (int fd, void *buf, size_t nbytes, __off_t offset)
{
  return pread64 (fd, buf, nbytes, (__off64_t) offset);
}

ssize_t
pwrite (int fd, const void *buf, size_t nbytes, __off_t offset)
{
  return pwrite64 (fd, buf, nbytes, (__off64_t) offset);
}
