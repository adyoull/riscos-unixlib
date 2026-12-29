/* Copyright (c) 2026 Andrew Youll.  */
/* selecttest: select and poll with more than 32 descriptors (P192, from
   Strada: idle sockets were given as ready), on duplicated sockets, and after
   a vfork child has closed its sockets (P193).  Needs the Internet module
   (loopback).  With MWC loaded, the first part also on another core.
   selecttest N: that part only (1 to 4).  Must print PASS.  */
#define _GNU_SOURCE
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define PAIRS 30
static int bad, fd[PAIRS][2];

static void
ok (int cond, const char *what)
{
  printf ("%-60s %s\n", what, cond ? "ok" : "WRONG");
  fflush (stdout);
  if (!cond)
    bad = 1;
}

static double
now (void)
{
  struct timespec t;
  clock_gettime (CLOCK_MONOTONIC, &t);
  return t.tv_sec + t.tv_nsec / 1e9;
}

/* Which of the first ends of the first PAIRS pairs are readable, as select and
   as poll say?  Both must say WANT (a pair, or -1 for none), and no other.  */
static int
only (int pairs, int want, int ms)
{
  fd_set r;
  struct timeval tv = { ms / 1000, ms % 1000 * 1000 };
  int top = 0, good = 1;
  FD_ZERO (&r);
  for (int i = 0; i < pairs; i++)
    {
      FD_SET (fd[i][0], &r);
      if (fd[i][0] > top)
	top = fd[i][0];
    }
  int n = select (top + 1, &r, NULL, NULL, &tv);
  if (n != (want >= 0))
    good = 0;
  for (int i = 0; i < pairs; i++)
    if (!!FD_ISSET (fd[i][0], &r) != (i == want))
      good = 0;

  struct pollfd p[pairs];
  for (int i = 0; i < pairs; i++)
    p[i] = (struct pollfd) { fd[i][0], POLLIN, 0 };
  n = poll (p, pairs, ms);
  if (n != (want >= 0))
    good = 0;
  for (int i = 0; i < pairs; i++)
    if (p[i].revents != (i == want ? POLLIN : 0))
      good = 0;
  return good;
}

static void *
many (void *where)
{
  char what[80], c;
  double t = now ();
  int good = only (PAIRS, -1, 200);
  t = now () - t;
  snprintf (what, sizeof what, "%s: none ready, and it waits (%.2f s)",
	    (char *) where, t);
  ok (good && t > 0.35, what);
  /* Every number of sockets: the old code was wrong by how far the highest
     descriptor is past a multiple of 32.  */
  good = 0;
  for (int i = 0; i < PAIRS; i++)
    {
      int fine = write (fd[i][1], "x", 1) == 1;
      for (int pairs = i + 1; pairs <= PAIRS; pairs++)
	good += only (pairs, i, 1000);
      if (read (fd[i][0], &c, 1) != 1 || !fine)
	good = -100000;
    }
  snprintf (what, sizeof what, "%s: only the ready one is given, %d of %d",
	    (char *) where, good, PAIRS * (PAIRS + 1) / 2);
  good = good == PAIRS * (PAIRS + 1) / 2;
  ok (good, what);
  return NULL;
}

static int
readable (int f, int ms)
{
  struct pollfd p = { f, POLLIN, 0 };
  return poll (&p, 1, ms) == 1 && p.revents == POLLIN;
}

int
main (int argc, char **argv)
{
  int part = argc > 1 ? atoi (argv[1]) : 0;
  char c;
  setvbuf (stdout, NULL, _IOLBF, 0);
  for (int i = 0; i < PAIRS; i++)
    if (socketpair (AF_INET, SOCK_STREAM, 0, fd[i]) != 0)
      {
	printf ("no socketpair %d: errno %d %s\nFAIL\n", i, errno,
		strerror (errno));
	return 1;
      }
  printf ("%d sockets, descriptors up to %d\n", 2 * PAIRS, fd[PAIRS - 1][1]);

  if (part == 0 || part == 1)
    many ("main thread");
  if (part == 0 || part == 2)
    {
      pthread_attr_t a;
      pthread_t t;
      int cores = pthread_mwc_workers_np ();
      pthread_attr_init (&a);
      if (cores)
	pthread_attr_setmwc_np (&a, 1);
      ok (pthread_create (&t, &a, many, cores ? "another core" : "a thread") == 0
	  && pthread_join (t, NULL) == 0, "a thread for it");
    }
  if (part == 0 || part == 3)
    {
      int d = dup (fd[0][0]);
      ok (d > 0 && !readable (d, 50), "a duplicated socket: not ready");
      ok (write (fd[0][1], "y", 1) == 1 && readable (d, 1000)
	  && readable (fd[0][0], 1000), "written to: ready, as is the first");
      ok (read (d, &c, 1) == 1 && c == 'y' && !readable (d, 50),
	  "read: not ready");
      close (d);
      ok (dup2 (fd[0][0], 200) == 200 && write (fd[0][1], "z", 1) == 1
	  && readable (200, 1000) && read (200, &c, 1) == 1 && c == 'z',
	  "dup2 to 200: ready when written to");
      close (200);
    }
  if (part == 0 || part == 4)
    {
      int st;
      pid_t pid = vfork ();
      if (pid == 0)
	{
	  for (int i = 0; i < PAIRS; i++)
	    close (fd[i][0]), close (fd[i][1]);
	  _exit (3);
	}
      ok (pid > 0 && waitpid (pid, &st, 0) == pid && WIFEXITED (st)
	  && WEXITSTATUS (st) == 3, "a vfork child closes its sockets");
      ok (write (fd[1][1], "w", 1) == 1 && readable (fd[1][0], 1000)
	  && read (fd[1][0], &c, 1) == 1, "the parent still sees its own ready");
      ok (only (PAIRS, -1, 50), "and none when none is");
    }
  puts (bad ? "FAIL" : "PASS");
  return bad;
}
