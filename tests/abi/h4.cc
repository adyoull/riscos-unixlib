/* Copyright (c) 2026 Andrew Youll.  */
/* H4 in C++: <math.h>'s long double functions, ::fileno (not a macro
   in C++), and integer_traits-style constants of wchar_t (Boost).  */
#include "h4.c"

template <typename T, T lo, T hi> struct traits { static const T min = lo, max = hi; };
template struct traits<wchar_t, WCHAR_MIN, WCHAR_MAX>;

int h4_cxx (FILE *f) { return ::fileno (f); }
