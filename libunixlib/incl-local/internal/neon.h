/* 2026 (C11): NEON loops for long blocks, used only when the processor
   has NEON.  Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#ifndef __INTERNAL_NEON_H
#define __INTERNAL_NEON_H

#include <stddef.h>

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
/* string/neon.c */
extern int __ul_neon_state;
extern int __ul_neon_check (void);

static inline int
__ul_neon (void)
{
  int s = __ul_neon_state;
  return s > 0 ? 1 : s < 0 ? 0 : __ul_neon_check ();
}

/* string/_neonscan-v7l.s */
extern const void *__ul_neon_memchr32 (const void *, int, size_t);
extern const void *__ul_neon_memcmp16 (const void *, const void *, size_t);
#endif

#endif
