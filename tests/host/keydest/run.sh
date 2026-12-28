#!/bin/sh -e
# Copyright (c) 2026 Andrew Youll.
# Host test for pthread/keydest.c (P135): key destructors at thread exit,
# as POSIX has them (from riscos-mesa, 17 Dec).
cd "$(dirname "$0")"
mkdir -p out
L=../../../libunixlib
C="gcc -O1 -g -Wall -Werror -std=gnu11 -Ifake -include fake/prelude.h"
$C -c $L/pthread/key.c -o out/key.o
$C -c $L/pthread/keydest.c -o out/keydest.o
$C test_keydest.c out/key.o out/keydest.o -o out/test_keydest
./out/test_keydest
