#!/bin/sh -e
# Copyright (c) 2026 Andrew Youll.
# Host test for P164 and P166 (lrint and rint's family) and P165 (vasprintf): the library's
# source, renamed, under tests/riscos/cvttest.c.  -m32 isn't needed: a long
# is only wider, and x86 and ARM both turn the old shift by 1043 into 19.
cd "$(dirname "$0")"
L=../../../libunixlib
mkdir -p out
cat > out/math_private.h <<'EOF2'
#include <stdint.h>
#include <string.h>
#define u_int32_t uint32_t
#define EXTRACT_WORDS(h,l,d) do { uint64_t w_; double d_ = (d); \
  memcpy (&w_, &d_, 8); (h) = w_ >> 32; (l) = (uint32_t) w_; } while (0)
#define GET_HIGH_WORD(h,d) do { uint32_t l_; EXTRACT_WORDS (h, l_, d); (void) l_; } while (0)
#define SET_HIGH_WORD(d,h) do { uint64_t w_; memcpy (&w_, &(d), 8); \
  w_ = (w_ & 0xffffffffu) | (uint64_t) (uint32_t) (h) << 32; memcpy (&(d), &w_, 8); } while (0)
#define INSERT_WORDS(d,h,l) do { uint64_t w_ = (uint64_t) (uint32_t) (h) << 32 | (uint32_t) (l); \
  memcpy (&(d), &w_, 8); } while (0)
#define SET_FLOAT_WORD(f,i) do { uint32_t w_ = (i); memcpy (&(f), &w_, 4); } while (0)
#define GET_FLOAT_WORD(i,f) do { float f_ = (f); memcpy (&(i), &f_, 4); } while (0)
EOF2
C="gcc -O2 -g -fno-builtin -D_GNU_SOURCE -Dweak_alias(a,b)="
objs=
for f in lrint llrint rint nearbyint; do
  # The include is "math_private.h": copy the source beside the shim.
  # (long double is double on ARM; x86's would round twice.)
  cp $L/libm-flt32/s_${f}f.c out/
  sed 's/long double/double/' $L/libm-dbl64/s_$f.c > out/s_$f.c
  $C -D__$f=ul_$f -c out/s_$f.c -o out/$f.o
  $C -D__${f}f=ul_${f}f -c out/s_${f}f.c -o out/${f}f.o
  objs="$objs out/$f.o out/${f}f.o"
done
$C -Wall -Werror -D__vasprintf=ul_vasprintf -c $L/stdio/vasprintf.c -o out/vasprintf.o
gcc -std=gnu17 -O1 -g -fno-builtin -DCVT_HOST -o out/cvttest ../../riscos/cvttest.c $objs out/vasprintf.o -lm
./out/cvttest
