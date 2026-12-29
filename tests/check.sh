#!/bin/sh -e
# Copyright (c) 2026 Andrew Youll.
# Everything that can be checked without RISC OS or the cross compiler.
# Needs: a host C compiler (gcc), git, patch, python3.  Run from anywhere.
cd "$(dirname "$0")/.."

echo "== host tests: /dev/dsp"
tests/host/dsp/run.sh
echo "== host tests: /dev/midi"
tests/host/midi/run.sh
echo "== host tests: malloc's large bins (P53)"
tests/host/malloc/run.sh
echo "== host tests: thread ticker"
tests/host/ticker/run.sh
echo "== host tests: wide characters (swprintf, wcsftime, wcsto*)"
tests/host/wchar/run.sh
echo "== host tests: getservbyname_r and friends"
tests/host/getserv/run.sh
echo "== host tests: the services database"
tests/host/services/run.sh
echo "== host tests: mkdtemp"
tests/host/mkdtemp/run.sh
echo "== host tests: string compares and searches (against the old versions)"
tests/host/strings/run.sh
echo "== host tests: strtol and friends (against the old versions)"
tests/host/strto/run.sh
echo "== host tests: lrint and asprintf"
tests/host/cvt/run.sh
echo "== host tests: strstr, strrchr, strspn and friends (against the old versions)"
tests/host/search/run.sh
echo "== host tests: select with more than 32 descriptors (P192)"
tests/host/selectset/run.sh
echo "== host tests: socketpair (loopback TCP)"
tests/host/socketpair/run.sh
echo "== host tests: eventfd counter"
tests/host/eventfd/run.sh
echo "== host tests: waiting inside a held call"
tests/host/heldwait/run.sh
echo "== host tests: the DDEUtils prefix"
tests/host/prefix/run.sh
echo "== host tests: scanf length modifiers"
tests/host/scanf/run.sh
echo "== host tests: fread/fwrite short transfers"
tests/host/stdio/run.sh

echo "== host tests: group and password lookups (getgrgid_r and friends)"
tests/host/getpwgr/run.sh
echo "== host tests: Unix to RISC OS names (__riscosify)"
tests/host/riscosify/run.sh
echo "== host tests: rename() and file types"
tests/host/rename/run.sh
echo "== host tests: semaphores (sem_wait blocks, sem_timedwait)"
tests/host/sem/run.sh
echo "== host tests: key destructors at thread exit (P135)"
tests/host/keydest/run.sh
echo "== host tests: getenv keeps a thread's last 8 values"
tests/host/getenv/run.sh
echo "== host tests: mutexes without the big lock (P74), on real threads"
tests/host/mutex/run.sh

echo "== data alignment: libunixlib.a, crt0.o, gcrt0.o (D2; needs a build)"
if [ -f build/work/build/.libs/libunixlib.a ]; then
  python3 tools/check-data-align.py build/work/build/.libs/libunixlib.a \
    build/work/build/crt0.o build/work/build/gcrt0.o
else
  echo "SKIP (no build/work/build)"
fi

echo "== emulator: thread ticker machine code (needs a build + unicorn)"
GCCSDK_ENV=${GCCSDK_ENV:-$HOME/gccsdk/env}
if [ -f build/work/build/sul ] && [ -x "$GCCSDK_ENV/bin/arm-riscos-gnueabihf-nm" ] &&
   python3 -c 'import unicorn' 2>/dev/null; then
  python3 tests/emu/ticker_test.py
else
  echo "SKIP (no build/work/build, cross toolchain or python3 unicorn module)"
fi

echo "== emulator: SWI wrappers in library code (needs a build + unicorn)"
if [ -f build/work/build/.libs/libunixlib.a ] && [ -x "$GCCSDK_ENV/bin/arm-riscos-gnueabihf-gcc" ] &&
   python3 -c 'import unicorn' 2>/dev/null; then
  python3 tests/emu/swi_test.py
else
  echo "SKIP (no build/work/build, cross toolchain or python3 unicorn module)"
fi

echo "== emulator: malloc across several heap dynamic areas (needs a build + unicorn)"
if [ -f build/work/build/.libs/libunixlib.a ] && [ -x "$GCCSDK_ENV/bin/arm-riscos-gnueabihf-gcc" ] &&
   python3 -c 'import unicorn' 2>/dev/null; then
  python3 tests/emu/heap_test.py
else
  echo "SKIP (no build/work/build, cross toolchain or python3 unicorn module)"
fi

echo "== emulator: fds of ARMEABISupport 1.05 and 1.08 (needs a build + unicorn)"
if [ -f build/work/build/.libs/libunixlib.a ] && [ -x "$GCCSDK_ENV/bin/arm-riscos-gnueabihf-gcc" ] &&
   python3 -c 'import unicorn' 2>/dev/null; then
  python3 tests/emu/fdop_test.py
