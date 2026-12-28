/* Copyright (c) 2026 Andrew Youll.  */
/* P70, P71: the *at functions, utimensat, futimens and <sys/sysinfo.h>
   are declared and link.  */
#define _GNU_SOURCE 1
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <sys/sysinfo.h>
#include <unistd.h>

_Static_assert (sizeof (struct sysinfo) == 64, "glibc's 32-bit size");
_Static_assert (AT_FDCWD == -100 && AT_SYMLINK_NOFOLLOW == 0x100
		&& AT_REMOVEDIR == 0x200, "glibc's values");

int
main (void)
{
  struct stat st;
  struct timespec ts[2] = { { 0, UTIME_NOW }, { 0, UTIME_OMIT } };
  struct sysinfo si;
  char b[16];
  int d = openat (AT_FDCWD, "/tmp", O_RDONLY);
  int r = fstatat (d, "x", &st, AT_SYMLINK_NOFOLLOW)
    + faccessat (d, "x", R_OK, AT_EACCESS) + fchmodat (d, "x", 0644, 0)
    + fchownat (d, "x", 0, 0, 0) + mkdirat (d, "y", 0777)
    + unlinkat (d, "y", AT_REMOVEDIR) + renameat (d, "x", d, "z")
    + (int) readlinkat (d, "z", b, sizeof b) + symlinkat ("z", d, "w")
    + utimensat (d, "z", ts, 0) + futimens (d, ts)
    + sysinfo (&si) + get_nprocs () + get_nprocs_conf ()
    + (int) get_phys_pages () + (int) get_avphys_pages ();
  return r;
}
