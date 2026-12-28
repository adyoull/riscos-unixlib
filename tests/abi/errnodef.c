/* Copyright (c) 2026 Andrew Youll.  */
/* P13: a program that defines errno itself (old K&R style) still links
   statically, and the library's errno settings land in it.  */
#include <fcntl.h>
int errno;
int main (void) { open ("/no/such/file", 0); return errno; }
