/* getentropy ()
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P68): as glibc, OpenBSD and POSIX 2024: up to 256 random bytes
   from the CryptRandom module (unix/getrandom.c).  More than 256: EIO,
   as glibc.  */

#include <errno.h>
#include <unistd.h>
#include <sys/random.h>

#include <internal/unix.h>

extern int __ul_cryptrandom (void *buf, size_t length);

int
getentropy (void *buf, size_t length)
{
  if (length > 256)
    return __set_errno (EIO);
  return __ul_cryptrandom (buf, length);
}
