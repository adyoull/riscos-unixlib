/* Copyright (c) 2026 Andrew Youll.  */
/* Host test fake for stdlib/alloc.c.  */
#ifndef FAKE_UNIX_H
#define FAKE_UNIX_H
#include <stddef.h>
struct ul_global { void *malloc_state; int pthread_system_running; int dynamic_num; unsigned int pagesize; };
extern struct ul_global __ul_global;
extern void *__internal_sbrk (int);
extern int __heap_new_area_ok, __heap_areas_made;
extern int __heap_needs_new_area (int);
extern unsigned int __heap_big_threshold (void);
extern void *__heap_big_map (unsigned int);
extern int __heap_big_unmap (void *);
extern void *__heap_big_remap (void *, unsigned int);
extern int __heap_big_blocks;
void __pthread_enable_ints (void);
void __pthread_disable_ints (void);
#define weak_alias(a,b)
#define attribute_hidden
#endif
