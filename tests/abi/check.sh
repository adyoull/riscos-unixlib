#!/bin/sh -e
# Copyright (c) 2026 Andrew Youll.
# ABI checks for the large-file (LFS) interface: struct layouts, which
# symbols calls compile to, the old symbols the library must keep, and a
# C++ program linked with the toolchain's libstdc++ (compiled with the old
# headers).  Needs the cross compiler (GCCSDK_ENV) and a built library.
cd "$(dirname "$0")"
GCCSDK_ENV=${GCCSDK_ENV:-$HOME/gccsdk/env}
P=$GCCSDK_ENV/bin/arm-riscos-gnueabihf
I=../../libunixlib/include
LIB=../../build/work/build/.libs
mkdir -p out
fail=0

# 1. Layouts.  The default mode must never change (existing programs).
for mode in default -D_FILE_OFFSET_BITS=64 -D_LARGEFILE64_SOURCE; do
  flag=$mode; [ "$mode" = default ] && flag=
  $P-gcc -isystem $I $flag -c layout.c -o out/layout.o
  printf '%s:' "$mode"
  $P-nm -S out/layout.o | while read -r a s t n; do printf " %s=%d" "$n" "0x$s"; done | tr ' ' '\n' | sort | tr '\n' ' '
  echo
done > out/layout.txt
if diff -u expected-layout.txt out/layout.txt; then echo "layouts: OK"; else fail=1; fi

# 2. Which symbols the calls go to.
for mode in default -D_FILE_OFFSET_BITS=64; do
  flag=$mode; [ "$mode" = default ] && flag=
  $P-gcc -isystem $I $flag -c calls.c -o out/calls.o
  printf '%s:' "$mode"
  $P-nm -u out/calls.o | awk '{print $2}' | sort | tr '\n' ' '
  echo
done > out/calls.txt
if diff -u expected-calls.txt out/calls.txt; then echo "calls: OK"; else fail=1; fi

# 3. The library still has the old symbols (old layout) and the new ones.
missing=0
for s in stat64 fstat64 lstat64 lseek64 fseeko64 ftello64 fgetpos64 \
	 fsetpos64 fopen64 open64 __unixlib_stat64 __unixlib_fstat64 \
	 __unixlib_lstat64 truncate64 ftruncate64 mmap64; do
  if ! $P-nm "$LIB/libunixlib.a" 2>/dev/null | grep -q " T $s\$"; then
    echo "library: missing $s"; missing=1
  fi
done
if [ $missing = 0 ]; then echo "library symbols: OK"; else fail=1; fi

# 4. A C++ program (libstdc++ calls stat64, fstat64, lseek64...) links.
if $P-g++ -static -isystem $I -L"$LIB" cxx.cc -o out/cxx.elf 2>out/cxx.log; then
  echo "libstdc++ link: OK"
else
  cat out/cxx.log; fail=1
fi

# 5. <limits.h>: long long limits (C and C++, with -std=c99 and gnu++).
if $P-gcc -std=c99 -isystem $I -c limits.c -o out/limits.o 2>out/limits.log &&
   $P-g++ -isystem $I -c limitsxx.cc -o out/limitsxx.o 2>>out/limits.log; then
  echo "limits.h: OK"
else
  cat out/limits.log; fail=1
fi

# 6. <pthread.h>: scope, inherit-sched and policy attributes (MLT); a
# program's own definition of one still links.
if $P-gcc -std=c99 -Werror=implicit-function-declaration -static -isystem $I \
     -L"$LIB" pattr.c -o out/pattr.elf 2>out/pattr.log &&
   $P-gcc -std=c99 -static -isystem $I -L"$LIB" pattrown.c -o out/pattrown.elf \
     2>>out/pattr.log; then
  echo "pthread attributes: OK"
else
  cat out/pattr.log; fail=1
fi

# 7. <string.h>: the XPG7 string functions without _GNU_SOURCE; strict
# ISO C still leaves the names free.
if $P-gcc -Werror=implicit-function-declaration -static -isystem $I \
     -L"$LIB" xpg7str.c -o out/xpg7str.elf 2>out/xpg7str.log &&
   $P-gcc -std=c99 -Wall -Werror -isystem $I -c xpg7strict.c \
     -o out/xpg7strict.o 2>>out/xpg7str.log; then
  echo "string.h XPG7: OK"
else
  cat out/xpg7str.log; fail=1
fi

# 8. <unistd.h>: _SC_ names have values of their own (C2).
if $P-gcc -std=c11 -isystem $I -c sysconf.c -o out/sysconf.o 2>out/sysconf.log; then
  echo "unistd.h sysconf names: OK"
else
  cat out/sysconf.log; fail=1
fi

