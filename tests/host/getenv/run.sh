#!/bin/sh -e
# Copyright (c) 2026 Andrew Youll.
# Host test for getenv (unix/ul_getenv.c, P186), with AddressSanitizer: each
# thread's last 8 values stay valid, and all are freed when it ends.
# (__getenv_from_os is replaced by the test's: its SWI takes 32-bit
# pointers.)
cd "$(dirname "$0")"
mkdir -p out
A="-fsanitize=address -g -O1"
gcc $A -std=gnu17 -fPIC -fno-inline -fsemantic-interposition -w -Ifake -Dgetenv=ul_getenv -Denviron=ul_environ \
  -c ../../../libunixlib/unix/ul_getenv.c -o out/ul_getenv.o
objcopy --weaken-symbol=__getenv_from_os out/ul_getenv.o
gcc $A -Wall -std=gnu17 -Ifake test_getenv.c out/ul_getenv.o -o out/test_getenv -lpthread
./out/test_getenv
