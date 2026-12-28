#!/bin/sh -e
# Copyright (c) 2026 Andrew Youll.
# Host test for unix/eventfd.c (the counter's read-modify-write).
cd "$(dirname "$0")"
mkdir -p out
gcc -std=gnu17 -O1 -g -Wall -Ifake ../../../libunixlib/unix/eventfd.c ../../../libunixlib/pthread/heldwait.c test_eventfd.c -o out/test_eventfd
./out/test_eventfd
