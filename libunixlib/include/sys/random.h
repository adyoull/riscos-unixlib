/*
 * sys/random.h - getrandom and getentropy, as glibc's
 * Copyright (c) 2026 UnixLib Developers
 * Copyright (c) 2026 Andrew Youll.
 *
 * 2026 (P68): random bytes from the CryptRandom module (loaded if need
 * be), as /dev/urandom gives.
 */

#ifndef __SYS_RANDOM_H
#define __SYS_RANDOM_H 1

#ifndef __UNIXLIB_FEATURES_H
#include <features.h>
#endif

#define __need_size_t
#include <stddef.h>

#include <unixlib/types.h>

#ifndef __ssize_t_defined
typedef __ssize_t ssize_t;
# define __ssize_t_defined
#endif

/* Flags for getrandom.  CryptRandom doesn't block, so they change
   nothing; GRND_RANDOM and GRND_INSECURE together are EINVAL.  */
#define GRND_NONBLOCK 0x01
#define GRND_RANDOM 0x02
#define GRND_INSECURE 0x04

__BEGIN_DECLS

/* LENGTH random bytes into BUFFER.  Returns LENGTH (at most SSIZE_MAX),
   or -1 with errno set (ENOSYS: no CryptRandom module).  */
extern ssize_t getrandom (void *__buffer, size_t __length,
			  unsigned int __flags) __wur;

/* LENGTH (at most 256; more gives EIO) random bytes into BUFFER.
   Returns 0, or -1 with errno set.  */
extern int getentropy (void *__buffer, size_t __length) __wur;

__END_DECLS

#endif
