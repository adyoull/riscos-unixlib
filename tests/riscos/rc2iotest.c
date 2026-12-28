/* Copyright (c) 2026 Andrew Youll.  */
#define _GNU_SOURCE 1
#define _LARGEFILE64_SOURCE 1
/* rc2iotest: P143-P151 (rc2 I/O fixes).  Run in an empty scratch directory
   (it makes "ul_t" there).  Usage: rc2iotest [mode]  (no mode = all but
   tty/sig/canonlong/stdin).  Modes: poll fsopen symlink stat access acsig
   type readdir canon canonlong tty pread stdin
   stdin:  *rc2iotest stdin < somefile   (somefile >= 20 bytes)  */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <kernel.h>
#include <swis.h>
#include <unixlib/local.h>

/* ',xyz' file types on (UnixLib's default is off): the type checks use
   them.  */
int __riscosify_control = __RISCOSIFY_FILETYPE_EXT | __RISCOSIFY_FILETYPE_FFF_EXT;

static int bad;
static void check (const char *what, int ok)
{
  printf ("%-64s %s\n", what, ok ? "ok" : "FAIL");
  bad |= !ok;
}

static void mkfile (const char *name, int len)
{
  int fd = open (name, O_WRONLY | O_CREAT | O_TRUNC, 0666);
  char b[256];
  for (int i = 0; i < len; i++)
    {
      b[i % 256] = (char) i;
      if (i % 256 == 255 || i == len - 1)
	write (fd, b, i % 256 + 1);
    }
  close (fd);
}

static int ro_filetype (const char *ro)
{
  int type = 0, ft = -1;
  if (_swix (OS_File, _INR (0, 1) | _OUT (0) | _OUT (6), 23, ro, &type, &ft))
    return -2;
  return type ? ft : -3;
}

/* P143 */
static void t_poll (void)
{
  mkfile ("ul_t/pf", 10);
  int f = open ("ul_t/pf", O_RDONLY);
  struct pollfd p[5] = {
    { f, POLLIN | POLLOUT, 0x7777 },
    { -1, POLLIN, 0x7777 },
    { 60, POLLIN, 0x7777 },		/* unopened, < maxfd */
    { 300, POLLIN, 0x7777 },		/* >= FD_SETSIZE */
    { 1000, POLLIN, 0x7777 },		/* ARMEABISupport range */
  };
  int r = poll (p, 5, -1);
  check ("poll: count by entries (file once, 3 NVAL) = 4", r == 4);
  check ("poll: file POLLIN|POLLOUT", p[0].revents == (POLLIN | POLLOUT));
  check ("poll: fd -1 revents 0", p[1].revents == 0);
  check ("poll: bad fds POLLNVAL", p[2].revents == POLLNVAL
	 && p[3].revents == POLLNVAL && p[4].revents == POLLNVAL);

  struct pollfd d[2] = { { f, POLLIN, 0 }, { f, POLLOUT, 0 } };
  r = poll (d, 2, 0);
  check ("poll: duplicate fd, each gets only what it asked (POSIX)",
	 r == 2 && d[0].revents == POLLIN && d[1].revents == POLLOUT);

  int s = socket (AF_INET, SOCK_DGRAM, 0);
  if (s >= 0)
    {
      struct sockaddr_in a = { 0 };
      a.sin_family = AF_INET;
      a.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
      bind (s, (struct sockaddr *) &a, sizeof a);
      struct pollfd q = { s, POLLIN, 0x7777 };
      r = poll (&q, 1, 0);
      check ("poll: idle socket, timeout 0 -> 0, revents cleared",
	     r == 0 && q.revents == 0);
      clock_t t0 = clock ();
      r = poll (&q, 1, 120);
      check ("poll: idle socket waits ~120 ms", r == 0
	     && clock () - t0 >= CLOCKS_PER_SEC / 10);
      close (s);
    }
  clock_t t0 = clock ();
  r = poll (NULL, 0, 100);
  check ("poll (NULL, 0, 100) sleeps, returns 0",
	 r == 0 && clock () - t0 >= CLOCKS_PER_SEC / 20);
  struct pollfd n = { f, POLLIN, 0 };
  check ("poll: timeout -7 is infinite (ready fd returns 1)",
	 poll (&n, 1, -7) == 1 && n.revents == POLLIN);
  close (f);
}

