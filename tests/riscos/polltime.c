/* Copyright (c) 2026 Andrew Youll.  */
/* polltime: poll () and select () on a thread on a worker core (MWC) keep
   time, and a write to an eventfd or a pipe by another thread ends the wait
   at once (P179; found, fixed and first tested by Strada: a 10 ms wait took
   20 to 30, and a write was seen up to 10 ms late).
     - 1 and 11 ms with nothing ready: never early, how late;
     - an eventfd's write, a pipe's write: how late they are seen;
     - three threads waiting for one eventfd: all see it;
     - a wait for one eventfd while another is written to without a pause,
       with a socket in the set too: still keeps time, and the socket isn't
       asked about at every write (that is a SWI on core 0 each time);
     - select's time left.
   Without MWC everything is on this core: the times are only printed.
   "polltime 0" runs it on this core with MWC as well.  */
#include <poll.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <netinet/in.h>
#include <sys/eventfd.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include "onlinux.h"

extern int __ul_mwc_aux_self (void);
extern int pthread_attr_setmwc_np (pthread_attr_t *, int);

static int efd, storm_fd, pfd[2], sock = -1;
static pthread_attr_t aux_attr;
static volatile int64_t written;
static volatile int stage, storm_stop, seen_by;
static volatile unsigned int storms;
static int aux, bad;
static double slow = 1;		/* the limits, times this */

