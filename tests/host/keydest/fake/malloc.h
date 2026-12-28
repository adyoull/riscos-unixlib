/* Copyright (c) 2026 Andrew Youll.  */
/* Host test shim: UnixLib's malloc_unlocked/free_unlocked.  */
#include <stdlib.h>
extern void *malloc_unlocked (void *state, size_t n);
extern void free_unlocked (void *state, void *p);
