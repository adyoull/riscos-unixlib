/* Copyright (c) 2026 Andrew Youll.  */
/* P67: on EABI mprotect and madvise are real (sys/mman-armeabi.c), so
   <unixlib/stubs.h> mustn't call them stubs; link still is one.  */
#include <unistd.h>
#if defined __stub_mprotect || defined __stub_madvise
#error "mprotect or madvise marked as a stub"
#endif
#ifndef __stub_link
#error "link not marked as a stub"
#endif
int p67;
