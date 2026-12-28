/* Copyright (c) 2026 Andrew Youll.  */
/* P65/P68: a program with its own copy of one of the new functions
   (gnulib's __fpending and mkostemp, built where they were missing) still
   links while using its neighbours from the library.  */
#define _GNU_SOURCE 1
#include <stdio.h>
#include <stdio_ext.h>
#include <stdlib.h>

size_t __fpending (FILE *f) { (void) f; return 0; }
int mkostemp (char *t, int fl) { (void) t; (void) fl; return -1; }

int
main (void)
{
  char t[] = "/tmp/xXXXXXX";
  return __freading (stdin) + __fwriting (stdout) + mkstemp (t);
}