/* P144 */
static void t_fsopen (void)
{
  struct stat st;
  rmdir ("ul_t/s/c");
  mkdir ("ul_t/s", 0777);
  errno = 0;
  int fd = open ("ul_t/s/x.c", O_WRONLY | O_TRUNC);
  check ("open missing x.c O_WRONLY|O_TRUNC -> ENOENT", fd < 0 && errno == ENOENT);
  check ("... and no suffix directory made", stat ("ul_t/s/c", &st) != 0);
  fd = open ("ul_t/s/x.c", O_RDWR);
  check ("open missing x.c O_RDWR -> ENOENT, no dir",
	 fd < 0 && errno == ENOENT && stat ("ul_t/s/c", &st) != 0);
  fd = open ("ul_t/s/x.c", O_WRONLY | O_CREAT | O_TRUNC, 0666);
  check ("open O_CREAT makes suffix dir + file", fd >= 0
	 && stat ("ul_t/s/c", &st) == 0 && S_ISDIR (st.st_mode));
  write (fd, "hello", 5);
  close (fd);
  fd = open ("ul_t/s/x.c", O_WRONLY | O_TRUNC);
  check ("existing x.c O_WRONLY|O_TRUNC opens, truncates", fd >= 0
	 && fstat (fd, &st) == 0 && st.st_size == 0);
  close (fd);
  FILE *fp = fopen ("ul_t/s/y.h", "w");
  check ("fopen y.h \"w\" creates h dir", fp != NULL
	 && stat ("ul_t/s/h", &st) == 0);
  if (fp)
    fclose (fp);
  fp = fopen ("ul_t/s/z.h", "a");
  check ("fopen z.h \"a\" creates", fp != NULL);
  if (fp)
    fclose (fp);
  char t[] = "ul_t/s/tmpXXXXXX";
  fd = mkstemp (t);
  check ("mkstemp (O_CREAT|O_EXCL)", fd >= 0);
  if (fd >= 0)
    close (fd), unlink (t);
}

/* P145 */
static void t_symlink (void)
{
  struct stat st;
  mkfile ("ul_t/t.txt", 123);
  unlink ("ul_t/l"); unlink ("ul_t/la"); unlink ("ul_t/lb"); unlink ("ul_t/l2");
  check ("symlink", symlink ("t.txt", "ul_t/l") == 0);
  symlink ("l", "ul_t/l2");
  check ("stat via 2 links: size 123, regular",
	 stat ("ul_t/l2", &st) == 0 && st.st_size == 123 && S_ISREG (st.st_mode));
  check ("lstat link: S_ISLNK", lstat ("ul_t/l", &st) == 0 && S_ISLNK (st.st_mode));
  int fd = open ("ul_t/l2", O_RDONLY);
  char b[200];
  check ("open via links reads 123", fd >= 0 && read (fd, b, 200) == 123);
  close (fd);
  symlink ("lb", "ul_t/la");
  symlink ("la", "ul_t/lb");
  errno = 0;
  check ("stat loop -> ELOOP", stat ("ul_t/la", &st) != 0 && errno == ELOOP);
  errno = 0;
  check ("open loop -> ELOOP", open ("ul_t/la", O_RDONLY) < 0 && errno == ELOOP);
  symlink ("nothere", "ul_t/ld");
  errno = 0;
  check ("dangling: open O_RDONLY -> ENOENT",
	 open ("ul_t/ld", O_RDONLY) < 0 && errno == ENOENT);
  unlink ("ul_t/ld");
  fd = open ("ul_t", O_RDONLY);
  check ("open dir O_RDONLY", fd >= 0);
  close (fd);
  errno = 0;
  check ("open dir O_WRONLY -> EISDIR", open ("ul_t", O_WRONLY) < 0 && errno == EISDIR);
  chmod ("ul_t/t.txt", 0444);
  errno = 0;
  check ("read-only file O_WRONLY via link -> EACCES",
	 open ("ul_t/l", O_WRONLY) < 0 && errno == EACCES);
  chmod ("ul_t/t.txt", 0644);
  errno = 0;
  check ("O_CREAT|O_EXCL on existing via link -> EEXIST",
	 open ("ul_t/l", O_WRONLY | O_CREAT | O_EXCL, 0666) < 0 && errno == EEXIST);
  struct stat a, c;
  stat ("ul_t/t.txt", &a);
  stat ("ul_t/l", &c);
  check ("stat(link) == stat(target): mtime, mode, size",
	 a.st_mtime == c.st_mtime && a.st_mode == c.st_mode && a.st_size == c.st_size);
}

