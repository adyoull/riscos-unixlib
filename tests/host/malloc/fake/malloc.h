/*
 * Copyright (c) 2000-2006 UnixLib Developers
 * Copyright (c) 2026 Andrew Youll.
 */

#ifndef __MALLOC_H
#define __MALLOC_H 1
#ifndef __STDLIB_H
#include <stdlib.h>
#endif

__BEGIN_DECLS

/* 2026 (P52): SVID/glibc mallinfo.  The heap (arena) is what malloc has
   taken with sbrk; hblks/hblkhd are its mapped blocks (P37's areas).  */
struct mallinfo
{
  int arena;    /* non-mmapped space allocated from system */
  int ordblks;  /* number of free chunks */
  int smblks;   /* number of fastbin blocks */
  int hblks;    /* number of mmapped regions */
  int hblkhd;   /* space in mmapped regions */
  int usmblks;  /* maximum total allocated space */
  int fsmblks;  /* space available in freed fastbin blocks */
  int uordblks; /* total allocated space */
  int fordblks; /* total free space */
  int keepcost; /* top-most, releasable (via malloc_trim) space */
};

extern struct mallinfo mallinfo (void) __THROW;
/* A summary of the heap on stderr.  */
extern void malloc_stats (void) __THROW;

extern void *malloc_unlocked (void *state, size_t bytes);
extern void free_unlocked (void *state, void * mem);
extern void *realloc_unlocked (void *state, void *ptr, size_t bytes);
extern void *malloc_trim_unlocked (void *state, size_t pad);

/* Initialisation of malloc.  */
extern void __ul_malloc_init (void);

__END_DECLS

#endif
