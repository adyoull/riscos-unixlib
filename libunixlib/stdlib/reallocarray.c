/* reallocarray ()
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P68): as glibc 2.26 and the BSDs (and POSIX 2024): realloc of
   NMEMB * SIZE bytes, failing with ENOMEM if that overflows.  */

#include <errno.h>
#include <stdlib.h>

void *
reallocarray (void *ptr, size_t nmemb, size_t size)
{
  size_t bytes;

  if (__builtin_mul_overflow (nmemb, size, &bytes))
    {
      errno = ENOMEM;
      return NULL;
    }
  return realloc (ptr, bytes);
}
