/* Copyright (c) 2026 Andrew Youll.  */
/* H4: long double maths declared, wchar_t limits from the compiler,
   fileno.  Compiled as C (here) and as C++ (h4.cc).  */
#include <math.h>
#include <stdint.h>
#include <wchar.h>
#include <stdio.h>

#if WCHAR_MIN != 0 || WCHAR_MAX != 0xffffffffu
# error "WCHAR_MIN/WCHAR_MAX don't match GCC's unsigned wchar_t"
#endif

long double h4_l (long double x)
{
  return fabsl (x) + sqrtl (x) + sinl (x) + powl (x, 2.0L) + HUGE_VALL * 0;
}

int h4_fileno (FILE *f)
{
  return fileno (f);
}
