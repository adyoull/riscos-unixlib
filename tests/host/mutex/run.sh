#!/bin/sh -e
# Copyright (c) 2026 Andrew Youll.
# Host test for pthread/mutex.c and pthread/lock.c (P74): the lock-free
# fast paths with the general code, on real host threads (several cores).
# A lost wakeup hangs: the run is given 120 s.
cd "$(dirname "$0")"
mkdir -p out
L=../../../libunixlib
C="gcc -O2 -g -Wall -Werror -std=gnu11 -pthread -Ifake -include fake/prelude.h"
$C -c $L/pthread/lock.c -o out/lock.o
$C -c $L/pthread/mutex.c -o out/mutex.o
$C -c $L/pthread/rwlock.c -o out/rwlock.o
$C test_mutex.c out/lock.o out/mutex.o out/rwlock.o -o out/test_mutex
for i in 1 2 3; do
  timeout 120 ./out/test_mutex
done
