/* Copyright (c) 2026 Andrew Youll.  */
/* Included before <string.h> in tests that build UnixLib's string functions
   under other names (-Dmemchr=old_memchr).  With _GNU_SOURCE, glibc 2.43 and
   later (Ubuntu 26.04) make memchr, strchr and others C23's type-generic
   macros, which replace those names.  UnixLib has no such macros.  */
#include <features.h>
#undef __GLIBC_USE_ISOC23
#define __GLIBC_USE_ISOC23 0
