/* poll ()
 * Copyright (c) 2000-2008 UnixLib Developers
 * Copyright (c) 2026 Andrew Youll.
 */

#include <string.h>
#include <stddef.h>
#include <sys/poll.h>
#include <sys/time.h>
#include <sys/select.h>

#include <pthread.h>
#include <internal/unix.h>
#include <internal/fd.h>

/* Poll the file descriptors described by the NFDS structures starting at
   FDS.  If TIMEOUT is nonzero and not -1, allow TIMEOUT milliseconds for
   an event to occur; if TIMEOUT is -1, block until an event occurs.
   Returns the number of file descriptors with events, zero if timed out,
   or -1 for errors.  */

/* 2026 (P143): as POSIX has it.  It used to:
   - leave revents as they were when nothing was ready (or on an error);
   - count an fd ready both to read and to write twice (select's count);
   - fail as a whole (EBADF) for one bad fd, where POSIX reports POLLNVAL
     for that entry; and write past the fd_sets for fd >= FD_SETSIZE;
   - take a negative timeout other than -1 as a negative time.
   POLLHUP and POLLERR still aren't reported: select doesn't tell.  */
int
poll (struct pollfd *fds, nfds_t nfds, int timeout)
{
  struct timeval tv;
  fd_set rset, wset, xset;
  struct pollfd *f;
  int ready, invalid = 0;
  int maxfd = -1;

  PTHREAD_SAFE_CANCELLATION

  FD_ZERO (&rset);
  FD_ZERO (&wset);
  FD_ZERO (&xset);

  for (f = fds; f < &fds[nfds]; ++f)
    {
      f->revents = 0;
      if (f->fd < 0)
	continue;
      if (f->fd >= FD_SETSIZE || BADF (f->fd))
	{
	  f->revents = POLLNVAL;
	  invalid++;
	  continue;
	}
      if (f->events & POLLIN)
	FD_SET (f->fd, &rset);
      if (f->events & POLLOUT)
	FD_SET (f->fd, &wset);
      if (f->events & POLLPRI)
	FD_SET (f->fd, &xset);
      if (f->fd > maxfd && (f->events & (POLLIN | POLLOUT | POLLPRI)))
	maxfd = f->fd;
    }

  /* An invalid entry is an event: don't wait.  */
  if (invalid)
    timeout = 0;
  if (timeout >= 0)
    {
      tv.tv_sec = timeout / 1000;
      tv.tv_usec = (timeout % 1000) * 1000;
    }

  ready = select (maxfd + 1, &rset, &wset, &xset, timeout < 0 ? NULL : &tv);
  if (ready < 0)
    return -1;

  ready = invalid;
  for (f = fds; f < &fds[nfds]; ++f)
    {
      if (f->fd < 0 || f->revents == POLLNVAL)
	continue;
      /* Only what this entry asked for (two entries may share an fd).  */
      if ((f->events & POLLIN) && FD_ISSET (f->fd, &rset))
	f->revents |= POLLIN;
      if ((f->events & POLLOUT) && FD_ISSET (f->fd, &wset))
	f->revents |= POLLOUT;
      if ((f->events & POLLPRI) && FD_ISSET (f->fd, &xset))
	f->revents |= POLLPRI;
      if (f->revents)
	ready++;
    }
  return ready;
}
