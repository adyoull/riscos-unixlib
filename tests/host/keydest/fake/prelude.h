/* Copyright (c) 2026 Andrew Youll.  */
/* Host test shim, included first: the host's own pthread types get other
   names, so fake/pthread.h can define UnixLib's.  */
#define pthread_t host_pthread_t
#define pthread_key_t host_pthread_key_t
#include <sys/types.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#undef pthread_t
#undef pthread_key_t