/* P146 */
static void t_stat (void)
{
  struct stat st;
  mkdir ("ul_t/s", 0777);
  mkfile ("ul_t/s/q.c", 7);			/* RISC OS ul_t.s.c.q */
  check ("stat q.c (suffix-swapped retry)", stat ("ul_t/s/q.c", &st) == 0
	 && st.st_size == 7 && st.st_ino != 0);
  check ("stat c (dir, no dot)", stat ("ul_t/s/c", &st) == 0 && S_ISDIR (st.st_mode));
  check ("stat ul_t/s/c/q (RISC OS-ish path)", stat ("ul_t/s/c/q", &st) == 0);
  errno = 0;
  check ("stat missing nodot -> ENOENT", stat ("ul_t/s/nodot", &st) != 0 && errno == ENOENT);
  mkfile ("ul_t/s/r,ffb", 3);
  check ("stat r,ffb (,xyz, no dot)", stat ("ul_t/s/r,ffb", &st) == 0 && st.st_size == 3);
  {
    /* (P145 fix) stat follows links with OS_File 23, lstat reads OS_File
       17: the same object must give the same times and mode.  */
    struct stat ls;
    check ("stat == lstat for a typed file (mtime, mode)",
	   stat ("ul_t/s/r,ffb", &st) == 0 && lstat ("ul_t/s/r,ffb", &ls) == 0
	   && st.st_mtime == ls.st_mtime && st.st_mode == ls.st_mode);
    mkfile ("ul_t/s/plain", 5);
    check ("stat == lstat for an untyped-name file",
	   stat ("ul_t/s/plain", &st) == 0 && lstat ("ul_t/s/plain", &ls) == 0
	   && st.st_mtime == ls.st_mtime && st.st_mode == ls.st_mode);
  }
  mkdir ("ul_t/s/c/dd", 0777);			/* RISC OS ul_t.s.c.dd = dd.c */
  check ("stat dd.c (dir found by suffix swap)", stat ("ul_t/s/dd.c", &st) == 0
	 && S_ISDIR (st.st_mode));
  /* A trailing '/' is never suffix-swapped (translate_or_null strips it
     after last_out_slash is set, so the swap writes past the terminator):
     both tries name ul_t.s.dd/c.  Same result before and after P146.  */
  int r1 = stat ("ul_t/s/dd.c/", &st), r2 = stat ("ul_t/s/dd.c/./", &st);
  printf ("(info) stat dd.c/ %d, dd.c/./ %d (pre-existing: -1 both)\n", r1, r2);
}

static void t_access (void)
{
  struct stat a, b;
  mkfile ("ul_t/t.txt", 123);
  stat ("ul_t/t.txt", &a);
  check ("access F_OK existing", access ("ul_t/t.txt", F_OK) == 0);
  errno = 0;
  check ("access missing -> ENOENT", access ("ul_t/nofile", F_OK) != 0 && errno == ENOENT);
  errno = 0;
  check ("access missing x.c -> ENOENT", access ("ul_t/nof.c", R_OK) != 0 && errno == ENOENT);
  chmod ("ul_t/t.txt", 0444);
  errno = 0;
  check ("access W_OK read-only -> EACCES", access ("ul_t/t.txt", W_OK) != 0 && errno == EACCES);
  chmod ("ul_t/t.txt", 0644);
  check ("access R_OK|W_OK", access ("ul_t/t.txt", R_OK | W_OK) == 0);
  stat ("ul_t/t.txt", &b);
  check ("stat after access still has st_ino (flag cleared)",
	 b.st_ino != 0 && b.st_ino == a.st_ino);
}

/* P146 flag vs a signal handler's stat */
static volatile int sig_zero, sig_n;
static void on_alarm (int s)
{
  struct stat st;
  (void) s;
  if (stat ("ul_t/t.txt", &st) == 0)
    {
      sig_n++;
      if (st.st_ino == 0)
	sig_zero++;
    }
}
static void t_acsig (void)
{
  mkfile ("ul_t/t.txt", 1);
  signal (SIGALRM, on_alarm);
  struct itimerval it = { { 0, 3000 }, { 0, 3000 } };
  setitimer (ITIMER_REAL, &it, NULL);
  clock_t end = clock () + 3 * CLOCKS_PER_SEC;
  while (clock () < end)
    access ("ul_t/t.txt", R_OK);
  memset (&it, 0, sizeof it);
  setitimer (ITIMER_REAL, &it, NULL);
  printf ("handler stats %d, with st_ino 0: %d\n", sig_n, sig_zero);
  check ("handler's stat during access () has an inode", sig_n > 0 && sig_zero == 0);
}