# 9. H4: long double maths declared, wchar_t's limits, fileno in C++.
if $P-gcc -std=gnu11 -Wall -Werror -isystem $I -c h4.c -o out/h4.o 2>out/h4.log &&
   $P-g++ -std=gnu++17 -Wall -Werror -isystem $I -c h4.cc -o out/h4cc.o 2>>out/h4.log; then
  echo "math.h long double, wchar_t limits, fileno: OK"
else
  cat out/h4.log; fail=1
fi

# 10. P13: errno through __errno_location; the library keeps exporting the
#     global errno (for programs built with older headers); and a program
#     that defines errno itself still links statically.
p13=0
$P-gcc -std=gnu11 -O2 -isystem $I -c errnoloc.c -o out/errnoloc.o 2>out/p13.log || p13=1
$P-nm -u out/errnoloc.o | grep -q ' __errno_location$' || { echo "errno doesn't compile to __errno_location" >>out/p13.log; p13=1; }
$P-nm "$LIB/libunixlib.a" 2>/dev/null | grep -q ' T __errno_location$' || { echo "no __errno_location in the library" >>out/p13.log; p13=1; }
$P-nm "$LIB/libunixlib.a" 2>/dev/null | grep -q ' B errno$' || { echo "no global errno in the library" >>out/p13.log; p13=1; }
$P-gcc -std=gnu11 -O2 -static -isystem $I -L$LIB errnodef.c -o out/errnodef.elf >>out/p13.log 2>&1 || p13=1
for f in pthread_attr_setmwc_np pthread_attr_getmwc_np; do   # P14
  $P-nm "$LIB/libunixlib.a" 2>/dev/null | grep -q " T $f\$" || { echo "no $f in the library" >>out/p13.log; p13=1; }
done
if [ $p13 = 0 ]; then
  echo "errno: __errno_location, global kept, own definition links; MWC attribute functions: OK"
else
  cat out/p13.log; fail=1
fi

# 11. P64-P68 (8 Dec 2026, the GNU Octave port): <pthread.h> behind a
#     wrapper (gnulib's kind) after <stdio.h>, <errno.h>, <signal.h> and
#     <semaphore.h>, in C and C++; what <stdio.h> brought before; the new
#     functions declared and linked; a program's own copy of one still
#     links; <unixlib/stubs.h> (generated by the build) on EABI.
p64=0
$P-gcc -std=gnu11 -Wall -Werror -Werror=implicit-function-declaration -Ignulibwrap -isystem $I \
  -c p64wrap.c -o out/p64wrap.o 2>out/p64.log || p64=1
$P-g++ -std=gnu++17 -Wall -Werror -Ignulibwrap -isystem $I -x c++ \
  -c p64wrap.c -o out/p64wrapxx.o 2>>out/p64.log || p64=1
$P-gcc -std=c99 -Wall -Werror -isystem $I -c p64sig.c -o out/p64sig.o 2>>out/p64.log || p64=1
$P-gcc -std=gnu11 -Wall -Werror -isystem $I -c p64old.c -o out/p64old.o 2>>out/p64.log || p64=1
$P-gcc -std=gnu11 -Wall -Werror=implicit-function-declaration -static -isystem $I \
  -L"$LIB" p68new.c -o out/p68new.elf 2>>out/p64.log || p64=1
$P-gcc -std=gnu11 -static -isystem $I -L"$LIB" p68own.c -o out/p68own.elf \
  2>>out/p64.log || p64=1
STUBS=../../build/work/src/libunixlib/include
$P-gcc -std=gnu11 -isystem $I -isystem $STUBS -c p67stubs.c -o out/p67stubs.o \
  2>>out/p64.log || p64=1
if [ $p64 = 0 ]; then
  echo "P64-P68: pthread types, stdio_ext, new functions, stubs: OK"
else
  cat out/p64.log; fail=1
fi

# 12. P70, P71 (8 Dec 2026): the *at functions, utimensat, futimens and
#     <sys/sysinfo.h> declared and linked (glibc's AT_ values and struct
#     sysinfo size); with _FILE_OFFSET_BITS=64, openat and fstatat go to
#     the 64-bit functions.
p70=0
$P-gcc -std=gnu11 -Wall -Werror=implicit-function-declaration -static -isystem $I \
  -L"$LIB" p70new.c -o out/p70new.elf 2>out/p70.log || p70=1
$P-gcc -std=gnu11 -D_FILE_OFFSET_BITS=64 -isystem $I -c p70lfs.c -o out/p70lfs.o \
  2>>out/p70.log || p70=1
[ "$($P-nm -u out/p70lfs.o | awk '{print $2}' | sort | tr '\n' ' ')" = "__unixlib_fstatat64 openat64 " ] \
  || { echo "p70lfs: $($P-nm -u out/p70lfs.o | tr '\n' ' ')" >>out/p70.log; p70=1; }
if [ $p70 = 0 ]; then
  echo "P70-P71: *at functions, utimensat, futimens, sysinfo: OK"
else
  cat out/p70.log; fail=1
fi

exit $fail
