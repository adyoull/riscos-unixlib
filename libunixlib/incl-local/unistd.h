/* Internal UnixLib unistd.h
 * Copyright (c) 2000-2008 UnixLib Developers
 * Copyright (c) 2026 Andrew Youll.
 */

#ifndef __UNISTD_H
#include_next <unistd.h>
#endif

#if !defined(__INTERNAL_UNISTD_H) && defined(__UNISTD_H)
#define __INTERNAL_UNISTD_H

__BEGIN_DECLS

/* Removes the suffix swap directory if it is empty.
   The filename passed to it is corrupted. */
extern void __unlinksuffix (char *__file);

extern void *__internal_sbrk (int __incr);
/* 2026: number of extra heap dynamic areas made (sys/brk.c).  */
extern int __heap_areas_made;
/* 2026: set while __internal_sbrk may start a new heap area.  */
extern int __heap_new_area_ok;
/* 2026: remove them at exit (called by __dynamic_area_exit).  */
extern void __dynamic_area_extra_exit (void);
/* 2026: will __internal_sbrk (INCR) start a new heap area?  */
extern int __heap_needs_new_area (int __incr);
/* 2026 (P37): large malloc blocks in dynamic areas of their own
   (sys/brk.c).  The threshold in bytes (0: off), map ((void *) -1 if it
   can't), unmap (0 or -1), resize in place ((void *) -1 if it can't),
   and the number of such blocks now.  */
extern unsigned int __heap_big_threshold (void);
extern void *__heap_big_map (unsigned int __size);
extern int __heap_big_unmap (void *__addr);
extern void *__heap_big_remap (void *__addr, unsigned int __new_size);
extern int __heap_big_blocks;

__END_DECLS

#endif
