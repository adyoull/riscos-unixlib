/* 2026 (P70): the *at functions' paths (unix/atpath.c).
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#ifndef __INTERNAL_AT_H
#define __INTERNAL_AT_H

#include <stddef.h>
#include <limits.h>

/* PATH, or DIRFD's directory and PATH joined in BUF (SIZE bytes); NULL
   with errno set (EBADF, ENOTDIR, ENOENT for "", ENAMETOOLONG).  */
extern const char *__ul_at_path (int __dirfd, const char *__path,
				 char *__buf, size_t __size);

#define AT_BUF PATH_MAX

#endif
