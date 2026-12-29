/* Copyright (c) 2026 Andrew Youll.  See run.sh.  */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#define DEV_SOCKET 3
struct dev { int type; void *handle; };
struct __unixlib_fd { struct dev *devicehandle; };
static struct dev devs[1024];
static struct __unixlib_fd fds[1024];
#define getfd(n) (&fds[n])
static fd_set __socket_fd_set __attribute__ ((unused));	/* (the old ones) */
#pragma GCC diagnostic ignored "-Wpointer-to-int-cast"
#include "part.c"

int
main (void)
{
  int bad = 0, cases = 0;
  srand (1);
  for (int nfds = 0; nfds <= 256; nfds++)
    for (int round = 0; round < 40; round++, cases++)
      {
	/* Some fds are sockets (another number underneath), some aren't, some
	   are closed; the caller's sets have rubbish from NFDS on.  */
	fd_set in, sock, ready, out;
	int max = 0;
	FD_ZERO (&__socket_fd_set); FD_ZERO (&in); FD_ZERO (&ready);
	for (int i = 0; i < 256; i++)
	  {
	    devs[i].type = rand () % 3 ? DEV_SOCKET : 1;
	    devs[i].handle = (void *) (long) (255 - i);
	    fds[i].devicehandle = rand () % 8 ? &devs[i] : NULL;
	    if (fds[i].devicehandle && devs[i].type == DEV_SOCKET)
	      FD_SET (i, &__socket_fd_set);
	    if (rand () % 2) FD_SET (i, &in);
	    if (rand () % 4 == 0) FD_SET (i, &ready);
	  }
	__convert_fd_set (nfds, &in, &sock, &max);
	int wantmax = 0;
	for (int i = 0; i < 256; i++)
	  {
	    int want = i < nfds && FD_ISSET (i, &in) && fds[i].devicehandle
		       && devs[i].type == DEV_SOCKET;
	    if (want && wantmax < 256 - i) wantmax = 256 - i;
	    if (!!FD_ISSET (255 - i, &sock) != want && bad++ < 5)
	      printf ("nfds %d: fd %d asked for wrongly\n", nfds, i);
	  }
	if (max != wantmax && bad++ < 5)
	  printf ("nfds %d: highest %d, not %d\n", nfds, max, wantmax);
	out = in;
	__return_fd_set (nfds, &out, &ready);
	for (int i = 0; i < 256; i++)
	  {
	    int want = FD_ISSET (i, &in)
		       && (i >= nfds || !fds[i].devicehandle
			   || devs[i].type != DEV_SOCKET
			   || FD_ISSET (255 - i, &ready));
	    if (!!FD_ISSET (i, &out) != !!want && bad++ < 5)
	      printf ("nfds %d: fd %d given as %d\n", nfds, i, !!FD_ISSET (i, &out));
	  }
      }
  printf ("selectset: %d cases, %d wrong\n", cases, bad);
  return bad != 0;
}
