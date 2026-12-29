#!/bin/sh -e
# Copyright (c) 2026 Andrew Youll.
# Host test for P192 and P193: select's two conversions of fd_sets
# (__convert_fd_set and __return_fd_set, taken out of ul_select.c), every
# number of fds to 256, against the plain way of doing it.
#   run.sh old: as they were in 5.0.3.21 (must fail).
cd "$(dirname "$0")"
R=../../..; mkdir -p out
if [ "$1" = old ]; then git --no-optional-locks show v5.0.3.21:libunixlib/unix/ul_select.c > out/s.c
else cp $R/libunixlib/unix/ul_select.c out/s.c; fi
sed -n '/^\/\* \(The fds below NFDS\|Convert a bit pattern\)/,/^\/\* Check the first NFDS/p' out/s.c | sed '$d' > out/part.c
${CC:-gcc} -O1 -g -Wall -D_GNU_SOURCE -D__ARM_EABI__ -fno-strict-aliasing -fsanitize=address,undefined -Iout test_selectset.c -o out/t
out/t
