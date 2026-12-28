/* Copyright (c) 2026 Andrew Youll.  */
/* attest: P69-P71 (8 Dec 2026).  Each check prints "ok" or "WRONG";
   PASS at the end if none were wrong.
   - clock () counts from the program's start (P69): small at start, and
     getrusage's ru_utime and times () with it; differences unchanged.
   - The *at functions (P70) on a directory opened with open (): openat
     (O_CREAT), fstatat (and AT_SYMLINK_NOFOLLOW), faccessat, fchmodat,
     mkdirat, renameat, readlinkat (EINVAL on a plain file), unlinkat
     (and AT_REMOVEDIR), utimensat (a set time, UTIME_OMIT, UTIME_NOW),
     futimens; AT_FDCWD; an absolute path ignores DIRFD; EBADF and
     ENOTDIR.
   - sysinfo, get_nprocs, get_phys_pages, get_avphys_pages (P71).  */
#define _GNU_SOURCE 1
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/sysinfo.h>
#include <sys/times.h>
#include <time.h>
#include <unistd.h>

static int wrong;

static void
check (const char *what, int ok)
{
  printf ("%-58s %s\n", what, ok ? "ok" : "WRONG");
  if (!ok)
    wrong++;
}

static void
clock_checks (void)
{
  clock_t c = clock ();
  printf ("  clock () at start: %ld\n", (long) c);
  check ("clock () under 2 s at start", c >= 0 && c < 200);
  struct rusage ru;
  getrusage (RUSAGE_SELF, &ru);
  printf ("  getrusage ru_utime: %ld.%06ld s\n", (long) ru.ru_utime.tv_sec,
	  (long) ru.ru_utime.tv_usec);
  check ("getrusage ru_utime under 2 s", ru.ru_utime.tv_sec < 2);
  struct tms t;
  clock_t r = times (&t);
  check ("times (): tms_utime under 2 s", t.tms_utime < 200 && r >= 0);
  struct timespec a, b;
  clock_t c1 = clock ();
  clock_gettime (CLOCK_MONOTONIC, &a);
  do
    clock_gettime (CLOCK_MONOTONIC, &b);
  while ((b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000 < 300);
  clock_t c2 = clock ();
  printf ("  clock () over 300 ms: %ld\n", (long) (c2 - c1));
  check ("clock () differences as before (29-32 cs over 300 ms)",
	 c2 - c1 >= 29 && c2 - c1 <= 32);
}

static void
at_checks (void)
{
  const char *top = "/tmp/attest";
  char path[256];
  /* Clean up a previous run.  */
  unlink ("/tmp/attest/sub2/f2.txt");
  unlink ("/tmp/attest/f.txt");
  rmdir ("/tmp/attest/sub2");
  rmdir ("/tmp/attest/sub");
  rmdir (top);
  check ("mkdir /tmp/attest", mkdir (top, 0777) == 0);
  int d = open (top, O_RDONLY);
  check ("open of the directory", d >= 0);
  if (d < 0)
    return;
  int f = openat (d, "f.txt", O_CREAT | O_WRONLY | O_TRUNC, 0666);
  check ("openat (O_CREAT) f.txt", f >= 0);
  if (f >= 0)
    {
      write (f, "hello", 5);
      close (f);
    }
  struct stat st, st2;
  check ("stat /tmp/attest/f.txt: 5 bytes",
	 stat ("/tmp/attest/f.txt", &st) == 0 && st.st_size == 5);
  check ("fstatat (d, f.txt): 5 bytes",
	 fstatat (d, "f.txt", &st2, 0) == 0 && st2.st_size == 5);
  check ("fstatat AT_SYMLINK_NOFOLLOW",
	 fstatat (d, "f.txt", &st2, AT_SYMLINK_NOFOLLOW) == 0 && st2.st_size == 5);
  check ("faccessat R_OK|W_OK", faccessat (d, "f.txt", R_OK | W_OK, 0) == 0);
  errno = 0;
  check ("faccessat on a missing file: ENOENT",
	 faccessat (d, "nope", F_OK, 0) == -1 && errno == ENOENT);
  check ("fchmodat 0444", fchmodat (d, "f.txt", 0444, 0) == 0);
  check ("... not writable then", faccessat (d, "f.txt", W_OK, 0) == -1);
  fchmodat (d, "f.txt", 0666, 0);
  check ("mkdirat sub", mkdirat (d, "sub", 0777) == 0);
  check ("fstatat sub is a directory",
	 fstatat (d, "sub", &st2, 0) == 0 && S_ISDIR (st2.st_mode));
  check ("renameat sub -> sub2", renameat (d, "sub", d, "sub2") == 0);
  check ("... sub is gone, sub2 is there",
	 fstatat (d, "sub", &st2, 0) == -1 && fstatat (d, "sub2", &st2, 0) == 0);
  int f2 = openat (d, "sub2/f2.txt", O_CREAT | O_WRONLY, 0666);
  check ("openat sub2/f2.txt (a path below DIRFD)", f2 >= 0);
  if (f2 >= 0)
    close (f2);
  int sd = openat (d, "sub2", O_RDONLY);
  check ("openat of a subdirectory, then fstatat from it",
	 sd >= 0 && fstatat (sd, "f2.txt", &st2, 0) == 0);
  char lb[64];
  errno = 0;
  check ("readlinkat on a plain file: EINVAL",
	 readlinkat (d, "f.txt", lb, sizeof lb) == -1 && errno == EINVAL);

  /* Times: RISC OS keeps the modification time, to the centisecond.  */
  struct timespec ts[2] = { { 1000000000, 0 }, { 1500000000, 250000000 } };
  check ("utimensat a set time", utimensat (d, "f.txt", ts, 0) == 0);
  check ("... st_mtime is 1500000000",
	 fstatat (d, "f.txt", &st2, 0) == 0 && st2.st_mtime == 1500000000);
  ts[1].tv_nsec = UTIME_OMIT;
  ts[1].tv_sec = 5;
  check ("utimensat UTIME_OMIT leaves it",
	 utimensat (d, "f.txt", ts, 0) == 0 && stat ("/tmp/attest/f.txt", &st2) == 0
	 && st2.st_mtime == 1500000000);
  ts[1].tv_nsec = UTIME_NOW;
  time_t now = time (NULL);
  check ("utimensat UTIME_NOW: now",
	 utimensat (d, "f.txt", ts, 0) == 0 && stat ("/tmp/attest/f.txt", &st2) == 0
	 && st2.st_mtime >= now - 2 && st2.st_mtime <= now + 2);
  ts[1].tv_nsec = 1000000000;
  errno = 0;
  check ("utimensat bad tv_nsec: EINVAL",
	 utimensat (d, "f.txt", ts, 0) == -1 && errno == EINVAL);
  f = openat (d, "f.txt", O_RDONLY);
  struct timespec ts2[2] = { { 0, UTIME_OMIT }, { 1600000000, 0 } };
  check ("futimens a set time",
	 f >= 0 && futimens (f, ts2) == 0 && stat ("/tmp/attest/f.txt", &st2) == 0
	 && st2.st_mtime == 1600000000);
  ts2[1].tv_sec = 1650000000;
  check ("futimens on the directory's descriptor",
	 futimens (d, ts2) == 0 && stat (top, &st2) == 0
	 && st2.st_mtime == 1650000000);
  errno = 0;
  check ("a file's descriptor as DIRFD: ENOTDIR",
	 f >= 0 && fstatat (f, "x", &st2, 0) == -1 && errno == ENOTDIR);
  if (f >= 0)
    close (f);
  errno = 0;
  check ("a bad DIRFD: EBADF", fstatat (99, "x", &st2, 0) == -1 && errno == EBADF);
  check ("an absolute path ignores DIRFD",
	 fstatat (99, "/tmp/attest/f.txt", &st2, 0) == 0);
  /* AT_FDCWD: the same answer as stat itself, relative and absolute.  */
  int cd = chdir (top);
  int r1 = stat ("f.txt", &st);
  int e1 = errno;
  int r2 = fstatat (AT_FDCWD, "f.txt", &st2, 0);
  int e2 = errno;
  printf ("  chdir %d; stat (\"f.txt\") %d (errno %d); fstatat AT_FDCWD %d (errno %d)\n",
	  cd, r1, e1, r2, e2);
  check ("AT_FDCWD: as stat, relative", r1 == r2 && (r1 == 0 || e1 == e2));
  chdir ("/");
  check ("AT_FDCWD: an absolute path",
	 fstatat (AT_FDCWD, "/tmp/attest/f.txt", &st2, 0) == 0);
  errno = 0;
  check ("\"\": ENOENT", fstatat (d, "", &st2, 0) == -1 && errno == ENOENT);

  check ("unlinkat sub2/f2.txt", unlinkat (d, "sub2/f2.txt", 0) == 0);
  check ("unlinkat sub2 AT_REMOVEDIR", unlinkat (d, "sub2", AT_REMOVEDIR) == 0);
  check ("unlinkat f.txt", unlinkat (d, "f.txt", 0) == 0);
  check ("... all gone", fstatat (d, "f.txt", &st2, 0) == -1);
  if (sd >= 0)
    close (sd);
  close (d);
  check ("rmdir /tmp/attest", rmdir (top) == 0);
  (void) path;
}

static void
sysinfo_checks (void)
{
  struct sysinfo si;
  check ("sysinfo", sysinfo (&si) == 0);
  printf ("  uptime %ld s, RAM %lu pages, free %lu pages of %u bytes\n",
	  si.uptime, si.totalram, si.freeram, si.mem_unit);
  check ("... uptime > 0, RAM > 256 MB, 0 < free < RAM",
	 si.uptime > 0 && si.mem_unit > 0
	 && (unsigned long long) si.totalram * si.mem_unit > 256ull << 20
	 && si.freeram > 0 && si.freeram < si.totalram);
  check ("struct sysinfo is glibc's size (64 bytes)", sizeof (si) == 64);
  check ("get_phys_pages = totalram", get_phys_pages () == (long) si.totalram);
  long av = get_avphys_pages ();
  check ("get_avphys_pages near freeram",
	 av > 0 && av <= (long) si.totalram);
  printf ("  get_nprocs %d, get_nprocs_conf %d\n", get_nprocs (), get_nprocs_conf ());
  check ("get_nprocs = sysconf", get_nprocs () == sysconf (_SC_NPROCESSORS_ONLN));
}

int
main (void)
{
  clock_checks ();
  at_checks ();
  sysinfo_checks ();
  printf ("%d wrong\n%s\n", wrong, wrong ? "FAIL" : "PASS");
  return wrong != 0;
}
