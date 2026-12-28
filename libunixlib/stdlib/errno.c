/* Definition of the symbol 'errno'.
   Copyright (c) 2005-2010 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <errno.h>

#undef errno

#if !__UNIXLIB_ERRNO_THREADED
/* The program's errno for every thread on the core it starts on: the
   thread switcher saves it in the thread's thread_errno when it switches
   the thread out, and puts it back when it switches the thread in.
   Programs built with headers before 5.0.3.13 read and write it
   directly.  2026 (P13): alone in this file, so a program that defines
   its own 'int errno' still links statically (the library's
   __errno_location, in errno_location.c, then returns the program's).  */
int errno;
#endif
