/* Copyright (c) 2026 Andrew Youll.  */
/* Like gnulib's <pthread.h> wrapper: the system header is included once,
   inside the wrapper's own guard (tests/abi/check.sh, P64).  */
#pragma GCC system_header
#ifndef _GL_TEST_PTHREAD_H
#define _GL_TEST_PTHREAD_H
#include_next <pthread.h>
#endif
