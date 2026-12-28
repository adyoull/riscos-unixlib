/* Copyright (c) 2026 Andrew Youll.  */
/* Linked by neonscan_test.py: it calls memchr and memcmp directly and
   reads __ul_neon_state, so this only makes the linker keep them.  */
#include <string.h>

extern int __ul_neon_state;
void *volatile keep[] = { memchr, memcmp, &__ul_neon_state };

void
t_main (void)
{
}