/* P147 */
static void t_type (void)
{
  struct stat st;
  int fd = open ("ul_t/b,ffb", O_WRONLY | O_CREAT | O_TRUNC, 0666);
  close (fd);
  check ("O_CREAT b,ffb -> RISC OS b, type FFB", ro_filetype ("ul_t.b") == 0xffb);
  check ("open b,ffb O_RDONLY (,xyz stripped)", (fd = open ("ul_t/b,ffb", O_RDONLY)) >= 0);
  close (fd);
  fd = open ("ul_t/p.html", O_WRONLY | O_CREAT | O_TRUNC, 0666);
  close (fd);
  check ("O_CREAT p.html -> MimeMap type FAF (if MimeMap loaded)",
	 ro_filetype ("ul_t.p/html") == 0xfaf);
  fd = open ("ul_t/p.html", O_WRONLY);		/* not O_CREAT: no MimeMap */
  check ("open p.html O_WRONLY existing", fd >= 0);
  close (fd);
  chmod ("ul_t/p.html", 0600);
  check ("chmod keeps filetype", ro_filetype ("ul_t.p/html") == 0xfaf);
  check ("stat p.html", stat ("ul_t/p.html", &st) == 0);
  mkdir ("ul_t/e.html", 0777);
  check ("mkdir/rmdir dotted name (exist.c)", rmdir ("ul_t/e.html") == 0);
}

/* P148 */
static void t_readdir (void)
{
  char n[64];
  mkdir ("ul_t/m", 0777);
  for (int i = 0; i < 700; i++)
    {
      sprintf (n, "ul_t/m/f%03d", i);
      close (open (n, O_WRONLY | O_CREAT, 0666));
    }
  DIR *d = opendir ("ul_t/m");
  struct dirent *e;
  int cnt = 0;
  long pos = -1;
  char at[256] = "";
  while ((e = readdir (d)) != NULL)
    {
      if (e->d_name[0] == '.')
	continue;
      if (++cnt == 400)
	{
	  pos = telldir (d);
	  e = readdir (d);
	  strcpy (at, e ? e->d_name : "");
	  cnt++;
	}
    }
  check ("readdir 700 entries", cnt == 700);
  seekdir (d, pos);
  e = readdir (d);
  check ("telldir/seekdir at 400 across the 8 KB chunk", e && strcmp (e->d_name, at) == 0);
  rewinddir (d);
  cnt = 0;
  while ((e = readdir (d)) != NULL)
    cnt += e->d_name[0] != '.';
  check ("rewinddir re-reads 700", cnt == 700);
  closedir (d);
}

/* P149 */
static void t_canon (void)
{
  struct stat a, b;
  mkfile ("ul_t/t.txt", 5);
  int fd = open ("ul_t/t.txt", O_RDONLY);
  check ("fstat st_ino == stat st_ino (canonical name right)",
	 fstat (fd, &b) == 0 && stat ("ul_t/t.txt", &a) == 0 && a.st_ino == b.st_ino);
  close (fd);
}
static void t_canonlong (void)
{
  /* Canonical names of 1022..1026 bytes: exact fit and overflow of 1 KB.  */
  char cwd[1024], p[2048];
  _swix (OS_FSControl, _INR (0, 5), 37, "@", cwd, 0, 0, sizeof cwd);
  int base = (int) strlen (cwd) + 6;	/* ".ul_t." */
  for (int want = 1020; want <= 1027; want++)
    {
      strcpy (p, "ul_t/");
      int len = base;
      while (want - len > 201)
	{
	  strcat (p, "dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd/");
	  mkdir (p, 0777);
	  len += 201;
	}
      int leaf = want - len;
      size_t l = strlen (p);
      memset (p + l, 'f', leaf);
      p[l + leaf] = 0;
      int fd = open (p, O_WRONLY | O_CREAT | O_TRUNC, 0666);
      struct stat a, b;
      char what[80];
      sprintf (what, "canonical length %d: fstat ino == stat ino", want);
      check (what, fd >= 0 && fstat (fd, &b) == 0 && stat (p, &a) == 0
	     && a.st_ino == b.st_ino);
      close (fd);
    }
}

