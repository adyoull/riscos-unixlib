/* Copyright (c) 2026 Andrew Youll.  */
/* statvfs, fstatvfs (and their 64-bit forms), statfs, fstatfs.
   2026 (P93): new, for the OpenJDK port (java.nio FileStore,
   File.getFreeSpace / getTotalSpace / getUsableSpace).  statfs and
   fstatfs used to fail with ENOSYS.

   The sizes come from the file system holding the object:
   OS_FSControl 55 (64-bit free space and disc size), or 49 (32-bit) on
   file systems without 55.  Counts are in units of 4 KB; RISC OS has no
   inode counts (0), and names are up to 255 characters.  */

#define _LARGEFILE64_SOURCE 1

#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <swis.h>
#include <sys/stat.h>
#include <sys/statfs.h>
#include <sys/statvfs.h>
#include <unixlib/local.h>

#include <internal/dev.h>
#include <internal/fd.h>
#include <internal/local.h>
#include <internal/os.h>
#include <internal/unix.h>
#include <pthread.h>

#define UNIT 4096u

/* Fill BUF for the RISC OS object NAME.  */
static int
from_riscos_name (const char *name, struct statvfs64 *buf)
{
  unsigned int free_lo, free_hi, size_lo, size_hi, big;
  unsigned long long free_bytes, size_bytes;
  if (_swix (OS_FSControl, _INR (0, 1) | _OUTR (0, 4), 55, name,
	     &free_lo, &free_hi, &big, &size_lo, &size_hi) == NULL)
    {
      free_bytes = ((unsigned long long) free_hi << 32) | free_lo;
      size_bytes = ((unsigned long long) size_hi << 32) | size_lo;
    }
  else
    {
      const _kernel_oserror *err;
      err = _swix (OS_FSControl, _INR (0, 1) | _OUTR (0, 2), 49, name,
		   &free_lo, &big, &size_lo);
      if (err != NULL)
	return __ul_seterr (err, ENOSYS);
      free_bytes = free_lo;
      size_bytes = size_lo;
    }
  memset (buf, 0, sizeof (*buf));
  buf->f_bsize = UNIT;
  buf->f_frsize = UNIT;
  buf->f_blocks = size_bytes / UNIT;
  buf->f_bfree = free_bytes / UNIT;
  buf->f_bavail = free_bytes / UNIT;
  buf->f_namemax = 255;
  return 0;
}

int
statvfs64 (const char *file, struct statvfs64 *buf)
{
  PTHREAD_UNSAFE

  if (file == NULL || buf == NULL)
    return __set_errno (EFAULT);
  /* That it exists, and is a file or directory (not a device).  */
  struct stat st;
  if (stat (file, &st) != 0)
    return -1;
  if (st.st_dev != DEV_RISCOS)
    return __set_errno (ENOSYS);
  char name[_POSIX_PATH_MAX];
  if (__riscosify_std (file, 0, name, sizeof (name), NULL) == NULL)
    return __set_errno (ENAMETOOLONG);
  return from_riscos_name (name, buf);
}

int
fstatvfs64 (int fd, struct statvfs64 *buf)
{
  PTHREAD_UNSAFE

  if (buf == NULL)
    return __set_errno (EFAULT);
  if (BADF (fd))
    return __set_errno (EBADF);
  const struct __unixlib_fd *file_desc = getfd (fd);
  if (file_desc->devicehandle->type != DEV_RISCOS)
    return __set_errno (ENOSYS);
  char *name;
  if (file_desc->dflag & FILE_ISDIR)
    name = strdup (((DIR *) file_desc->devicehandle->handle.ptr)->dd_name_can);
  else
    name = __canonicalise_handle (file_desc->devicehandle->handle.os);
  if (name == NULL)
    return __set_errno (EBADF);
  int r = from_riscos_name (name, buf);
  free (name);
  return r;
}

/* The 32-bit forms: EOVERFLOW if a count doesn't fit (16 TB).  */
static int
to32 (const struct statvfs64 *b, struct statvfs *buf)
{
  if (b->f_blocks > 0xFFFFFFFFull)
    return __set_errno (EOVERFLOW);
  memset (buf, 0, sizeof (*buf));
  buf->f_bsize = b->f_bsize;
  buf->f_frsize = b->f_frsize;
  buf->f_blocks = b->f_blocks;
  buf->f_bfree = b->f_bfree;
  buf->f_bavail = b->f_bavail;
  buf->f_namemax = b->f_namemax;
  return 0;
}

int
statvfs (const char *file, struct statvfs *buf)
{
  struct statvfs64 b;
  if (statvfs64 (file, &b) != 0)
    return -1;
  return to32 (&b, buf);
}

int
fstatvfs (int fd, struct statvfs *buf)
{
  struct statvfs64 b;
  if (fstatvfs64 (fd, &b) != 0)
    return -1;
  return to32 (&b, buf);
}

static int
to_statfs (const struct statvfs64 *b, struct statfs *buf)
{
  if (b->f_blocks > 0xFFFFFFFFull)
    return __set_errno (EOVERFLOW);
  memset (buf, 0, sizeof (*buf));
  buf->f_bsize = b->f_bsize;
  buf->f_blocks = b->f_blocks;
  buf->f_bfree = b->f_bfree;
  buf->f_bavail = b->f_bavail;
  buf->f_namelen = b->f_namemax;
  return 0;
}

int
statfs (const char *file, struct statfs *buf)
{
  struct statvfs64 b;
  if (buf == NULL)
    return __set_errno (EFAULT);
  if (statvfs64 (file, &b) != 0)
    return -1;
  return to_statfs (&b, buf);
}

int
fstatfs (int fd, struct statfs *buf)
{
  struct statvfs64 b;
  if (buf == NULL)
    return __set_errno (EFAULT);
  if (fstatvfs64 (fd, &b) != 0)
    return -1;
  return to_statfs (&b, buf);
}
