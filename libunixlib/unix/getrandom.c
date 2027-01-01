/* getrandom ()
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P68): as glibc and Linux: LENGTH random bytes from the
   CryptRandom module, as /dev/urandom gives (unix/dev.c), loading it if
   need be.  GRND_RANDOM and GRND_NONBLOCK make no difference
   (CryptRandom doesn't block); GRND_INSECURE likewise.  ENOSYS if the
   module can't be had.  A file of its own (and getentropy has another),
   so a program with its own copy of one still links.  */

#include <errno.h>
#include <internal/riscos-address.h>
#include <limits.h>
#include <swis.h>
#include <sys/random.h>

#include <internal/os.h>
#include <internal/unix.h>

extern int __ul_cryptrandom (void *buf, size_t length);

/* Shared with getentropy: 0, or -1 with errno set.  */
int
__ul_cryptrandom (void *buf, size_t length)
{
  static volatile int ready;
  int regs[10];
  const _kernel_oserror *err;

  if (!ready)
    {
      if (__os_swi (CryptRandom_Stir, regs))
	{
	  if ((err = SWI_OS_CLI ("RMEnsure CryptRandom 0.12 RMLoad System:Modules.CryptRand")) != NULL)
	    return __ul_seterr (err, ENOSYS);
	  if ((err = __os_swi (CryptRandom_Stir, regs)) != NULL)
	    return __ul_seterr (err, ENOSYS);
	}
      ready = 1;
    }

  /* In pieces, so a length too big for an int is no trouble.  */
  unsigned char *p = buf;
  while (length > 0)
    {
      size_t n = length > 65536 ? 65536 : length;
      regs[0] = __RA (p);
      regs[1] = (int) n;
      if ((err = __os_swi (CryptRandom_Block, regs)) != NULL)
	return __ul_seterr (err, EIO);
      p += n;
      length -= n;
    }
  return 0;
}

ssize_t
getrandom (void *buf, size_t length, unsigned int flags)
{
  if (flags & ~(GRND_NONBLOCK | GRND_RANDOM | GRND_INSECURE))
    return __set_errno (EINVAL);
  if ((flags & (GRND_RANDOM | GRND_INSECURE)) == (GRND_RANDOM | GRND_INSECURE))
    return __set_errno (EINVAL);
  if (length > SSIZE_MAX)
    length = SSIZE_MAX;
  if (__ul_cryptrandom (buf, length) != 0)
    return -1;
  return (ssize_t) length;
}