/* P150: look at the screen */
static void t_tty (void)
{
  struct termios t;
  tcgetattr (1, &t);
  t.c_oflag |= OPOST | OXTABS;
  tcsetattr (1, TCSANOW, &t);
  write (1, "0123456789\t|<- col 16\n", 22);
  write (1, "abc\tdef\t|<- col 16\n", 19);
  write (1, "colour: \021\001RED\021\007 back\n", 24);   /* VDU 17 */
  write (1, "nul:[\0] (VDU 0 ignored)\n", 24);
  write (1, "xxxxxx\rCR overwrote\n", 20);
  char line[81];
  memset (line, 'L', 79); line[79] = '\n';
  clock_t t0 = clock ();
  for (int i = 0; i < 300; i++)
    write (1, line, 80);
  printf ("300 x 80 chars: %d cs\n", (int) (clock () - t0));
}

/* P151 */
static void t_pread (void)
{
  char b[256];
  mkfile ("ul_t/pr", 100);
  int fd = open ("ul_t/pr", O_RDONLY);
  lseek (fd, 10, SEEK_SET);
  ssize_t r = pread (fd, b, 200, 0);
  check ("pread 200 at 0 of 100 -> 100", r == 100 && b[99] == 99);
  check ("pread 30 at 50 -> 30, right bytes", pread (fd, b, 30, 50) == 30 && b[0] == 50);
  check ("pread at 100 (EOF) -> 0", pread (fd, b, 10, 100) == 0);
  check ("pread at 150 -> 0", pread (fd, b, 10, 150) == 0);
  check ("pread64 at 0xffffffff -> 0", pread64 (fd, b, 10, 0xffffffffLL) == 0);
  check ("pread64 at 2^32+1 -> 0", pread64 (fd, b, 10, 0x100000001LL) == 0);
  check ("pread nbyte 0 -> 0", pread (fd, b, 0, 5) == 0);
  errno = 0;
  check ("pread at -1 -> EINVAL", pread (fd, b, 1, -1) < 0 && errno == EINVAL);
  check ("position still 10", lseek (fd, 0, SEEK_CUR) == 10);
  check ("read continues at 10", read (fd, b, 1) == 1 && b[0] == 10);
  lseek (fd, 500, SEEK_SET);
  check ("pread with remembered pos past end", pread (fd, b, 5, 95) == 5 && b[0] == 95);
  check ("read at 500 -> 0, still 500", read (fd, b, 1) == 0 && lseek (fd, 0, SEEK_CUR) == 500);
  close (fd);
  struct stat st;
  stat ("ul_t/pr", &st);
  check ("file still 100 bytes", st.st_size == 100);
  /* O_RDONLY|O_TRUNC opens with OPENOUT: the handle is writable.  */
  fd = open ("ul_t/pr", O_RDONLY | O_TRUNC);
  r = pread (fd, b, 10, 64);
  fstat (fd, &st);
  check ("O_RDONLY|O_TRUNC: pread at 64 -> 0, file stays 0 bytes",
	 r == 0 && st.st_size == 0);
  lseek (fd, 64, SEEK_SET);
  r = read (fd, b, 10);
  fstat (fd, &st);
  check ("O_RDONLY|O_TRUNC: lseek 64 + read -> 0, file stays 0 (P122)",
	 r == 0 && st.st_size == 0);
  close (fd);
}

static void t_stdin (void)
{
  char b[32];
  off_t p0 = lseek (0, 0, SEEK_CUR);
  check ("stdin (from OS) pread 5 at 3", pread (0, b, 5, 3) == 5);
  check ("stdin pread at 1 MB -> 0", pread (0, b, 5, 1 << 20) == 0);
  check ("stdin position unchanged", lseek (0, 0, SEEK_CUR) == p0);
}

int main (int argc, char **argv)
{
  const char *m = argc > 1 ? argv[1] : "";
  mkdir ("ul_t", 0777);
#define RUN(name, all) if (!strcmp (m, #name) || (!*m && all)) t_##name ()
  RUN (poll, 1); RUN (fsopen, 1); RUN (symlink, 1); RUN (stat, 1);
  RUN (access, 1); RUN (acsig, 0); RUN (type, 1); RUN (readdir, 1);
  RUN (canon, 1); RUN (canonlong, 0); RUN (tty, 0); RUN (pread, 1);
  RUN (stdin, 0);
  puts (bad ? "rc2iotest: FAILED" : "rc2iotest: all ok");
  return bad;
}