else
  echo "SKIP (no build/work/build, cross toolchain or python3 unicorn module)"
fi

echo "== emulator: scanf length modifiers on the target (needs a build + unicorn)"
if [ -f build/work/build/.libs/libunixlib.a ] && [ -x "$GCCSDK_ENV/bin/arm-riscos-gnueabihf-gcc" ] &&
   python3 -c 'import unicorn' 2>/dev/null; then
  python3 tests/emu/scanf_test.py
else
  echo "SKIP (no build/work/build, cross toolchain or python3 unicorn module)"
fi

echo "== emulator: memcpy, memmove, memset and bcopy, pages touched first (M3, B2; needs a build + unicorn)"
if [ -f build/work/build/.libs/libunixlib.a ] && [ -x "$GCCSDK_ENV/bin/arm-riscos-gnueabihf-gcc" ] &&
   python3 -c 'import unicorn' 2>/dev/null; then
  python3 tests/emu/memtouch_test.py
else
  echo "SKIP (no build/work/build, cross toolchain or python3 unicorn module)"
fi

echo "== emulator: memchr and memcmp with and without NEON (C11; needs a build + unicorn)"
if [ -f build/work/build/.libs/libunixlib.a ] && [ -x "$GCCSDK_ENV/bin/arm-riscos-gnueabihf-gcc" ] &&
   python3 -c 'import unicorn' 2>/dev/null; then
  python3 tests/emu/neonscan_test.py
else
  echo "SKIP (no build/work/build, cross toolchain or python3 unicorn module)"
fi

echo "== emulator: the big lock and pthread_yield on RISC OS on Linux (P188; needs a build + unicorn)"
if [ -f build/work/build/.libs/libunixlib.a ] && [ -x "$GCCSDK_ENV/bin/arm-riscos-gnueabihf-gcc" ] &&
   python3 -c 'import unicorn' 2>/dev/null; then
  python3 tests/emu/rolpsr_test.py
else
  echo "SKIP (no build/work/build, cross toolchain or python3 unicorn module)"
fi

echo "== emulator: readdir and seekdir with any OS_GBPB offsets (P189; needs a build + unicorn)"
if [ -f build/work/build/.libs/libunixlib.a ] && [ -x "$GCCSDK_ENV/bin/arm-riscos-gnueabihf-gcc" ] &&
   python3 -c 'import unicorn' 2>/dev/null; then
  python3 tests/emu/dirent_test.py
else
  echo "SKIP (no build/work/build, cross toolchain or python3 unicorn module)"
fi

echo "== emulator: interval timer repeat delay (needs the cross assembler + unicorn)"
if [ -x "$GCCSDK_ENV/bin/arm-riscos-gnueabihf-gcc" ] && python3 -c 'import unicorn' 2>/dev/null; then
  python3 tests/emu/itimer_test.py
else
  echo "SKIP (no cross toolchain or python3 unicorn module)"
fi

echo "== ABI: large-file interface (needs a build + the cross compiler)"
if [ -f build/work/build/.libs/libunixlib.a ] && [ -x "$GCCSDK_ENV/bin/arm-riscos-gnueabihf-gcc" ]; then
  tests/abi/check.sh
else
  echo "SKIP (no build/work/build or cross toolchain)"
fi

echo "== patches match the history"
tools/make-patches.sh --check

echo "== patches apply to unchanged GCCSDK UnixLib"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
IMPORT=$(tools/import-commit.sh)
mkdir -p "$tmp/gcc4/recipe/files/gcc"
git archive "$IMPORT" libunixlib | tar x -C "$tmp/gcc4/recipe/files/gcc"
for p in patches/unixlib-riscos.diff patches/unixlib-sound.diff; do
  patch -d "$tmp" -p1 --dry-run -s < "$p"
  echo "$p applies"
done

echo "== scripts parse"
for s in build/*.sh tests/*.sh tests/abi/check.sh tests/host/*/run.sh tests/riscos/build.sh tests/riscos/build-shared.sh tools/*.sh; do
  sh -n "$s"
done
python3 -m py_compile tools/mkrozip.py tools/check-data-align.py tests/emu/ticker_test.py tests/emu/swi_test.py tests/emu/heap_test.py tests/emu/itimer_test.py tests/emu/fdop_test.py tests/emu/scanf_test.py tests/emu/memtouch_test.py tests/emu/neonscan_test.py tests/emu/emulib.py tests/emu/rolpsr_test.py tests/emu/dirent_test.py
rm -rf tools/__pycache__ tests/emu/__pycache__
echo "== all checks passed"
