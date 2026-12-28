/* Copyright (c) 2026 Andrew Youll.  */
/* P13: with the new <errno.h>, errno is a call to __errno_location.  */
#include <errno.h>
int use (void) { errno = EINVAL; return errno; }
