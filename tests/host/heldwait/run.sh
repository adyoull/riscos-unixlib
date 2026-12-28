#!/bin/sh -e
# Copyright (c) 2026 Andrew Youll.
# Host test for pthread/heldwait.c (waiting inside a held call).
cd "$(dirname "$0")"
mkdir -p out
gcc -std=gnu17 -O1 -g -Wall -Ifake ../../../libunixlib/pthread/heldwait.c test_heldwait.c -o out/test_heldwait
./out/test_heldwait
