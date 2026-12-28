#!/bin/sh -e
# Copyright (c) 2026 Andrew Youll.
# Host test for stdlib/alloc.c (P53: the large bins' ring of sizes).
# alloc.c is included by the test, with fakes for UnixLib's heap.
cd "$(dirname "$0")"
mkdir -p out
gcc -std=gnu17 -O1 -g -Wall -std=gnu11 -Wno-unused-but-set-variable \
  -Wno-int-to-pointer-cast -Wno-pointer-to-int-cast -Ifake \
  -include fake/prelude.h test_malloc.c -o out/test_malloc
./out/test_malloc
