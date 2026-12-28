/* Copyright (c) 2026 Andrew Youll.  */
/* P70: with _FILE_OFFSET_BITS=64, openat and fstatat go to openat64 and
   __unixlib_fstatat64 (as open and stat do).  */
#define _GNU_SOURCE 1
#include <fcntl.h>
#include <sys/stat.h>
int
f (void)
{
  struct stat st;
  return openat (AT_FDCWD, "x", O_RDONLY) + fstatat (AT_FDCWD, "x", &st, 0);
}