static int64_t
us (void)
{
  struct timespec t;
  clock_gettime (CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1000000ll + t.tv_nsec / 1000;
}

#define CHECK(c, ...) \
  do { if (!(c)) { bad++; printf ("WRONG: " __VA_ARGS__); putchar ('\n'); } } while (0)

/* N waits of MS with nothing ready.  */
static void
waits (const char *what, struct pollfd *p, int nfds, int ms, int n, double limit)
{
  double total = 0, worst = 0;
  int early = 0, ready = 0;
  for (int i = 0; i < n; i++)
    {
      int64_t t = us ();
      ready += poll (p, nfds, ms) != 0;
      double took = (us () - t) / 1000.0;
      early += took < ms - 0.01;
      total += took;
      if (took > worst)
	worst = took;
    }
  printf ("%s %d ms: %.2f on average, %.2f at worst\n", what, ms, total / n,
	  worst);
  CHECK (ready == 0 && early == 0, "%d ready, %d early", ready, early);
  CHECK (!aux || total / n < ms + limit * slow, "too late");
}

/* 100 writes, seen how long after?  The main thread writes in STAGE.  */
static void
writes (const char *what, int fd, int size)
{
  double total = 0, worst = 0;
  struct pollfd p = { fd, POLLIN, 0 };
  char b[8];
  for (int i = 0; i < 100; i++)
    {
      int n = poll (&p, 1, 5000);
      if (n != 1)
	{
	  /* (Once is enough: the rest would be out of step.)  */
	  CHECK (0, "%s: write %d not seen in 5 s (%d, revents %x)", what, i,
		 n, p.revents);
	  printf ("FAIL\n");
	  _exit (1);
	}
      double late = (us () - written) / 1000.0;
      CHECK (read (fd, b, size) == size, "%s: read", what);
      total += late;
      if (late > worst)
	worst = late;
      stage++;
    }
  printf ("%s's write seen after %.2f ms on average, %.2f at worst\n", what,
	  total / 100, worst);
  CHECK (!aux || total / 100 < 2 * slow, "too late");
}

static void *
stormer (void *arg)
{
  (void) arg;
  eventfd_t v;
  while (!storm_stop)
    {
      eventfd_write (storm_fd, 1);
      if ((++storms & 1023) == 0)
	{
	  eventfd_read (storm_fd, &v);
	  sched_yield ();
	}
    }
  return NULL;
}

static void *
waiter (void *arg)
{
  (void) arg;
  aux = __ul_mwc_aux_self () != 0;
  printf ("polltime: on a worker core: %s\n", aux ? "yes" : "no");
  struct pollfd p[2] = { { efd, POLLIN, 0 }, { sock, POLLIN, 0 } };
  waits ("poll for", p, 1, 1, 100, 2);
  waits ("poll for", p, 1, 11, 100, 2);
  stage = 1;
  writes ("an eventfd", efd, 8);
  writes ("a pipe", pfd[0], 1);

  /* The time left.  */
  struct timeval tv = { 0, 100000 };
  fd_set r;
  FD_ZERO (&r);
  FD_SET (efd, &r);
  usleep (5000);
  eventfd_write (efd, 1);
  int n = select (efd + 1, &r, NULL, NULL, &tv);
  eventfd_t v;
  eventfd_read (efd, &v);
  CHECK (n == 1 && FD_ISSET (efd, &r), "select: %d", n);
  CHECK (tv.tv_sec == 0 && tv.tv_usec > 50000 && tv.tv_usec <= 100000,
	 "select: %ld.%06ld s left", (long) tv.tv_sec, (long) tv.tv_usec);

  /* Another eventfd written to without a pause.  */
  pthread_t s;
  pthread_create (&s, &aux_attr, stormer, NULL);
  waits ("beside another eventfd's writes, with a socket: poll for", p,
	 sock >= 0 ? 2 : 1, 11, 50, 4);
  storm_stop = 1;
  pthread_join (s, NULL);
  printf ("(%u writes meanwhile)\n", storms);
  return NULL;
}

static void *
one_of_three (void *arg)
{
  struct pollfd p = { efd, POLLIN, 0 };
  (void) arg;
  __atomic_fetch_add (&stage, 1, __ATOMIC_SEQ_CST);
  int n = poll (&p, 1, 3000);
  double late = (us () - written) / 1000.0;
  CHECK (n == 1, "one of three waiters: not seen in 3 s");
  CHECK (!aux || late < 10 * slow, "one of three waiters: %.2f ms late", late);
  __atomic_fetch_add (&seen_by, 1, __ATOMIC_SEQ_CST);
  return NULL;
}

int
main (int argc, char **argv)
{
  pthread_t t, w[3];
  setvbuf (stdout, NULL, _IONBF, 0);
  /* (An emulated machine, usually.  The fault this is for made the averages
     about 10 ms late, so it would still be seen.)  */
  if (on_linux ())
    slow = 2.25;
  efd = eventfd (0, EFD_NONBLOCK);
  storm_fd = eventfd (0, EFD_NONBLOCK);
  if (efd < 0 || storm_fd < 0 || pipe (pfd) != 0)
    {
      printf ("no eventfd or pipe\nFAIL\n");
      return 1;
    }
  struct sockaddr_in a = { 0 };
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
  sock = socket (AF_INET, SOCK_DGRAM, 0);
  if (sock >= 0 && bind (sock, (struct sockaddr *) &a, sizeof a) != 0)
    {
      close (sock);
      sock = -1;
    }
  pthread_attr_init (&aux_attr);
  pthread_attr_setmwc_np (&aux_attr, argc > 1 ? atoi (argv[1]) : 1);
  if (pthread_create (&t, &aux_attr, waiter, NULL))
    return 1;
  while (!stage)
    usleep (20000);
  for (int i = 0; i < 200; i++)
    {
      usleep (13000 + i * 37);
      written = us ();
      if (i < 100)
	bad += eventfd_write (efd, 1) != 0;
      else if (write (pfd[1], "x", 1) != 1)
	bad++;
      while (stage <= i + 1)
	usleep (1000);
    }
  pthread_join (t, NULL);

  for (int k = 0; k < 20; k++)
    {
      eventfd_t v;
      stage = 0;
      for (int i = 0; i < 3; i++)
	if (pthread_create (&w[i], &aux_attr, one_of_three, NULL) != 0)
	  {
	    printf ("WRONG: round %d: pthread_create failed\nFAIL\n", k);
	    return 1;
	  }
      while (stage < 3)
	usleep (1000);
      usleep (7000);
      written = us ();
      eventfd_write (efd, 1);
      for (int i = 0; i < 3; i++)
	pthread_join (w[i], NULL);
      eventfd_read (efd, &v);
    }
  CHECK (seen_by == 60, "three waiters: seen %d times, not 60", seen_by);
  printf ("three waiters, 20 times: seen by %d\npolltime: %s\n", seen_by,
	  bad ? "FAIL" : "PASS");
  return bad != 0;
}
