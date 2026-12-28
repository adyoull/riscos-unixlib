/* getlogin_r ()
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P68): POSIX: getlogin () into the caller's buffer.  Returns 0, or
   an error number (ERANGE if NAME is too small; ENXIO if there is no
   such user).  */

#include <errno.h>
#include <pwd.h>
#include <string.h>
#include <unistd.h>

#include <pthread.h>
#include <internal/unix.h>

int
getlogin_r (char *name, size_t size)
{
  char buf[256 /* NSS_BUFLEN_PASSWD */];
  struct passwd pwent;
  struct passwd *pwptr;

  PTHREAD_UNSAFE_CANCELLATION

  int err = getpwuid_r (geteuid (), &pwent, buf, sizeof (buf), &pwptr);
  if (err != 0)
    return err;
  if (pwptr == NULL)
    return ENXIO;
  size_t len = strlen (pwptr->pw_name);
  if (len >= size)
    return ERANGE;
  memcpy (name, pwptr->pw_name, len + 1);
  return 0;
}
