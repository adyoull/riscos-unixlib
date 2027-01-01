# riscos-unixlib - every change from GCCSDK UnixLib, and why

riscos-unixlib is an **unofficial fork** of the UnixLib in GCCSDK. It is
not made, released or supported by the GCCSDK developers, and its version
numbers (5.0.1 onwards) are its own releases, not GCCSDK's.

AI (Anthropic's Claude) has been used as a coding assistant on this fork.

This document lists **every** difference between `libunixlib/` and the
UnixLib in GCCSDK. For each change it gives the problem, the evidence, what
was changed, why it was done that way, what it means for programs, and how
it was checked. It is meant to let someone who was not involved follow, and
challenge, each decision.

The exact source changes are also in `patches/unixlib-riscos.diff` (unified
diff against unchanged GCCSDK UnixLib: 91 modified files and 11 added files).
`patches/unixlib-sound.diff` is the sound part (S1-S9) on its own. Each
change is also its own git commit, with the reasons in the commit message;
the commits are named below.

---

## 1. What the source is based on

| | |
|---|---|
| Upstream | GCCSDK, `gcc4/recipe/files/gcc/libunixlib` |
| Repository | https://github.com/jhamby/riscos-gccsdk (git mirror of `svn://svn.riscos.info/gccsdk/trunk`) |
| Commit | `64c6f81` (2023-08-11), pinned in `build/sources.conf` |
| UnixLib version there | 5.0 (`AC_INIT` 5.0, libtool `-version-info 5:0:0`) |
| SharedUnixLibrary there | 1.16 |
| Import commit here | `13eea91` "Import UnixLib from GCCSDK (jhamby/riscos-gccsdk 64c6f81)", the tree unchanged |

### File inventory (1338 files in `libunixlib/`)

| Status | Files |
|---|---|
| Byte-identical to GCCSDK `64c6f81` | 1236 |
| Modified (listed below) | 91 |
| Added | 11 |
| Removed relative to upstream | 0 |

| File | Change |
|---|---|
| `wchar/wctype.c`, `wchar/wmissing.c` | W1 wide-character functions, W2 `swprintf`/`wcsftime` formats, W3 long numbers in `wcsto*`, W5 `swprintf`/`wcsftime` in UTF-8 |
| `wchar/wctype_l.c` | W4 range check in `isw*_l` |
| `time/clk_gettime.c` | T1 high-resolution `CLOCK_MONOTONIC`, T4 its last value read under a lock |
| `signal/sleep.c` | T2 `nanosleep` accuracy, T3 long sleeps and held-off thread switching |
| `stdlib/alloc.c` | A1 no `mmap` for large blocks on EABI, A2 a heap of several dynamic areas |
| `sys/brk.c`, `incl-local/unistd.h` | A2 a heap of several dynamic areas, A3 |
| `sound/dsp.c` | S1 exit bug, S2 default format, S3 SharedSoundBuffer output, S4 empty block, S6-S9 (fork children, second opens, READ ioctls, takeover), S10 fragments and `GETOPTR`, Y1 waits, S12 DigitalRenderer fragments |
| `sound/DRender.h` | R1 (`"memory"` on the sample-buffer calls) |
| `sound/midi.c` (**new**), `common/__stat.c`, `unix/unix.c` | S5 `/dev/midi`, S6 (fork children), S11 writes when MIDISynth is full, Y1 wait |
| `unix/sync.c` | F1 `fsync` on read-only files, `fdatasync` |
| `stdlib/atexit.c` | X1 atexit handlers with thread switching allowed |
| `sched/sched_prio.c` (**new**), `include/sched.h` | P1 `sched_get_priority_min/max` |
| `pthread/schedparam.c`, `pthread/newnode.c` | P2 `pthread_setschedparam` |
| `pthread/ticker.c` (**new**), `incl-local/internal/ticker.s` (**new**), `module/pthticker.s` (**new**), `pthread/_context.s`, `pthread/context.c`, `pthread/pthinit.c`, `incl-local/pthread.h`, `incl-local/internal/asm_dec.s`, `sys/_syslib.s`, `sys/exec.c` | K1-K7, K9, K12 thread ticker (`sys/_syslib.s` also A2) |
| `sys/vfork.c`, `sys/_vfork.s`, `incl-local/internal/unix.h` | K8 fork on EABI: the child's exit and the parent's stack (K10 follow-ups) |
| `pthread/join.c`, `pthread/newnode.c`, `incl-local/pthread.h` | K10 only the forking thread exists in a fork child |
| `include/sys/stat.h`, `incl-local/sys/stat.h`, `unix/stat64.c` (**new**), `unix/stat.c`, `unix/lstat.c`, `unix/fstat.c`, `unix/scl_fstat.c` | L1 `struct stat64` with a 64-bit size |
| `unix/ul_lseek.c`, `stdio/fseeko.c`, `stdio/ftello.c`, `stdio/fgetpos.c`, `stdio/fsetpos.c` | L2 64-bit seeking to 4GB-1 |
| `unix/truncate.c` | L3 `truncate64`, `ftruncate64` |
| `sys/mmap64.c` (**new**), `include/sys/mman.h`, `sys/mman-armeabi.c` | L4 `mmap64` |
| `unix/glob.c` | L5 `glob()` with `GLOB_ALTDIRFUNC` |
| `include/unistd.h` | F1 (`fdatasync`), L3 (declarations and redirects) |
| `unix/dev.c`, `incl-local/internal/dev.h` | S5 (device table), L2 (`__fslseek64`), R2 (`read()` into a stack) |
| `time/stdtime.c`, `incl-local/internal/os.h`, `incl-local/sys/socket.h`, `common/env.c`, `locale/iconv.c`, `stdio/err.c`, `netlib/scl_getservbyname.c`, `netlib/scl_getservbyport.c`, `resolv/scl_gethostbyname.c` | R1 inline SWI wrappers (`ctime` bad pointer) |
| `configure.ac`, `doc/UnixLib/Help` | V1 version number, D1 unofficial fork |
| `unix/unix.c`, `signal/post.c`, `sys/_syslib.s`, `incl-local/internal/unix.h`, `vscript` | X2 `_exit` takes an exit code |
| `include/limits.h` | H1 `LLONG_MIN` type |
| `include/string.h` | H2 POSIX.1-2008 string functions declared without `_GNU_SOURCE` |
| `stdio/rename.c` | M1 `rename()` and file types |
| `pthread/sem.c`, `include/semaphore.h` | P7 semaphores: blocking `sem_wait`, `sem_timedwait`, `sem_post` in a handler |
| `sys/mman-armeabi.c`, `unix/ul_close.c`, `ul_read.c`, `ul_write.c`, `ul_lseek.c`, `ul_isatty.c`, `ul_open.c`, `fstat.c`, `sync.c`, `truncate.c`, `fcntl.c`, `dup2.c`, `incl-local/internal/fd.h`, `swiparams.h`, `include/fcntl.h`, `swis.h`, `unixlib/buildoptions.h`, `signal/post.c` | Q1 ARMEABISupport's fds with 1.05 and 1.07+, Q2 `fstat`/`fsync` of 1.08 shared memory |
| `netlib/getserv_r.c` (**new**) | N1 `getservbyname_r` and friends, N2 |
| `netlib/ul_serv.c` | N2 services parser: `strtok_r`, broken lines, `getservent` keeps the file open |
| `incl-local/internal/pvops.s` (**new**), `incl-local/internal/asm_dec.s`, `incl-local/internal/unix.h`, `common/global.c`, `pthread/_context.s`, `pthread/_yield.s`, `signal/_signal.s`, `sys/_getcpuarch.s`, `sys/_syslib.s` | O1 threads and signals on RISC OS for Linux |
| `signal/_signal.s` | T5 sub-second interval timers repeat |
| `sys/_syslib.s`, `signal/_signal.s`, `signal/post.c`, `sys/exec.c`, `incl-local/internal/unix.h` | J1 mixed linking: a dynamically linked program with the static library |
| `pthread/pthinit.c`, `include/unixlib/local.h` | Z1 `__pthread_vfp_reclaim`: VFP after Wimp_Poll in Thumb programs |
| `sys/mman-armeabi.c` | Q3 mmap fills a mapping while it is writable |
| `grp/getgrgid_r.c`, `grp/getgrnam_r.c`, `pwd/getpwuid_r.c`, `pwd/getpwnam_r.c`, `pwd/getlogin.c`, `termios/cuserid.c` | G1 group and password lookups: `*result` and return values |
| `common/riscosify.c` | U1 a run of leading slashes is one `/` |
| `include/pthread.h`, `pthread/attrsched.c` (**new**), `Makefile.am` | P6 `pthread_attr_setscope`, `setinheritsched`, `setschedpolicy` and the get functions |
| `unix/eventfd.c` | E1 counter updated with thread switching held off, Y1 waits |
| `pthread/heldwait.c` (**new**) | Y1 waiting inside a held call |
| `Makefile.am`, `vscript` | B1 build rules and symbol visibility for the above |

The modified files keep their original copyright lines. Code added to them
is marked with a `2026:` comment. The 9 new files carry
"Copyright (c) 2026 UnixLib Developers" and "Copyright (c) 2026 Andrew Youll", and are under UnixLib's licence,
like the rest of the library.

**SharedUnixLibrary is not changed.** `module/sul.s` is GCCSDK's 1.16,
byte-identical (see K4 and section 7).

**To reproduce the inventory:** `git diff --stat 13eea91 HEAD -- libunixlib`
in this repository. Or fetch GCCSDK at `64c6f81` and compare its
`gcc4/recipe/files/gcc/libunixlib` with `libunixlib/`. `make check` confirms
that the patches apply to an unchanged GCCSDK UnixLib.

### Where the changes come from

The changes were first made in separate RISC OS ports, as patches in each
port's own tree, and were gathered here so every port links the same
library:

- OpenTTD 14.1: W1, T1, T2, A1.
- Warzone 2100 2.3.9: F1, X1, the problem behind K1-K4, and the crashes
  behind R1 and R2.
- riscos-mesa (SDL2, OpenAL Soft): P1, P2, P7.
- Lee Noar's GCCSDK UnixLib change for ARMEABISupport 1.08 (2026-11-01): Q1.
- riscos-gtk (Gnumeric, Claws Mail, 2026-10-17/18, 2026-11-02/03): G1, U1, H2, M1.
- riscos-reeledit (MLT, 2026-10-20): P6.
- Sound (S1-S5) and large files (L1-L4) were written here.
- An independent review of all the changes (2026-10-01): K5, S6-S9, W2, L5.
- The ROL-Testbed project (RISC OS for Linux as a test bed, 2026-10-17):
  O1, and the bug behind T5.

L1-L4 were written from UnixLib's own existing LFS declarations and stubs,
following the glibc conventions UnixLib's headers already use. The only
outside material read was RISC OS Open's published description of how
SharedCLibrary handles 64-bit file pointers: the 2011 forum announcement and
the wiki page "Migrating C software to 64-bit file pointers". That is prose;
no RISC OS source code was used.

---

## 2. C library changes

### W1. Wide-character functions (`wchar/wmissing.c`, `wchar/wctype.c`) - commit `08b3ce7`

**Problem.** `wctype`, `iswctype`, `iswupper`/`iswlower`/`iswblank`,
`wcscoll`, `wcsxfrm`, `wcscasecmp`/`wcsncasecmp`, the `wcsto*` family,
`swprintf`, `wcsftime` and `putwc`/`getwc`/`ungetwc` were stubs. They printed
"Not implemented" and called `abort()`.

**Evidence.** libstdc++'s `std::locale` set-up calls `wctype()`, so any C++
program that used iostreams or locales stopped at start-up (OpenTTD).

**Change.** Simple 8-bit (Latin-1) versions, matching UnixLib's existing
`ctype` tables. The `isw*` functions now return 0 for characters outside
0-255 instead of indexing past the end of the `ctype` tables.

**Why this way.** UnixLib's locales are 8-bit. Full Unicode classification
would need tables UnixLib doesn't have, and nothing in the ports needed it.

**Effect.** Programs that called these functions no longer abort. Characters
above 255 are classified as "none of the above".

**Verification.** In use in the OpenTTD 14.1 port on RISC OS.

### W2. `swprintf` / `wcsftime`: Latin-1 formats only (`wchar/wmissing.c`) - commit `817b839` (replaced by W5)

**Problem.** W1 narrowed the wide format with `(char) format[i]`, which
keeps only the low byte. Any character whose low byte is 0x25 (U+0125,
U+2025, U+FF25 fullwidth E...) became `%` and started a conversion with no
argument behind it, so `swprintf` read arguments that weren't there.

**Evidence.** Found in review. On the PC, the old code gives
`swprintf(buf, 64, L"\xff25d|", 7)` = 2 and `"7|"`: the fullwidth E consumed
the argument as `%d`.

**Change.** A format with a character above 0xFF is refused: `swprintf`
returns -1 with `EILSEQ`, `wcsftime` returns 0. `swprintf` also measures
the output first, so a large `n` (e.g. `INT_MAX` as "no limit") doesn't make
it allocate that much.

**Why this way.** UnixLib's wide functions are Latin-1 only (W1). Passing
other characters through as literal text would need the format split at
each conversion, which `vsnprintf` can't do with one `va_list`.

**Verification.** `tests/host/wchar`, in `make check`: the two functions,
compiled for the PC from the real file, 8 checks. The previous code fails 3.

### W3. `wcsto*`: numbers longer than 127 characters (`wchar/wmissing.c`) - commit `11475df`

**Problem.** Found by the review. W1's `wcstol`, `wcstod` and the rest copy
the number's ASCII characters into a 128-byte buffer and convert that, so a
longer number (leading zeros, a long hex float) was cut at 127 characters
and converted wrongly, with the end pointer in the wrong place.

**Change.** The whole ASCII run is copied: into the stack buffer when it
fits, otherwise into one allocated for the call (falling back to the old
127 characters if that allocation fails).

**Verification.** `tests/host/wchar` converts a 305-digit number and an
overflowing one; both fail on the old code.

### W4. `isw*_l` past the ctype tables (`wchar/wctype_l.c`) - commit `27a2edd`

**Problem.** Found by the review. W1 added a 0-255 check to `iswalpha` and
friends, but the `_l` versions (from GCCSDK) still indexed the 8-bit ctype
tables with any wide character, so W1's claim was only half true.

**Change.** The same check: characters outside 0-255 are "none of the
above", and `towlower_l`/`towupper_l` return them unchanged.

**Verification.** By reading; the code is the same as `wctype.c`'s.


### W5. `swprintf` / `wcsftime` work in UTF-8 (`wchar/wmissing.c`)

**Problem.** Found by the 2026-10-04 audit.
- **`%ls`/`%lc` arguments:** W2 narrowed the format to Latin-1 and widened the narrow result a byte at a time. But `vsnprintf` turns `%ls`/`%lc` arguments into UTF-8 (UnixLib's `wcrtomb` is always UTF-8). So `swprintf(b, 64, L"%lc|", L'é')` gave `L"\xC3\xA9|"` and returned 3, and truncation and the return value counted bytes.
- **Formats:** W2 refused any format character above U+00FF.
- **Unterminated buffer:** on its error paths `swprintf` left the buffer unterminated.
- **`wcsftime`:** it allocated a scratch buffer of `maxsize` bytes, so a huge `maxsize` ("no limit") failed.

**Change.**
- The format is narrowed to UTF-8. Any Unicode character is a literal; UTF-8 bytes can't be `%`. A surrogate or a value above 0x10FFFF gives `EILSEQ`.
- The result is widened from UTF-8, taking a byte that isn't part of a valid sequence (a Latin-1 narrow `%s`, say) as Latin-1, as before.
- `swprintf` counts and truncates in wide characters, and terminates the buffer on every path when `n` isn't 0.
- `wcsftime` grows its buffer as needed, up to 4 bytes per character, or 1 MB.

**Known limits** (found in peer review):
- **Width, precision and `%n` count bytes** for `%ls` and `%s`, because the narrow `vsnprintf` does the padding. For example, `L"[%5ls]"` with `L"é"` pads with 3 spaces, not 4.
- **Latin-1 `%s` text that happens to form valid UTF-8 is read as UTF-8**, even across two adjacent arguments.
- **`wcsftime` gives up on results over 1 MB.**

**Verification.** `tests/host/wchar` (19 checks) covers:
- `%lc` and `%ls` with 2-, 3- and 4-byte characters;
- truncation in characters;
- U+FF25 and U+2025 as literals, and a surrogate giving `EILSEQ` with the buffer terminated;
- a Latin-1 `%s`;
- `wcsftime` with a non-Latin-1 literal, exactly too small, and with a huge `maxsize`.

Not yet run on RISC OS.
### T1. High-resolution `CLOCK_MONOTONIC` (`time/clk_gettime.c`) - commit `fa59226`

**Problem.** `clock_gettime(CLOCK_MONOTONIC)` came from `clock()`, which
reads the RISC OS monotonic timer: centisecond steps.

**Evidence.** Frame pacing through `std::chrono::steady_clock` and SDL
jittered by up to 10 ms (OpenTTD).

**Change.** The position within the current centisecond is read from the HAL
counter that generates the centisecond tick (`OS_Hardware` 19 CounterRate,
20 CounterPeriod, 21 CounterRead):

- the centisecond count is read before and after the counter, and again if
  they differ;
- the result never goes backwards, because the counter can reload just
  before the centisecond count increments.

It falls back to centiseconds if any of these calls fails, or if the
counter's period isn't one centisecond at its rate. The new internal
function `__ul_monotonic_ns()` is used by T2 as well.

**Why this way.** The HAL counter is the only finer timer every RISC OS 5
machine has, and it only needs to be read, never programmed.

**Effect.** Sub-microsecond `CLOCK_MONOTONIC`. `CLOCK_REALTIME` and
`clock()` are unchanged.

**Verification.** In use in the OpenTTD port on RISC OS.

### T2. `nanosleep` accuracy (`signal/sleep.c`) - commit `1628218`

**Problem.** `nanosleep` rounded up to whole centiseconds. An invalid
`timespec` set `EINVAL` but carried on sleeping.

**Change.**
- Sleeps of 20 ms or more sleep all but the last centisecond as before.
- The rest is waited out against `__ul_monotonic_ns()` (T1), calling
  `pthread_yield()`.
- An invalid `timespec` returns -1 with `EINVAL`.
- When interrupted, `rem` gets the time left.

**Effect.** Short sleeps are accurate. The final wait keeps the CPU busy
(yielding to other threads, not to other tasks); see "Still to be done".

**Verification.** In use in the OpenTTD port.

### T3. Long sleeps, and sleeping with thread switching held off (`signal/sleep.c`) - commit `9ec19b9`

**Problem.** Found by the review.
- `sleep_int` (upstream) passes centiseconds × 10000 to `ualarm`, a 32-bit
  count of microseconds, which overflows above 429496 centiseconds (about
  71 minutes). The sleep ended early, and T2's `nanosleep` then
  busy-waited for the rest.
- T2's wait (and `sleep_int`'s loop in a Wimp task) called `pthread_yield`,
  which is a fatal error while thread switching is held off.
- `usleep` with 1000000 or more set `EINVAL` but slept anyway (upstream).

**Change.** `sleep` and `nanosleep` sleep in chunks of 400000 centiseconds.
`nanosleep` sleeps again if a sleep ends early without a signal, and only
spins for the last 10-20 ms. `pthread_yield` is only called when thread
switching is allowed. `usleep` returns after `EINVAL`.

**Effect.** Long sleeps last as long as asked. The last 10-20 ms of a
`nanosleep` still spin and can't be interrupted (as in T2).

**Verification.** By reading. Not yet run on RISC OS.

### T4. `CLOCK_MONOTONIC`'s last value shared between threads (`time/clk_gettime.c`) - commit `561fd39`

**Problem.** Found by the review. T1 keeps the last value returned, so the
clock never goes backwards. It is 64 bits, read and written in two
instructions, without a lock: a thread switch in between could leave a
mixed value, which could make the clock jump ahead and stick there.

**Change.** The compare and update are done with thread switching held off
(`__pthread_disable_ints`), when threads are running. Not in the
SharedCLibrary build, which has no threads.

**Verification.** By reading; the SharedCLibrary build compiled by hand.

### T5. Sub-second interval timers repeat (`signal/_signal.s`)

**Problem.** Found by the ROL-Testbed project (2026-10-17). An interval
timer (`setitimer`) with an interval under a second fired once and then,
in effect, never again. Whole-second intervals worked.

**Cause.** `time/setitmr.c` converts the first expiry correctly
(`(tv_usec + 9999) / 10000` centiseconds). The SIGALRM, SIGVTALRM and
SIGPROF handlers in `_signal.s` then re-arm `OS_CallEvery` with
`100 * tv_sec + tv_usec + 1`, adding tv_usec as if it were centiseconds:
a 100 ms interval repeated every 100001 cs, about 17 minutes. GCCSDK has
the same code.

**Change.** A macro, `ITIMER_CS`, converts the interval as `setitmr.c`
does, in the three handlers. There's no divide instruction before ARMv7,
so it multiplies by a reciprocal: `(x * 0xD1B71759) >> 45` is `x / 10000`
for every x it can be given (checked for 0 to 1009998). The extra 1 cs
the handlers add is left as it was, so a whole-second interval gives the
same value as before. ARMv3 (ARM610/710) has no `UMULL`, so the APCS
build for it subtracts 10000 at most 100 times instead (found in the
second review round; our EABI build uses `UMULL`).

Left as they were (review notes): `OS_CallEvery` calls every R0+1 cs, so
with the extra 1 each repeat is 2 cs longer than asked; and `setitimer`
doesn't reject a negative `tv_usec` (POSIX says `EINVAL`).

**Verification.** `tests/emu/itimer_test.py` assembles the macro from
`_signal.s` and runs both versions in Unicorn for 88,000 inputs each
(exact, and a4 and sp are kept). New Pi test `ITimer`: a 100 ms interval must give 6 alarms
in under 2 s. Not yet run on RISC OS.

**Not changed.** The handoff also found that UnixLib resets a handler to
`SIG_DFL` when a signal is delivered even when it was installed with
`sigaction` without `SA_RESETHAND` (`signal/post.c`), which POSIX
doesn't do. That is long-standing behaviour, so it's left for a decision
(section 8). `ITimer` re-installs its handler.

### T6. A cheaper monotonic clock (`time/clk_gettime.c`) - commits `56de7bd`, `9f3d507`

**Problem.** Found by riscos-unixlib-web (W32). `clock_gettime (CLOCK_MONOTONIC)`, and through `__ul_monotonic_ns` `nanosleep` and the timed waits, cost three SWIs and three 64-bit divisions a read. A browser's main loops read it thousands of times a second; on a Pi 4 under RISC OS on Linux it was 13% of a busy task's time.

**Change.**
- **Under RISC OS on Linux:** one call to Linux's own `clock_gettime (CLOCK_MONOTONIC)` through `IXSupport_LinuxSyscall` (32-bit syscall 263, or 403 where the kernel has no 32-bit time calls). Nanosecond resolution. Natively IXSupport isn't there, the SWI fails, and the HAL way is used.
- **Natively:** the same reads as T1 (`OS_ReadMonotonicTime`, `HAL_CounterRead`, `OS_ReadMonotonicTime`), but the fraction of the centisecond is a multiply by a factor worked out once, and seconds and nanoseconds come from the centisecond count, so no divisions.
- The way is chosen at the first read and kept for the program's life (the two count from different starts). The clock still never goes backwards (T4).
- Review (5.0.3.11): if Linux's clock fails after it has worked, the last time is given and Linux tried again, instead of falling back to `clock ()`, whose different start would have stopped the clock.

**Compatibility.** Only differences between readings are meaningful, as before; under RISC OS on Linux the clock now counts from Linux's start, not RISC OS's. `OS_ReadMonotonicTime` and `clock ()` are unchanged.

**Verification.** Peer-reviewed. Pi test `Clock` (`tests/riscos/clocktest.c`): 200000 reads never go back, finer than a centisecond, keeps pace with `OS_ReadMonotonicTime` over 3 s, a 20 ms `nanosleep` takes 20 to 40 ms. In riscos-unixlib-web on a Pi 4 natively: 3.90 µs a read before, 1.70 µs after.

### T8. The native monotonic clock in two SWIs for most reads (`time/clk_gettime.c`) - commit `004a7c6`

**Problem.** Suggested by the web browser (`Web Browser/handoffs/2026-11-26-unixlib-monotonic-now-swi-count.md`).
- **Where the time went:** in Strada 0.0.0.92's profiles on a Pi 4, `clock_gettime` took 3.7% of the web task's busy time on bbc.co.uk and about 2% on YouTube, mostly in SWIs.
- **Who calls it:** GLib's main loop, WTF's timed waits, `usleep` and WebKit's poll loop.
- **Why it cost three SWIs:** T6's native path made three per read:
  1. `OS_ReadMonotonicTime`;
  2. the HAL counter;
  3. `OS_ReadMonotonicTime` again, looping until the two centisecond counts matched.

**Change.**
- **The fast path:** with UnixLib's thread switcher held off (`HR_LOCK`), the centisecond count and the counter are read. The counter counts down from its period and reloads with the tick.
  - If it has counted down more than `hr_margin` (1/16 of the period, 625 us) since the reload, then it reloaded before the centisecond count was read, as long as no more than 625 us passed between the two SWIs. The pair is used.
- **Otherwise the old loop is used:** for about 1 read in 16, and always in a TaskWindow, where another task can run between the SWIs.
- **What can still go wrong:** an interrupt or callback taking more than 625 us between the two SWIs, or a long time with interrupts off, could give one read up to a centisecond early. The existing never-backwards clamp then gives the last time again, so it is never backwards.
- **Unchanged:** RISC OS on Linux, which uses one Linux call, and the centisecond fallback.

**Verification.**
- **Peer-reviewed.** The review asked for the TaskWindow case and a comment that says what can still happen.
- **Pi 4, native RISC OS 5.31:** a read costs 1.05-1.10 us (was 1.55-1.60, measured on 5.0.3.12 in the same session).
- **Pi test `Clock`:**
  - Every check passes: never backwards, finer than a centisecond, keeps pace over 3 s, `nanosleep`.
  - A new check: each read's centisecond lies between `OS_ReadMonotonicTime` read just before it and just after it. 100000 reads, 0 early, 0 late, in four runs.
- **`TimedWait` and `LockKeys` pass.**

### T9. `clock_getres (CLOCK_MONOTONIC)` gives the clock's real resolution (`time/clk_getres.c`, `time/clk_gettime.c`) - commit `6e66ffe`

**Problem.** Reported by 0 A.D. (`0AD/handoffs/2026-11-26-0ad-unixlib-clock-getres.md`). `clock_getres` said 10 ms for `CLOCK_MONOTONIC`, but since T6 the clock counts in microseconds (from the HAL counter) natively, and in nanoseconds on RISC OS on Linux. Programs that size their timing from it, as 0 A.D.'s timer does, took the clock as coarse.

**Change.**
- **A new internal `__ul_monotonic_res_ns`** in `clk_gettime.c` gives the resolution of what `clock_gettime` actually reads:
  - 1 ns on RISC OS on Linux;
  - natively, one tick of the HAL counter, rounded up (1000 ns on a Pi 4, where the counter's period is 10000 a centisecond);
  - 10 ms when only the centisecond clock is there.
- **`CLOCK_REALTIME` is unchanged at 10 ms:** it still comes from the centisecond clock.
- **A start-up race fixed with it:** `hr_init` set its state to "no" while it was still asking, so a thread switch then could make another thread take the centisecond path once. It now sets the state only when it knows.

**Verification.**
- **Peer-reviewed.** The review asked for the tighter bound in the test and found the race.
- **Pi test `Clock`:** a new check: `CLOCK_MONOTONIC`'s resolution is above 0 and at most 100 us natively (1 ns on Linux), and `CLOCK_REALTIME`'s is 10 ms. On the Pi 4: 1000 ns.

### A1. No `mmap` for large blocks on EABI (`stdlib/alloc.c`) - commit `98a9287`

**Problem.** `malloc` served large requests with `mmap`. On EABI each mapping
is an ARMEABISupport `mmap#N` dynamic area.

**Evidence.** Those dynamic areas were still there after OpenTTD quit.

**Change.** `DEFAULT_MMAP_MAX` is 0 on `__ARM_EABI__`, so large blocks come
from the heap dynamic area. UnixLib removes that dynamic area when the
program exits.

**Effect.** No leaked dynamic areas. Freed large blocks go back to the heap
rather than straight to the OS.

**Verification.** In use in the OpenTTD port.

### A2. A heap of several dynamic areas, end to end (`sys/brk.c`, `stdlib/alloc.c`, `sys/_syslib.s`, `incl-local/unistd.h`)

**Problem.** Reported by the OpenTTD port (2026-10-01, Pi 4 with 2 GB,
RISC OS 5).
- RISC OS 5 gives every dynamic area created with `OS_DynamicArea 0` a
  maximum of 128 MB, whatever maximum is asked for. OpenTTD asks for
  512 MB (`__dynamic_da_max_size`) and its `OpenTTD Heap` had a maximum
  of 131072K, as did another UnixLib program's. So a UnixLib heap stopped
  at 128 MB with plenty of memory free.
- When the heap area was full, malloc fell back to `mmap` for the space
  (dlmalloc's "mmap as MORECORE backup", which ignores A1's setting).
  Each such request left an ARMEABISupport `mmap#N` area behind, and the
  allocation still failed.

**What RISC OS 5 allows** (`tests/riscos/daprobe.c`, `HeapProbe` in
UnixLibTests.zip, run on the Pi 4):
- two areas made one after the other land next to each other;
- an area asked for at a given base (R3) is put exactly there, and two
  such areas work as one block (128 KB written across the join);
- physical memory pool areas (as ARMEABISupport uses) are capped at
  128 MB as well, so they don't help.

**Change.**
- The heap is a list of areas. When the area holding the heap's end is
  full, `brk_da` creates the next area directly after it (base = previous
  base + maximum), named after the first (`OpenTTD Heap 2`, `3`..., up to
  64), and carries on. The heap stays one range of addresses, so to malloc
  it is one heap and **a single block can be bigger than 128 MB**.
- All the areas a growth needs are made before any memory is committed,
  so a failure commits nothing for nothing.
- If an area can't be made directly after (the address is taken), the
  heap goes on in an area wherever RISC OS puts it (a new "segment"),
  and adds areas end to end from there. malloc handles that one gap like
  a foreign sbrk (fenceposts around the old top); only the first sbrk of
  a malloc request may start a segment, and that request asks for all its
  space. A block can't cross a gap between segments.
- A new area is asked for with the first area's maximum, at least 128 MB.
  If RISC OS refuses, less is asked for (down to 1 MB). A base where an
  area couldn't be made isn't tried again in that segment.
- The area's size is taken from RISC OS if a growth fails part of the
  way. Empty areas left by a failed growth are removed.
- malloc no longer uses `mmap` as a backup when the heap is in dynamic
  areas. A heap in the wimpslot (no dynamic area) keeps it.
- `__dynamic_area_exit` (program exit and `exec`) removes every area,
  through a new `__dynamic_area_extra_exit`.
- `brk()`/`sbrk()` see the heap as one range within a segment; shrinking
  only gives back memory from the last area. After a segment switch
  `sbrk(0)` is in the new segment and `brk()` into an old one fails.
  `RLIMIT_DATA` still gives the first area's maximum. `fork` is already
  refused with a dynamic-area heap; a `vfork` child shares the list.

**Effect.** A program's heap can use as much memory as is free, and one
allocation can be bigger than 128 MB (OpenTTD's 4096x4096 map needs
128 MB + 16 bytes). Programs whose heap stays in its first area are
unchanged apart from one `OS_DynamicArea 2` the first time the heap
grows. The Task Manager shows the extra areas under the same name with a
number.

**Review.** Both versions were reviewed by two models (Opus and Sonnet)
before release. Fixed from the first review: an `OS_DynamicArea 2` on
nearly every growth, no retry when RISC OS refuses a maximum, a dead
retry in malloc, 32 MB extra areas. Fixed from the second: memory
committed in the old area before a segment switch and then stranded
(now every area is made before committing), repeated attempts at a taken
base, `dalimit` not following a partial growth, address wrap-around near
4 GB.

**Verification.** `tests/emu/heap_test.py` runs the real malloc, free,
realloc and sbrk in the Unicorn emulator, with OS_DynamicArea and
OS_ChangeDynamicArea faked to cap areas at 1 MB and to honour a base in
R3 when the space is free. 37 checks: areas end to end, a 2.5 MB block
across areas, a big block reusing a free top, 400 random calls with
blocks up to 300 KB; the space after the first area taken (a segment
elsewhere, nothing committed for nothing, few SWIs, the other area left
alone); memory running out, also part of the way through a growth; a big
maximum refused; fixed bases refused altogether (the earlier scheme); no
`mmap` SWIs; and the areas removed at exit. At least 8 of these fail on 5.0.3.1-rc3
and 7 on 5.0.3.1-rc2 (which also calls ARMEABISupport's `mmap`).

**On the Pi 4 (2 GB, RISC OS 5, 2026-10-01).** With rc3 (areas wherever
RISC OS put them): `BigHeap` allocated 320 MB in three areas with the
data intact; one 128 MB + 64 KB block was refused; `HeapCheck` passed
(after a fix to the test itself). `HeapProbe` then showed the end-to-end
placement above. The end-to-end heap (rc4) passed: `BigHeap` filled
"UnixLibTest Heap" and "... Heap 2" to their full 131072K and went on in
"... Heap 3" (320 MB in 16 MB blocks, data intact), then got **one 200 MB
block** across the areas, intact. `HeapCheck`: no area left after exit.
`HeapProbe` again placed two areas side by side and one at the base
asked for. OpenTTD 14.1 relinked with rc4 runs with its heap across
several areas and loads a 4096x4096 map (tile array 128 MB + 16 bytes).


### A3. One small gap no longer caps every later heap area (`sys/brk.c`)

**Problem.** Found by the 2026-10-04 audit, and reproduced in the emulator.

`heap_max_ok`, the largest maximum RISC OS has accepted, capped every later area. It was learnt from any area that succeeded, including one at a fixed base. There, the first chained area halves its maximum until it fits whatever gap follows the heap, so a 1 MB gap made every later area 1 MB, including new segments. With 64 areas the heap then stopped at about the first area + 63 MB.

**Change.** Two limits instead of one:
- **`heap_max_ok`**, learnt from every area as before, caps only fixed-base requests. There it also keeps its "a refusal at or below this means the space is taken" shortcut.
- **`heap_max_free`**, learnt only where RISC OS chose the base, caps those requests. An older RISC OS that refuses large maxima is therefore not asked for 128 MB again for every new segment.
- Both are learnt only from areas that are kept.

**Peer review.** The first version simply learnt nothing at fixed bases. On an older RISC OS that refuses big maxima, every chained area then halved from 128 MB again. That took 49 `OS_DynamicArea 0` calls for 40 × 512 KB, against 16 before; the two limits restore 16.

**Verification.** New scenarios in `tests/emu/heap_test.py`:
- **The gap:** 8 MB areas, a 1 MB gap after the heap, then 100 MB in 512 KB blocks.
  - Before: 60 blocks failed, with areas capped at 1 MB.
  - Now: all succeed, and only the gap's own area is small.
- **The older RISC OS:** 40 × 512 KB with at most 20 calls (at most 45 with fixed bases refused too). The first version fails this check.

All 42 checks pass.
### F1. `fsync` on read-only files; `fdatasync` (`unix/sync.c`, `include/unistd.h`) - commit `751de68`

**Problem.** `fsync()` on a descriptor opened only for reading returned -1
with `EBADF`. glibc and the BSDs return 0.

**Evidence.** PhysFS 2.0.3 calls `fsync` before `close` and gives up if it
fails, so read-only files were never closed. Warzone 2100 reported "Error
closing config: Bad file descriptor", and then "This file is already open"
on every save.

**Change.** `fsync` returns 0 for such a descriptor. `fdatasync()` is added,
and is the same as `fsync` on RISC OS (OpenTTD and others had worked around
its absence).

**Effect.** Nothing that used to work behaves differently.

**Verification.** In use in the Warzone 2100 port. Pi test `FsyncRO` (not
yet run).

### X1. atexit handlers run with thread switching allowed (`stdlib/atexit.c`) - commit `7d875c1`

**Problem.** `__cxa_finalize` held off thread switching (`PTHREAD_UNSAFE`)
for its whole walk of the handler list. So atexit handlers and C++ static
destructors ran with switching blocked.

**Evidence.** Warzone 2100 aborted as it quit. The path was `exit` →
`__cxa_finalize` → `systemShutdown` → `SDL_WaitThread` → `pthread_join` →
`pthread_yield`, which reached `__pthread_fatal_error` because the switching
semaphore was set.

**Change.** Switching is held off only while the list is read and an entry is
marked as called. Handlers run with switching allowed. `exit()`'s own comment
already said handlers should not run with threads disabled.

**Effect.** A handler may wait for another thread.

**Verification.** In use in the Warzone 2100 port. Pi test `ExitJoin` (not
yet run).

### X2. `_exit` takes an exit code (`unix/unix.c`, `signal/post.c`, `sys/_syslib.s`, `incl-local/internal/unix.h`, `vscript`)

**Problem.** On the Pi 4 (rc6, 2026-10-01), `ForkOnly`'s child called
`_exit (3)` and its parent's `waitpid` got status 3: "killed by signal
3", not "exited with 3".

**Cause.** In GCCSDK UnixLib, `_exit`'s argument was a wait status (the
`<sys/wait.h>` encoding), because `exit`/`_Exit` and the signal code end
the process through it with an encoded status. POSIX `_exit` takes a
plain exit code, as `exit` does. So any program's `_exit (n)` for n from 1
to 126 ended as if killed by signal n (RISC OS return code 128 + n), and
`_exit (127)` looked like a stopped process. The usual caller is a
fork/vfork child after a failed exec, including UnixLib's own `system()`
and `popen()` (`_exit (EXIT_FAILURE)`).

**Change.** The old function is now the internal `__exit_status`, and
UnixLib's own callers that pass an encoded status (`_Exit`, the signal
code's default actions, the stack-overflow and fatal-error paths in
`_syslib.s`) call it. The public `_exit (status)` calls
`__exit_status (W_EXITCODE (status & 0xff, 0))`.

**Exit codes 128-255 (2026-10-04 audit and peer review).** `exit`/`_Exit`
kept only `& 0x7f` (upstream), so `exit (128)` reported success and
`exit (200)` 72, while `_exit` kept 8 bits. Now both keep the low 8 bits,
as POSIX has it, and a UnixLib parent's `waitpid` sees them (they go in
the process structure's 8-bit `return_code`). Only the code given to RISC
OS (`sul_exit`, Sys$ReturnCode) is limited to 127, because there bit 7
means a death by signal. `abort`'s fallback,
`system()` and `popen()` keep calling `_exit` and now get the exit code
they meant.

**What it means for programs.** `_exit (0)` is unchanged. A program
whose fork/vfork child calls `_exit (n)` now sees `WIFEXITED` and
`WEXITSTATUS == n` (0-255), as on other systems; Sys$ReturnCode is n, or
127 for n above 127.

**Verification.** Disassembly of `_exit` (shift left 8, mask, call
`__exit_status`). On RISC OS: `ForkOnly` and `ForkThreads` check the
fork child's `_exit (3)` with `WEXITSTATUS`; both PASS on a Pi 4 with
5.0.3.1-rc8.

### H1. `LLONG_MIN` has type `long long` (`include/limits.h`)

**Problem.** Reported by the GTK port (2026-10-03): harfbuzz 8.3.0's
`hb_integral_constant<signed long long, LLONG_MIN>` failed to compile
("narrowing conversion of '9223372036854775808' from 'long long unsigned
int'").

**Cause.** `LLONG_MIN` was `0x8000000000000000LL`. A hexadecimal constant
that doesn't fit `long long` has type `unsigned long long`, so `LLONG_MIN`
was a large positive number: in C, `LLONG_MIN < 0` was false and
`x < LLONG_MIN` compared as unsigned, silently.

**Change.** `#define LLONG_MIN (-LLONG_MAX - 1LL)`, as `LONG_LONG_MIN` two
lines above already was and as GCC's own `limits.h` does.

**Verification.** `tests/abi/check.sh` compiles static assertions on the
type, sign and value of the long long limits in C (`-std=c99`) and the
harfbuzz construct in C++; both fail with the old header.

### H2. `strnlen`, `strndup`, `stpcpy`, `stpncpy` declared for POSIX.1-2008 (`include/string.h`)

**Problem.** Reported by the GTK port (2026-11-02): Gnumeric 1.12.62's
plug-ins call `strnlen` with only `<string.h>` included, and failed to
compile with an implicit declaration. The port worked around it by
defining `_GNU_SOURCE`.

**Cause.** The four functions are in the library, but `string.h` declared
them only under `__USE_GNU` (`_GNU_SOURCE`). They are POSIX.1-2008 (XPG7)
functions, and glibc declares them by default and with
`_POSIX_C_SOURCE 200809L` or `_XOPEN_SOURCE 700` as well.

**Change.** Their guards are now `#if defined __USE_XOPEN2K8 || defined
__USE_GNU`, as in glibc. `strsignal` was already declared unconditionally,
and `strchrnul` (GNU only) is unchanged.

**Compatibility.** Header only; the library is unchanged.
- The preprocessed header was compared, old against new, in 17 modes. The
  four declarations are added in the default mode, gnu99, gnu11,
  `_POSIX_C_SOURCE=200809L`, `_XOPEN_SOURCE=700`, `_BSD_SOURCE` and
  `_DEFAULT_SOURCE`; in every mode nothing else changes. Strict
  c99/c11/ansi, POSIX 2001, XOPEN 600, `_GNU_SOURCE` and C++ (g++ always
  defines `_GNU_SOURCE`) see exactly the same header as before.
  (This `features.h` doesn't know `_DEFAULT_SOURCE`; defining it alone is
  the same as the default mode.)
- With `__TARGET_SCL__`, `stpcpy` and `stpncpy` are now declared in the
  default mode too: unlike `strnlen` and `strndup` they were never inside
  `#ifndef __TARGET_SCL__`. Both are built for the SCL library as well
  (`string_src` in `Makefile.am`), so that is safe.
- A program that defines its own `strnlen` with the standard prototype
  still compiles with `-Wall -Werror` and links (`strnlen` and `strndup`
  are weak in the library). One with a different prototype would now get
  a conflicting-types error in the default mode, as it would with glibc.
  No such definition or `#define` was found in the sources of the ports in
  `RiscOS/` (including OpenTTD and riscos-mesa).
- The library, which is built with `_GNU_SOURCE`, compiles to identical
  code: all 902 objects match 5.0.3.4-rc4.

**Verification.** Peer-reviewed. `tests/abi/check.sh` step 7 compiles a
program calling all four with `-Werror=implicit-function-declaration` and links it, and a
strict `-std=c99 -Wall -Werror` program with its own static `strnlen`. The
first fails with the old header.

### H3. `mkdtemp` (new `stdlib/mkdtemp.c`, `include/stdlib.h`, `Makefile.am`) - commit `5edae6c`

POSIX.1-2008 `mkdtemp` was missing. `mktemp` picks a name and `mkdir`
makes it with mode 0700; EEXIST means try again (up to 100 times); a
template not ending in XXXXXX is EINVAL. Declared for `_GNU_SOURCE`,
X/Open and POSIX.1-2008 (the review added the last). From riscos-unixlib-web (the web browser's private copy of this library), where it has run in the WebKit port on the owner's Pi 4 since W5. A
program with its own `mkdtemp` (gnulib) keeps it: the library's is linked
only when nothing else defines it. New interface: libtool 10:0:5.
**Verification.** Peer-reviewed. Host test `tests/host/mkdtemp` (8
checks); Pi test `SockPair`.

### H4. `long double` maths declared, `wchar_t`'s limits, `fileno` in C++ (`include/math.h`, `complex.h`, `stdint.h`, `bits/wchar.h`, `stdio.h`) - commit `660b2b1`

**Problem.** Reported by the SolveSpace and CuraEngine ports (`CuraEngine/handoffs/2026-11-27-unixlib-header-gaps-from-solvespace-curaengine.md`), which worked round all three in a header of their own:
- **Long double functions undeclared.** `fabsl`, `sqrtl` and the rest weren't declared, though the library defines every one as an alias of the `double` function (`long double` is `double` on this target). `features.h` defines `__NO_LONG_DOUBLE_MATH`, and that hid the declarations. Eigen 3.4 calls `fabsl`.
- **`WCHAR_MIN` and `WCHAR_MAX` wrong.** They were -2^31 and 2^31-1, but GCC's `wchar_t` on ARM is `unsigned int`. Boost's `integer_traits<wchar_t>` failed to compile (a narrowing conversion).
- **`fileno` a macro in C++.** `fileno (f)` was a function-like macro, so C++'s `::fileno (f)` didn't compile (spdlog).

**Change.**
- **math.h and complex.h:** the `l` declarations are made for programs. They stay hidden while building UnixLib itself (`NO_LONG_DOUBLE`, whose aliases are made from the `double` functions) and for SCL programs (libscl has none of them). `HUGE_VALL` is defined as `((long double) HUGE_VAL)`.
- **stdint.h and bits/wchar.h:** `WCHAR_MIN`/`WCHAR_MAX` are the compiler's `__WCHAR_MIN__`/`__WCHAR_MAX__` (0 and 0xffffffff, `unsigned int`) when it gives them; otherwise the old values.
- **stdio.h:** the `fileno` macro is for C only. In C++ the function is called: the same answer for a valid stream, and -1 (EINVAL) for an invalid one.
- **The library is unchanged** (same objects); headers only.
- **For ports:** a port that defines its own `static long double fabsl` (a common work-round) now gets "static declaration follows non-static". Remove the work-round, or define `NO_LONG_DOUBLE` for the old headers.
- **Not changed:** libstdc++'s `std::fabsl` etc. stay undeclared (its `<cmath>` leaves them out while `__NO_LONG_DOUBLE_MATH` is defined); `::fabsl` and `std::fabs (long double)` both work.

**Verification.**
- **Peer-reviewed.** No defects. It added the SCL guard and the note to ports. It also confirmed:
  - all 97 public `l` names are in the library;
  - libstdc++'s `<cmath>`, `<complex>`, `<valarray>` and `<random>` compile from C++98 to C++20;
  - GCC's `tgmath.h` works with `long double`.
- **New `make check` item** (`tests/abi/h4.c`, `h4.cc`): fails with the old headers, passes with the new.
- **Pi 4 (native RISC OS 5.30):** a C and a C++ program built with the new headers link, and give `fabsl`, `sqrtl`, `powl`, `cabsl`, `std::abs (complex<long double>)`, `::fileno` and the `wchar_t` limits right.

### M1. `rename()` and file types (`stdio/rename.c`)

**Problem.** Reported by the GTK port (2026-11-03, RISC OS 5.31-6 test
bed): Claws Mail couldn't save its folder list. It renames
`folderlist.xml` to `folderlist.xml.bak` first, and `rename()` failed with
"No such file or directory" although the file existed. The file was Text
(&FFF). Without MimeMap (no desktop) the same rename worked.

**Cause.** `__riscosify_std()` returns a type for the name, and in the
desktop that includes MimeMap's guess for the extension (&F80 for
`.xml`). `rename()` (unchanged from GCCSDK) said ENOENT when that type
differed from the file's real one, and ENOTDIR when renaming a directory
to any name MimeMap knows. So any file whose type isn't the one MimeMap
gives its extension (a `.xml`, `.html` or `.csv` left as Text or Data by
a copy, another program or the Filer), and any directory with such an
extension, couldn't be renamed. `stat()` and `open()` already avoid this:
`get_attrs` (`common/objattr.c`) gets the name's type with
`__RISCOSIFY_FILETYPE_NOT_SET`, so only a stated `,xyz` counts.

**Change.**
- The "doesn't exist" and ENOTDIR checks use only a type the name states
  (`,xyz` with `__RISCOSIFY_FILETYPE_EXT`), from a second `__riscosify()`
  call with `__RISCOSIFY_FILETYPE_NOT_SET`, and the first only for files
  (and image files the imagefs feature treats as files), as `get_attrs`
  does.
- The type written to the renamed file: when the old name implies no
  type, or the type the file already has, the old rule applies (it gets
  the new name's type if that's different). A file whose type isn't its
  name's (these used to fail) keeps its type, and an untyped file keeps
  its load and execution addresses, unless the new name states a type.
- No type is ever written to a directory.

**Compatibility.** Every rename the old code accepted gives the same
result and the same type; the cases that change all failed before with
ENOENT or ENOTDIR (checked by running the new test against the old code:
all 19 differences are such errors). The error for a stated `,xyz` that
doesn't match stays ENOENT, as with `stat()` and `open()`: in UnixLib's
view `data,ffd` and `data,fff` are different names. Only `rename.o`
changes in the library. Two extra name translations per call (no
directories are created by them).

**Verification.** Peer-reviewed in two rounds; the review added the type
rule (the first version would have retyped Data and untyped files) and
the image-file check. New host test `tests/host/rename` (60 checks): the
real `rename.c` and `riscosify.c` over a fake filing system and MimeMap,
with `__riscosify_control` 0, `FILETYPE_EXT`, `FFF_EXT`, `NOT_SET` and
`NO_PROCESS`; Text/Data/untyped files, directories, an image file,
suffix swapping and replacing an existing file. The old code fails 19.
Pi test `Rename` (in the desktop): passes on a Pi 4 (2026-11-03). On
RISC OS 5.31-6 (the RISC OS for Linux test bed), riscos-gtk's test
program renames its Text `folderlist.xml`, and Claws Mail linked with
5.0.3.5-rc1 saves its folder list; both failed before.

### M2. lseek past the end of a file (`unix/dev.c`, `sys/exec.c`, `sys/vfork.c`, `unix/ul_open.c`) - commit `ae66e1a`

**Problem.** Reported by the Web Browser (2026-11-11, Pi 4, RISC OS 5.31,
SDFS): Strada's SQLite databases were "not a database". SQLite reads 16
bytes at offset 24 of a new, empty database file to see whether it is
empty; afterwards the file was 24 zero bytes, which isn't a database.

**Cause.** `lseek` set the position with OS_Args 1, and on RISC OS setting
a file pointer past the extent extends the file at once, filling the gap
with zeros. POSIX lseek doesn't change the file: a read there gives end of
file, and only a write fills the gap.

**Change.**
- A position past the extent is only remembered, in a table by RISC OS
  file handle (256 entries, static in `unix/dev.c`; not in the fd handle
  structure, whose size SharedUnixLibrary fixes). dup'd fds share the
  handle and so the position, as in POSIX. Handles of 256 or more work as
  before.
- `lseek` and `lseek64`: SEEK_SET, SEEK_END and SEEK_CUR past the extent
  remember the position (one extra OS_Args 2 per seek); SEEK_CUR counts
  from a remembered position. Inside the file, the pointer is set as
  before. Negative 32-bit results go to the OS as before.
- `read`: end of file while the position is at or past the extent; if
  the file has grown past it, the pointer is set and the read goes on.
- `write`: the pointer is set first, so the OS makes the gap of zeros,
  as a POSIX write does.
- The position is forgotten only once the pointer is set: a failed SWI (a
  full disc, say) leaves it, so a failed lseek or write doesn't move it.
- `open`, the last `close`, `__open_fh` and vfork's reopen of stdout
  forget any entry for their handle.
- Before exec, remembered positions are set as file pointers (extending
  the files, as before), since a child shares the RISC OS handles.

**Compatibility.** No change for positions inside a file, for pipes,
ttys or sockets, or for O_APPEND (it seeks to the extent, which isn't
past it). `fstat` now gives the real size after such a seek. Code that
uses the RISC OS handle behind a UnixLib fd directly (OS_Args 0, OS_GBPB)
sees the old pointer after a seek past the end. Same as the Web
Browser's W28, done differently (also covering read-only files and exec).

**Verification.** Peer-reviewed; the review added the failed-SWI rule,
the exec flush and the extra forgets. Emulator test `fdop_test` (14 new
checks over a fake file that extends on OS_Args 1 as RISC OS does): seek
24 in an empty file, read, SEEK_CUR, write, SEEK_END, a file growing past
the position, a full disc, the exec flush, close. Pi test `LSeek`: every check ok and PASS on the
owner's Pi (native RISC OS, 5.0.3.9-rc1, 2026-11-11).

### M3. memcpy and setjmp touch fresh pages before 64-byte VFP transfers (`string/_memcpymove-v7l.s`, `sys/_jmp.s`, new `incl-local/internal/firsttouch.s`) - commit `32616df`

**Problem.** Reported by riscos-mesa (2026-11-25), on a Pi 4 with RISC OS 5.31 and ARMEABISupport 1.08:
- About 4 runs in 30 of a GL test died at start-up with "Fatal signal received: EMT trap. Unixlib detected that ARMEABISupport could not handle an abort".
- Each was at Mesa's first shader compile. The backtraces stop in `blake3_compress_subtree_wide` (which calls memcpy and memset) and in `ttn_compile_init`, about 8 KB down the main stack.

**The cause.**
- ARMEABISupport maps a stack page in only when it is first touched. (So is an mmap page given back with `madvise` `MADV_DONTNEED`/`MADV_FREE`. Ordinary mmap memory is claimed and mapped when it is allocated. malloc's memory is all in its heap, a dynamic area mapped as it grows: in the EABI build malloc doesn't use mmap at all, `DEFAULT_MMAP_MAX` 0 in `stdlib/alloc.c`.)
- With 1.07 and later on a kernel with AbortTrap, it then completes the access that touched the page by copying the data itself.
- Its copy (`aborttrap_handler__storeop`/`__loadop` in `abort-asm.s`) has a table of 15 words, so it handles at most 60 bytes. A longer transfer jumps outside the table: in SVC mode, the program dies with an abort or with "could not handle an abort".
- **memcpy, memmove and mempcpy** of 64 bytes or more move 64 bytes at a time with `VLDM`/`VSTM {d0-d7}` (ROOL's arm-mem code). So whenever such an instruction was the first touch of a page, the program died.
- **setjmp's** `VSTMIA {d8-d15}` is 64 bytes too.

**Measured on the Pi** (`stkprobe`: a single instruction as the first touch of a page 256 KB down a new thread's stack, library 5.0.3.11-rc7):

| First touch | Result |
|---|---|
| `STR`, `STM`, `STRD`, `LDR` | survives |
| `VSTR`, `VLDR` | survives |
| `VSTM` of 32 bytes | survives |
| `VSTM` of 60 bytes (`{s0-s14}`) | survives |
| NEON `VST1`/`VLD1` of 16 bytes | survives |
| memset of 64 bytes | survives |
| `VSTM {d0-d7}` (64 bytes) | Segmentation fault in SVC mode inside ARMEABISupport, r4 = 64 |
| memcpy of 64 bytes | Segmentation fault in SVC mode inside ARMEABISupport, r4 = 64 |

**Change.**
- **memcpy, memmove and mempcpy, for 64 bytes or more:** first one ARM `LDRB` of the first and the last byte of the destination and of the source. Beyond 4 KB, also one of every page in between.
- **setjmp:** an `LDRB` of both ends of the 64 bytes it is about to store with `VSTMIA`.
- **How this fixes it:** an ordinary load maps the page in the usual way, so the 64-byte transfer finds it mapped.
- **Loads only:** nothing is written, so another thread's data can't be overwritten.
- **Only the blocks' own pages are touched,** so nothing faults that the copy itself wouldn't. The loop works out the last page from the block's last byte, so it can't wrap at the top of memory.
- **Left unchanged:**
  - copies under 64 bytes, whose largest transfer is 32 bytes;
  - memcpy's own `VPUSH {d8-d9}` (16 bytes);
  - memset, which stores 32 bytes at a time.

**Cost.**
- Copies under 64 bytes: 2 instructions more.
- Longer copies: about 10 more. In the emulator that is 79 -> 89 instructions for 64 bytes, and 391 -> 401 for 4 KB.

**Not covered.** GCC saves `d8-d15` with a 64-byte `VPUSH` in the prologue of functions that use them. If that push is the first touch of a stack page, the same failure follows, in any program and with any UnixLib. Only ARMEABISupport can fix that (a copy of any length), or a stack committed in advance (riscos-unixlib-web W1/W14).

**Verification.**
- **Peer-reviewed.** The review's register harness also checked r4-r11, d8-d15 and sp after every call: 24548 checks.
- **Emulator test `tests/emu/memtouch_test.py`** (14116 checks), on the built library:
  - results for sizes 0-299 and up to 20000 at many alignments, with memmove and bcopy overlapping both ways;
  - blocks flush against unmapped memory;
  - pages mapped on first touch, where a first touch by an instruction moving more than 60 bytes is refused, as ARMEABISupport does, for memcpy into and out of fresh pages, memmove, bcopy, memset and setjmp.
  - The 5.0.3.11-rc7 library fails the fresh-page part (memcpy of 64 bytes and more, setjmp) and the bcopy part.
- **Pi test `FirstTouch`** (`tests/riscos/ftouchtest.c`):
  - memcpy, memmove, memset, mempcpy and bcopy into fresh stack pages of a thread with a 4 MB stack, for 1 to 9000 bytes at four offsets in the page, and reading out of fresh pages;
  - new anonymous mmap memory (mapped at mmap time, so a check that nothing changed there);
  - setjmp with its jmp_buf running into a fresh page.
  - The first version (stack pages only) passed on the owner's Pi 4 with this change: 232 checks.

### B2. bcopy copies the right way (`string/_memcpymove-v7l.s`) - commit `d32060c`

**Problem.**
- **The bug:** in the EABI build, `bcopy (src, dest, n)` was a second name for `memcpy (dest, src, n)`. It copied from its second argument to its first, the wrong way, and didn't allow the blocks to overlap.
- **Where it came from:** GCCSDK's `_memcpymove-v7l.s`. The non-EABI `_memcpy.s` always swapped the arguments.
- **Found** while working on M3.

**Change.** bcopy swaps its first two arguments and goes to memmove.

**Verification.** `tests/emu/memtouch_test.py` checks bcopy against the expected copy, overlapping both ways (the old one fails). The Pi test `FirstTouch` checks the same on the Pi.

### D2. `.data` in the assembler files is word aligned (`common/_exist.s`, `common/_riscosify.s`, `crt/crt0.s`, `crt/gcrt0.s`, `gcccompat/_eh_support.s`, `gmon/_profile.s`, `signal/_signal.s`, `sys/_syslib.s`; new `tools/check-data-align.py`; `tests/check.sh`, `tools/make-release.sh`) - commit `4d8d2e7`

**Problem.**
- **The cause:** 13 `.data` lines in 8 assembler files switched to `.data` with no alignment.
- **Which objects:** in `_exist.o` (4 bytes), `_riscosify.o` (4), `_profile.o` (8), `_signal.o` (524), `crt0.o` and `gcrt0.o` (52 each), nothing aligned the section later. Their `.data` had `sh_addralign` 1, so the linker could put it at any byte.
- **The effect:** on a Pi with alignment exceptions on (the RISC OS 5 default), a word load from such data aborts.
  - In Groove 0.2 to 0.4.2, `__riscosify_control_internal` landed at an address ending in 6, and UnixLib's start-up (`__get_riscosify_control`) aborted before `main`. Geofrey Baxendale reported it on the ROOL forum, and the Groove port found the cause. YTDL was hit too.
  - RISC OS on Linux doesn't check alignment, so it never showed there.
- **Why it went unfixed:** riscos-crossdev 1.13 adds the alignment with a `sed` at build time. riscos-crossdev asked for the fix in the sources on 2026-11-21, but 5.0.3.10 and 5.0.3.11 went out without it. A port linking the released `libunixlib.a` directly lost crossdev's fix. riscos-reeledit and Groove found it again in 5.0.3.11.

**Change.**
- **The fix:** a `.balign 4` follows each of the 13 bare `.data` lines, exactly what crossdev's `sed` does. It's padding only.
  - Checked against the previous build with `objdump -dr`: every object's code and relocations are the same, and so is its data.
  - Only the alignment of those six `.data` sections changes, from 1 to 4.
- **The check:** riscos-crossdev's `checks/check-data-align.py` (MIT, by the same owner) is now `tools/check-data-align.py`. It runs on `libunixlib.a`, `crt0.o` and `gcrt0.o`:
  - in `tests/check.sh`;
  - in `make release`, which fails if any writable data section of 4 bytes or more is aligned below 4.
- **Already aligned:** the `.bss` sections in `sys/_vfork.s` and `sys/_syslib.s` (`.align` after `.section ".bss"`) and the SCL chunk stubs.

**Verification.**
- `check-data-align.py` reports `ok` for the new `libunixlib.a`, `crt0.o` and `gcrt0.o`.
- It reports the four objects and `crt0.o`/`gcrt0.o` as wrong for 5.0.3.11.

### N1. `getservbyname_r`, `getservbyport_r`, `getservent_r` (new `netlib/getserv_r.c`, `Makefile.am`)

**Problem.** Reported by the GTK port (2026-10-03): `<netdb.h>` declared the
reentrant service lookups but the library didn't define them. GLib 2.80's
meson check only compiles, so it took `getservbyname_r` as present and the
link failed.

**Change.** The three functions call `getservbyname`, `getservbyport` and
`getservent` with thread switching held off (`PTHREAD_UNSAFE`) and copy the
result (name, protocol, alias array and strings) into the caller's buffer,
pointer-aligned. As glibc: 0 with `*result` set; 0 with `*result` NULL if
there's no such service; `ERANGE` if the buffer is too small.
`getservent_r` isn't in the SharedCLibrary build (there's no `getservent`
there).

**Verification.** `tests/host/getserv` (13 checks): the copy, aliases, an
odd buffer address, not found, too small, the exact size and one byte short.

### E1. eventfd's counter is updated with thread switching held off; blocking reads work with threads (`unix/eventfd.c`)

**Problem.** Reported by the GTK port (2026-10-03), from reading the code:
GLib wakes its main loop through an eventfd, written from other threads.

**Cause.** As first described (5.0.3.2-rc1): `__eventfd_write` and
`__eventfd_read` load the 64-bit counter, work out the new value and store
it, and a thread switch in between would lose an update. **Corrected by
the 2026-10-04 audit:** `read()` (`PTHREAD_UNSAFE_CANCELLATION`) and
`write()` (`__pthread_disable_ints`, `ul_write.c`) both hold switching off
for the whole call, so that race wasn't real for them; the lock only
nests there. `select()` did read the counter unprotected (two words on
ARM), and that one is real.

**Second problem, found on the Pi with 5.0.3.2-rc1.** A blocking read
of a zero counter (`EventFD`) stopped with "EMT - pthread_yield called
with context switching disabled". It waited with `pthread_yield ()`, but
`read()` holds switching off, so a blocking eventfd read never worked with
threads running (the GCCSDK code has the same fault). A blocking
`writev()` would do the same.

**Change.** The load, check and store are done between
`__pthread_disable_ints ()` and `__pthread_enable_ints ()` once threads are
running, as `malloc` does, and released before waiting. `select()` reads
the counter under the hold. In rc2 a blocking wait released one level of
the caller's hold around `pthread_yield ()` and put back the hold's
return address (`__ul_global.pthread_return_address`, a single global
another thread's `PTHREAD_UNSAFE` call replaces). Since 5.0.3.3-rc1 the
wait is `__pthread_held_wait` (Y1): it's a cancellation point, and when
the hold is nested (a write through `fwrite`, 2 deep; `fread` → `read` is
only 1 deep) or in a signal handler, the call fails with `EAGAIN` instead
of yielding (fatal) or spinning for ever. No change to
the device handle or the counter's storage.

**Verification.** `tests/host/eventfd` (38 checks since Y1) models the work
semaphore: read, write and select take the hold and release it, it's never
held across `pthread_yield ()`, and none is taken before threads start. A
blocking read and write called as `read()`/`writev()` call them (hold
already taken) release it to yield and get back the same semaphore and
return address after another thread replaced it. Plus the semantics
(semaphore mode, `EAGAIN`, `EINVAL`, a blocking read woken by a write, a
blocking write woken by a read). The first version fails 3 checks; the
original, more. On RISC OS, `EventFD` (`tests/riscos/efdtest.c`) has two
threads write for about 10 seconds while the main thread reads, checks
every write is counted once, then does a blocking read woken by another
thread. With rc1 its blocking read hit the EMT above; with rc2 it
passes on a Pi 4 (2026-10-03). riscos-gtk's GTKTest 0.5 (GLib's eventfd
wake-up with a thread pool and GIO workers) passes glibtest 29/29 on the
Pi with rc2.

### Y1. Waiting for another thread inside a held call (new `pthread/heldwait.c`; `sound/dsp.c`, `sound/midi.c`, `unix/eventfd.c`)

**Problem.** Found by the 2026-10-04 code audit.
- **`/dev/dsp`:** a blocking write through stdio (`fwrite`, `fputc`, `fflush`) in a threaded program stopped with "pthread_yield called with context switching disabled" on the first full queue, on both back ends.
- **`/dev/midi`:** the S11 wait for a full MIDISynth never yielded, so the program's other threads stopped for up to 2 s.
- **eventfd:** E1's wait had the same problem for a blocking write through `fwrite`, and a blocking read couldn't be cancelled.

**Cause.** `write()` holds thread switching off (`__pthread_disable_ints`), and `read()`, `readv()`, `writev()` and stdio do (`PTHREAD_UNSAFE`). A yield with switching held off is a fatal error.
- `dsp.c` released one level and yielded. Through stdio the hold is 2 deep, so the yield was still fatal.
- `midi.c` yielded only with no hold at all, which `write()` never has.

**Change.** One helper, `__pthread_held_wait (cancel)`, used by all three waits:
- **threads not running:** returns 1 without yielding;
- **hold 0:** yields;
- **hold 1** (the call's own): released around the yield, then taken again with its return address put back;
- **hold 2 or more** (the caller is inside stdio or a lock), **or in a signal handler** (other threads mustn't run while `executing_signalhandler` is set): returns 0 without yielding.
- While the hold is released, `pthread_return_address` is empty, as `__UNIXLIB_PARANOID` builds check (peer review).

What the callers do:
- **`/dev/dsp` and `/dev/midi`:** with a nested hold they spin within their existing 2 s stall limits (the sound queue drains by interrupt). The DigitalRenderer write wait, which waited for ever, gets the same 2 s limit (`EIO`, or a short write).
- **eventfd:** with a nested hold the read or write fails with `EAGAIN` rather than spin with no other thread able to run. With `cancel` set the wait is a cancellation point (eventfd read and write).

**Known limits.**
- **`fread`:** nested `PTHREAD_UNSAFE` doesn't add to the hold, so `fread()` → `read()` is 1 deep, and the wait releases stdio's hold. Another thread could then use the same `FILE` while the first is part way through refilling it.
- **`pthread_exit` in a signal handler:** a thread that calls it (not async-signal-safe) leaves `executing_signalhandler` set, and from then on these waits refuse to yield.

**Verification.**
- `tests/host/heldwait` (16 checks): every hold depth, the return address (empty while released, put back after), a signal handler, and cancellation only with the hold released.
- The sound fakes now model the hold:
  - **dsp:** a blocking write with `write()`'s hold yields with it released; with a nested hold, no yield at all. The old code fails with 408 fatal yields.
  - **midi:** the blocking wait yields 3 times with `write()`'s hold. The old code yielded 0 times.
- **eventfd:** a nested hold gives `EAGAIN` with no yield, and the wait calls `pthread_testcancel`.
- Not yet run on RISC OS.

### N2. The services database: `strtok`, `getservent` and `getservent_r` (`netlib/ul_serv.c`, `netlib/getserv_r.c`, `vscript`)

**Problem.** Found by the 2026-10-04 audit (and while testing it).
1. **`strtok`:** N1's `getservbyname_r`, `getservbyport_r` and `getservent_r` call the old lookups, which parse each line with `strtok`.
   - That replaces the program's own `strtok` state, leaving it pointing into a dead stack frame.
   - A `strtok` loop that looked each token up got garbage after the first token (reproduced natively).
2. **`getservent()` (upstream):** it closed the file after every call unless `setservent(1)` had been called. The next call reopened it, so `getservent()` returned the first entry for ever, and no `getservent` or `getservent_r` loop ended.
3. **`getservent_r` didn't behave as glibc's:**
   - it returned 0 with `*result` NULL at the end of the file, where glibc gives `ENOENT`, so `while (getservent_r (...) == 0)` used NULL;
   - after `ERANGE` the entry was lost.
4. **Malformed lines (upstream):** a line with no port or protocol (blanks only, say) crashed the parser (`strdup (NULL)`).

**Change.**
- The parser uses `strtok_r`, and skips lines without a name, port and protocol.
- `getservent()` leaves the file open until `endservent()`, as glibc does. `getservbyname()` and `getservbyport()` still rewind, and close it unless `setservent(1)` was called.
- `getservent_r` returns `ENOENT` at the end, and sets `errno` to it, as glibc does.
- After `ERANGE`, `getservent_r` returns the same entry on the next call, unless the file has been read, rewound or closed since. A generation counter, `__servent_generation`, tracks that and is hidden by `vscript`.
- **Peer review:** `getservbyname()` and `getservbyport()` read their own stream (opened and closed each time), as glibc's do. They rewound and closed the one `getservent()` reads, so a walk that looked entries up as it went restarted for ever. `setservent(1)` therefore no longer affects them.
- **Out of memory:** the parser returns no entry with `errno` `ENOMEM`, instead of going on with NULLs or dropping aliases. `getservent_r` then returns `ENOMEM` rather than reporting the end of the file.

**Verification.** `tests/host/services` (31 checks) builds the real parser, readline and `_r` files against a test services file. It covers:
- a `strtok` loop calling `getservbyname_r`;
- aliases and lookup by port;
- a `getservent_r` walk that skips a blank and a broken line and ends with `ENOENT`;
- `ERANGE` followed by the same entry, but not after an intervening lookup;
- a `getservent()` walk that ends;
- a walk with a lookup on every step;
- `endservent()` dropping an entry kept after `ERANGE`;
- `errno`.

The old code crashes on the blank line.

### N3. `socketpair` works on RISC OS's Internet stack (`netlib/ul_socketpair.c`) - commit `eeb9813`

**Problem.** It bound a listener to 0.0.0.0, connected to that from a
non-blocking socket and gave up on EINPROGRESS (which a non-blocking
connect normally gives), so it never worked.

**Change.** A listener on 127.0.0.1, a non-blocking connect, accept, then
the client's side checked (writable, SO_ERROR); both ends blocking again,
with TCP_NODELAY. Each wait is at most 5 s (ETIMEDOUT). The accepted
connection must be from our client's port. Only SOCK_STREAM
(EOPNOTSUPP otherwise); AF_INET and AF_UNIX (RISC OS has no Unix domain
sockets, so AF_UNIX gets loopback TCP too); other families EAFNOSUPPORT.
From riscos-unixlib-web (the web browser's private copy of this library), where it has run in the WebKit port on the owner's Pi 4 since W8 (2026-10-22); the review added the accept timeout, the
port check and TCP_NODELAY, which are new here.

**Compatibility.** `socketpair` used to fail every time, so programs that
fall back to pipes on failure now get a socket pair. One passing
descriptors over it (SCM_RIGHTS) would fail later instead. **Verification.**
Peer-reviewed. Host test `tests/host/socketpair` (on Linux's stack); Pi
test `SockPair` (to run).

### P1. `sched_get_priority_min` / `sched_get_priority_max` (new `sched/sched_prio.c`, `include/sched.h`) - commit `04408eb`

**Problem.** UnixLib has `pthread_setschedparam`, so OpenAL Soft's CMake check
turns on its real-time priority code. That code then calls
`sched_get_priority_min(SCHED_RR)`, which didn't exist, so it failed to link
(riscos-mesa).

**Change.** Both functions exist and are declared in `<sched.h>`. UnixLib's
scheduler is a round robin that ignores priorities, so every known policy has
the single priority 0. An unknown policy gives -1 with `EINVAL`.

**Verification.** Pi test `Sched` (not yet run).

### P2. `pthread_setschedparam` (`pthread/schedparam.c`, `pthread/newnode.c`) - commit `145ee8a`

**Problem.**
- The policy check was written with `||`, so every policy failed with
  `EINVAL` and the function never did anything.
- New threads' policy and priority were never initialised, so
  `pthread_getschedparam` returned leftover heap contents.

**Change.**
- `SCHED_OTHER` with priority 0 is accepted and recorded.
- `SCHED_FIFO`, `SCHED_RR` and `SCHED_SPORADIC` fail with `ENOTSUP`, as
  POSIX allows, since the scheduler doesn't have them.
- Anything else gives `EINVAL`.
- New threads start as `SCHED_OTHER`, priority 0.

**Effect.** Callers that asked for `SCHED_RR` (OpenAL) got an error before
and still do; it is now the right error.

**Verification.** Pi test `Sched` (not yet run).

### P6. Thread scope, scheduling inheritance and policy attributes (`include/pthread.h`, `pthread/attrsched.c` (new), `Makefile.am`)

**Problem.** Reported by riscos-reeledit (2026-10-20): MLT's
`mlt_consumer.c` didn't compile, because `PTHREAD_SCOPE_SYSTEM` and
`PTHREAD_EXPLICIT_SCHED` were undeclared, and so were
`pthread_attr_setscope`, `pthread_attr_setinheritsched` and
`pthread_attr_setschedpolicy`. All are POSIX (Thread Execution
Scheduling), and other ported code that sets thread priorities uses them.

**Change.**
- `<pthread.h>` defines `PTHREAD_SCOPE_SYSTEM` (0), `PTHREAD_SCOPE_PROCESS`
  (1), `PTHREAD_INHERIT_SCHED` (0) and `PTHREAD_EXPLICIT_SCHED` (1), with
  glibc's values.
- It declares the three set functions and their get functions, which are
  defined in a new file, `pthread/attrsched.c`. They aren't in `attr.c`,
  `pthread_attr_init`'s object, so a program that defines one of them
  itself still links with the static library.
- UnixLib's threads have one scope and no scheduling policies, and
  `pthread_attr_t` has no room for these settings (its layout is public,
  so it isn't changed).
- So the set functions accept the values POSIX defines (`SCHED_OTHER`,
  `SCHED_FIFO` and `SCHED_RR` for the policy), give `EINVAL` for anything
  else, and change nothing. The one exception is process scope: it is
  valid but isn't what UnixLib's threads have, so it gives `ENOTSUP`, as
  glibc and musl do.
- The get functions give what UnixLib does: system scope, inherited
  scheduling and `SCHED_OTHER`.

**Compatibility.** New functions and macros only; the library's libtool
interface number goes up. Code that defined these itself (riscos-reeledit's
`build/riscos-compat.h` checks `#ifndef PTHREAD_SCOPE_SYSTEM`) keeps
compiling, because the constants are macros.

**Verification.** `tests/abi/check.sh` step 6 compiles MLT-style use of
all six functions with implicit declarations as errors, and links it with
the library. It also links a program that defines its own
`pthread_attr_setinheritsched`. Peer-reviewed; the review's two
suggestions (`ENOTSUP` for process scope, a file of their own) are
applied. Not yet run on RISC OS, though there's nothing to see there: the
functions only check their arguments.

### P7. Semaphores: `sem_wait` blocks, `sem_timedwait`, `sem_post` in a signal handler (`pthread/sem.c`, `include/semaphore.h`)

**Problem.** Reported by riscos-mesa (2026-11-03):
- `sem_timedwait` was a stub that always failed with ENOSYS. SDL 2's
  configure only link-tests it, so `SDL_SemWaitTimeout` failed at once and
  SDL's timer thread never slept.
- `sem_wait` never blocked. It only queued itself when the queue was
  already non-empty, so no waiter was ever queued; every waiter polled
  with `pthread_yield`, using processor time, and each call leaked an
  unchecked `malloc`.
- Found here: `sem_post` always called `pthread_yield`, so a `sem_post`
  from a signal handler (async-signal-safe in POSIX) stopped the program
  with "pthread_yield called with context switching disabled".

**Change.** A new implementation, not riscos-gcc16's (P5 of the withdrawn
5.0.3.4-rc1, which kept a mutex and condition variable in a heap block):
- Waiters are queued the way condition-variable waiters are: linked
  through `nextwait`, in `STATE_COND_TIMED_WAIT`, with `thread->cond`
  pointing at `usem_waiters` viewed as a `pthread_cond_t`'s `waiting`
  member. The context switcher's timeout code (`pthread/context.c`) and
  fork's clean-up of waiters (`sys/vfork.c`) use only that member, so
  they work unchanged; static assertions check the layout. `sem_t`
  doesn't change.
- Every wait has a timeout: the deadline, or 10 cs, after which the
  waiter checks again. So a post from a signal handler or a pending
  cancellation is seen within 10 cs, and threads that all wait on
  semaphores never meet the "Deadlocked" error (the old polling never
  did either).
- `sem_timedwait` as in POSIX: a count above 0 is taken whatever `abstime`
  is; EINVAL for a bad `tv_nsec` only when it would wait; ETIMEDOUT once
  the CLOCK_REALTIME deadline has passed (centisecond resolution, never
  early); a cancellation point. Declared in `<semaphore.h>` under
  `__USE_XOPEN2K`, with `struct timespec`, as glibc does.
- The count is changed atomically (LDREX/STREX in the EABI build,
  `__atomic_modify` otherwise) and taken with a compare-and-swap. A
  `sem_post` in a signal handler only adds to the count: a handler can
  interrupt a thread in the middle of a queue change, so it never touches
  the queue, and it doesn't yield. Elsewhere `sem_post` wakes the first
  waiter and yields only where that's allowed.
- `sem_wait` with context switching held off (or in a handler) can't end,
  and still stops with the old fatal error; `sem_timedwait` there checks
  until its deadline. Without the thread system both poll, as before:
  only a signal handler can post.
- Nothing is allocated.

**Compatibility.** No layout or prototype changes; programs that call
these functions need relinking. Behaviour changes: `sem_timedwait` works
instead of failing with ENOSYS; `sem_wait` sleeps instead of polling;
`sem_post` from a handler works. A waiter that wakes to recheck goes to
the back of the queue, so waiters aren't strictly first come, first
served (POSIX doesn't require it), and `sem_destroy`'s EBUSY can miss a
waiter for that moment (destroying a semaphore with waiters is undefined
anyway). `<semaphore.h>` in POSIX 2001 and later modes now declares
`sem_timedwait` and defines `struct timespec`; strict C modes, POSIX
1990/XPG5 and C++ see the same header as before (checked by preprocessing
in each). The generated `unixlib/stubs.h` no longer has
`__stub_sem_timedwait`. Only `sem.o` changes in the library.

**Verification.** Peer-reviewed in two rounds by two reviewers; the
reviews added the signal-handler rules, the compare-and-swap, a timeout
1 cs early to match the switcher's `>`, and kept the fatal error. New host
test `tests/host/sem` (41 checks: the real `sem.c` with a simulated clock
and a model of the context switcher's timed waits; timeouts, wake-ups,
past deadlines, EINVAL, rechecks, FIFO at the head, handler posts, no
thread system, 100000 waits and posts, and no `malloc` in `sem.o`). New Pi
test `Sem`: passes on native RISC OS 5.31 (2026-11-03). The 200 ms timeout
ended after 193 ms on the monotonic clock: the CLOCK_REALTIME deadline is
made from a centisecond reading, so it can be up to 10 ms short; the wait
never ends before it. A post woke a waiter at 109 ms (posted at 100 ms);
the main thread ran at full speed with a thread in `sem_wait`; 100000
waits and posts took 363 ms; a SIGALRM handler's post ended a wait with
every thread waiting (396 ms). riscos-mesa's SDL and OpenAL tests are to
follow.

### P8. `pthread_rwlock_init` no longer says EBUSY (`pthread/rwlock.c`) - commit `66f2a07`

**Problem.** GLib's `g_rw_lock` aborts when `pthread_rwlock_init` fails,
and UnixLib failed it with EBUSY whenever the memory's type word read like
a lock already: memory from malloc often holds a freed lock's words.

**Change.** The check is gone (POSIX leaves initialising a lock twice
undefined and EBUSY optional). It now matches `pthread_mutex_init`, which
never had one. From riscos-unixlib-web (the web browser's private copy of this library), where it has run in the WebKit port on the owner's Pi 4 since W11 (2026-11-01).

**Compatibility.** Re-initialising a lock that is in use drops its
waiters instead of EBUSY (undefined in POSIX); nothing in UnixLib relied on
EBUSY. **Verification.** Peer-reviewed. Pi test `RwLock`.

### P9. `pthread_suspend_thread` really stops the thread (`pthread/context.c`, `include/pthread.h`) - commit `e635a10`

**Problem.** The scheduler's `continue` for a suspended thread went to the
do-while's test, which looked only at the state, so a suspended thread
(still running) was scheduled anyway; GCCSDK's UnixLib has the same bug.

**Change.** The loop's test checks `suspended` too. `<pthread.h>` declares
`struct mcontext` at file scope, so `pthread_get_thread_registers` takes
the same type as `<ucontext.h>`'s `mcontext_t` (no warning). From riscos-unixlib-web (the web browser's private copy of this library), where it has run in the WebKit port on the owner's Pi 4 since W3
(WebKit's garbage collector, 2026-10-21).

**Compatibility.** Programs that never suspend are unchanged (the flag is
always 0). A program that suspends a thread and then waits for something
only that thread can do now gets the scheduler's "Deadlocked" error
instead of the thread carrying on; a suspended thread in a timed wait
times out only once resumed. **Verification.** Peer-reviewed. Pi test
`Suspend`.

### P10. `pthread_mutex_lock` and `pthread_mutex_unlock`: a fast path for the common case (`pthread/mutex.c`) - commit `32ee6ee`

**Problem.** Every lock and unlock went through the general code in `pthread/lock.c`, which handles read/write locks, waiters and every mutex type. It held thread switching off with calls to `__pthread_disable_ints`/`__pthread_enable_ints`. A lock/unlock pair took 104 instructions in the emulator. C++ `std::mutex`, GLib and Mesa lock and unlock constantly, and malloc's lock does not use this code.

**Change.**
- **Lock:** if the mutex is free, take it while thread switching is held off. That means setting the owner to the running thread and adding one to the count, which is all `__pthread_lock_acquire` does for a free mutex of any type.
- **Unlock:** if this thread holds it once (count 1) and nobody is waiting, give it up while switching is held off: count 0, no owner. That is all `__pthread_lock_unlock` does in that case; there is nobody to wake, so there is no yield.
- **Everything else goes the old way,** and that code looks at the mutex again:
  - a mutex already held, by this thread or another;
  - a recursive count above 1;
  - waiters;
  - not the owner (`EPERM`);
  - a NULL or destroyed mutex.
- **Holding switching off** uses the operations of `pthread/_ints.s`, written in line: an exclusive increment and a plain decrement of the same semaphore. Compiler barriers keep the mutex's fields between them.
- **Unchanged:** read/write locks, `pthread_mutex_trylock`, and condition variables (which call `lock.c` directly).

**Performance.** Emulator: a lock/unlock pair takes 68 instructions (was 104).

**Verification.**
- **Peer-reviewed.** The review checked:
  - that the fast paths are exactly the general code's free and held-once cases for every mutex type;
  - that condition variables don't use the mutex's waiter list;
  - that the in-line semaphore code matches `_ints.s`, and nothing else can change the semaphore under it in a way the old code didn't already allow.
- **Pi test `LockKeys`** (`tests/riscos/locktest.c`):
  - 4 threads each lock, change a counter with a delay inside and unlock, 100000 times; the total must be exact;
  - recursive, error-checking and normal mutexes (counts, `EDEADLK`, `EBUSY`, `EPERM`, `EINVAL`);
  - a thread that blocks on a held mutex (checked to be on its waiting list) gets it when it is given up;
  - times.

### P11. `pthread_getspecific` remembers the last node and doesn't hold switching off (`pthread/key.c`, `pthread/keydest.c`, `pthread/newnode.c`, `incl-local/pthread.h`) - commit `dd47d06`

**Problem.** Every C++ `thread_local` and `__thread` variable is read through `pthread_getspecific`, because GCC here emulates TLS under one key. `pthread_getspecific` held thread switching off and searched the thread's list of key values, which `pthread_setspecific` adds to at the front. So the TLS key, set early, ends up behind every key the thread set later. In the emulator:

| Key | Instructions |
|---|---|
| set last | 49 |
| the first of 10 | 90 |

**Change.**
- **No switching held off:** only the thread itself changes its key list.
  - `pthread_setspecific` adds at the front of the running thread's list.
  - `__pthread_key_calldestructors` takes nodes off it as the thread exits.
  - `pthread_key_delete` frees only the global key record, and key ids are never reused.
  
  So the list is read without holding switching off: a switch can't change it under the reader.
- **The node found last is remembered** in the thread, in a new last field `key_cache` of `struct __pthread_thread`, and tried first.
  - It is cleared whenever `__pthread_key_calldestructors` frees a node, so a destructor calling `pthread_getspecific` never finds a freed one.
  - It is set to NULL when the thread record is made, the main thread's included.
- **The new field is internal:** nothing in assembler refers to it, since `asm_dec.s`'s offsets stop at `errbuf_valid`, and `pthread_t` is an opaque pointer.

**Performance.** Emulator: 14 instructions for a key remembered, whether it was set first or last (was 49 and 90).

**Verification.**
- **Peer-reviewed.** The review checked:
  - every place a thread's key list is changed or freed;
  - that key ids are never reused;
  - what a signal handler or a destructor can see;
  - the struct layout.
- **Pi test `LockKeys`:**
  - 4 threads each set their own values for 24 keys in a scrambled order, then read them 100000 times in a changing order (the remembered node and the search), plus a `__thread` counter;
  - a second `pthread_setspecific` of the same key;
  - each destructor runs once with the thread's own value;
  - a thread made later reads NULL for every key and 0 for its `__thread` counter;
  - times for the same key, two keys in turn, and a `__thread` access.

### P12. `__thread` and C++ `thread_local` are one per thread (`pthread/create.c`, `pthread/cancel.c`, `vscript`) - commit `ae134f7`

**Problem.** Found by the Pi test `LockKeys` on 2026-11-26. Its `__thread` counters failed with 5.0.3.11-rc8 and rc9 alike: four threads' counters ran on from each other (200000, 300000, 400000), and a new thread's started at 400000, not 0.
- **How GCC's TLS works here:** GCC emulates TLS here (libgcc's `emutls.o`). Every `__thread` and C++ `thread_local` variable goes through `__emutls_get_address`.
- **How it decides a program is threaded:** emutls reaches the pthread functions through weak references. It counts a program as threaded only when `pthread_cancel` is linked into it, which is the standard `gthr-posix.h` test.
- **What went wrong in a static link:**
  - A program that never called `pthread_cancel` didn't link it. emutls then kept one copy of each variable for all threads.
  - A program that had `pthread_cancel` but not `pthread_once` would have emutls call address 0. Its TLS key was never made, so it read another key's value and crashed, as rc10's first version did on the Pi.
- **Not affected:** libstdc++ is built with `_GLIBCXX_GTHREAD_USE_WEAK 0` (strong references), so `std::mutex` and friends always worked.

**Change.**
- `pthread_create`'s object refers to `pthread_cancel`.
- `pthread_cancel`'s object refers to `pthread_once`, `pthread_key_create`, `pthread_getspecific`, `pthread_setspecific`, `pthread_mutex_lock` and `pthread_mutex_unlock`. These are every weak pthread reference in libgcc's `emutls.o` (the review checked them all with `nm`).
- So a program that creates threads gets per-thread `__thread` variables. A program without threads keeps one copy, which is right.
- **Cost:** at most about 2.6 KB of code for programs that create threads.
- **Shared library:** the two tables are `local` in the shared library's `vscript`.

**Compatibility.** Behaviour changes for threaded programs that use `__thread` or `thread_local`. Each thread now has its own copy, as the C and C++ standards say. A port whose threads relied, perhaps unknowingly, on sharing such a variable will see different behaviour.
- One example is Mesa's current-context pointer, if it set the context in one thread and drew in another.

**Verification.**
- **Peer-reviewed.** The review asked for the table to follow `pthread_cancel` (in `cancel.c`) rather than `pthread_create`, and for the symbols to be local in the shared build.
- **Pi 4, native RISC OS 5.31:** `LockKeys` passes (151 checks), including 4 threads' own `__thread` counters and a new thread's counter starting at 0.
- **Startup order:** `__unixinit` (and with it `__pthread_prog_init`) runs before constructors, so `__thread` in a constructor works.

### P13. `errno` through `__errno_location ()`; the thread-identity helper (`include/errno.h`, new `stdlib/errno_location.c`, `stdlib/errno.c`, new `incl-local/internal/identity.h`, `pthread/self.c`, `include/unixlib/buildoptions.h`, `vscript`) - commit `8347d05`

**Problem.** Preparation for MWC (MultiWorkerCores, the Multicore project), which will run some of a program's threads truly in parallel on the Pi's other cores. The interface is frozen at level 1: `Multicore/mwc/INTERFACE.md`, agreed in `UnixLib/handoffs/2026-11-30-unixlib-mwc-gate5-interface-reply.md` and the replies that followed. Two things in UnixLib assumed one core:
- **`errno` was one global variable** (`extern int errno`), which the thread switcher saves and restores per thread. Threads running at the same time on different cores would share it.
- **"Which thread am I"** was always the global `__pthread_running_thread`, which only core 0's switcher keeps.

**Change.** Single-core behaviour is unchanged.
- **`<errno.h>`:** `errno` is `(*__errno_location ())`, as in glibc; `extern int errno` is still declared.
  - **On the program's own core** `__errno_location` returns the global `errno`, which the switcher still saves and restores per thread. So programs and libraries built with older headers (the toolchain's `libstdc++.a`, existing ports) use the global directly and keep working.
  - **On another core** (MWC) it returns the thread's own `thread_errno`.
  - SCL builds and the `__UNIXLIB_ERRNO_THREADED` option are unchanged; `__errno_location` is declared there too.
- **`__ul_self ()`** (`pthread_self` uses it): the thread pointer from the register MWC names (`MWC_Info` r6), or `__pthread_running_thread` when that register reads 0, as it always does on the program's own core.
  - The register: TPIDRURO natively; TPIDRURW under RISC OS on Linux, where Linux owns TPIDRURO.
  - `__ul_mwc_tpreg` is -1 until MWC is found, and then neither register is read. Nothing sets it yet.
- **Its own file:** `__errno_location` is in its own object, so a program that defines `int errno` itself still links statically. The review found that it didn't when they shared `errno.o`.
- **New interface:** libtool 11:0:6.
- **Not yet:** UnixLib's assembler `__set_errno` (`elf-macros.s`, `_signal.s`), and the error buffer that `__set_errno`/`__ul_seterr` write through `__pthread_running_thread`, still use core 0's globals. That is right on core 0, and is for the MWC work proper (gate 5).

**Source compatibility.** As with glibc, a few constructs that worked with the old `#define errno errno` no longer compile:
- `int errno = 0;`;
- a file-scope `int *p = &errno;`;
- a struct member called `errno`;
- `::errno` in C++.

`extern int errno;`, `&errno`, `errno++`, `#undef errno` (which gives the global) and `<cerrno>`/`std::errc` all still work.

**Verification.**
- **Peer-reviewed.** It found the static-link defect (now fixed), and asked for:
  - the declaration in the threaded build option;
  - the libtool bump;
  - the `buildoptions.h` comment (it said GCC's maths builtins rely on `errno` being a variable; they don't);
  - stronger tests.
- **`make check` item 10:**
  - `errno` compiles to a call to `__errno_location`;
  - the library exports `__errno_location` and still the global `errno`;
  - a program defining `int errno` links statically.
- **Pi 4 (native RISC OS, ARMEABISupport 1.08): new test `ErrnoLoc`** (`errnotest.c`), 22 checks, PASS:
  - a failing `open` sets ENOENT, seen by the macro and by the old global;
  - `__errno_location` is the global;
  - two preempted threads keep their own `errno` through 40 switches each;
  - `pthread_self` in each thread is the id `pthread_create` gave;
  - TPIDRURO and TPIDRURW both read 0 in user mode on core 0;
  - with each register selected, the results are the same;
  - with TPIDRURW set to the main thread (as MWC would), `__errno_location` is that thread's own `thread_errno` and `pthread_self` is unchanged;
  - a call costs under 10 ns.
- **Also pass:** `LockKeys`, `Clock`, `Strings`, `FirstTouch`, `Scan` and `Preempt`.

### P14. Asking for threads on other cores (MWC); a no-op for now (new `pthread/mwc.c`, new `incl-local/internal/mwc.h`, `pthread/attr.c`, `pthread/create.c`, `include/pthread.h`, `vscript`) - commit `133d60e`

**Problem.** The second step towards MWC, after P13. The opt-in was agreed with Multicore (`UnixLib/handoffs/2026-11-30-unixlib-mwc-gate5-interface-reply.md`); MWC's interface level 1 is in `Multicore/mwc/INTERFACE.md`. A program asks for a thread to run on another core with a thread attribute, or for every thread with a system variable, and both must be ignored where MWC isn't loaded.

**Change.**
- **`pthread_attr_setmwc_np (attr, on)` / `pthread_attr_getmwc_np`** (`_GNU_SOURCE`):
  - **Where the flag lives:** `pthread_attr_t`'s public layout can't change and has no spare field. So the flag is the value `0x4D57` ("MW") in the top half of the attribute's `detachstate`, which otherwise holds only 0 or 1.
  - **Why 16 bits, not one:** leftovers in an attribute never passed to `pthread_attr_init` don't ask by chance (review).
  - **Hidden from the other functions:** `pthread_attr_getdetachstate` and `setdetachstate` hide and keep it; `pthread_create` copies only the detach bit.
  - **Without MWC support** (non-EABI builds), asking with 1 gives ENOTSUP.
- **`UnixLib$MWC`:** set to `1`, it asks for every thread the program creates. The first `pthread_create` reads it, once.
- **Looking for MWC:** `MWC_Info` is called by name (its SWI chunk isn't allocated yet), only once something asks. It needs level 1 or later, a known identity register and at least one worker core.
  - The answer is stored before the flag that says it's there, so a thread switched in between asks again rather than reading half an answer (review).
  - `errno` and UnixLib's error buffer are left alone.
- **`pthread_create`** works out whether the thread would go to MWC, and **doesn't use the answer yet**: every thread still runs on the program's own core. Gate 5 hands such threads to MWC there.
- **Cost:** one `OS_ReadVarVal` at the first `pthread_create`, then a few loads.
- **Interface:** two new functions; libtool stays 11:0:6 (this is all within 5.0.3.13, which is unreleased).

**Verification.**
- **Peer-reviewed.** No defect in this release. Two would have mattered at gate 5, and both are fixed:
  - an early `__ul_mwc_detect` made `UnixLib$MWC` ignored;
  - a half-written answer could be read.

  The review also asked for the 16-bit flag, no error-buffer side effect, and ENOTSUP without MWC support. Its test points: the natural order, the variable put back by the test itself, either register accepted, and `pthread_attr_init` clearing the flag.
- **`make check`:** the new functions are in the library.
- **Pi 4 with MWC 0.01 test 9 loaded: new test `MWCAsk`** (`mwctest`), PASS in both runs (24 and 23 checks).
  - **Detected:** version 1, 3 workers, 54 MHz counter, TPIDRURO, level 1.
  - **The variable:** read by the first `pthread_create`, with MWC looked for only when it was 1, and put back as it was.
  - **The attribute:** cleared by `pthread_attr_init`; works beside `detachstate`; a stray bit doesn't ask.
  - **No MWC:** a SWI name that doesn't exist is treated as no MWC.
  - **Threads asked for MWC:** run, join and detach as before.
- **Also pass:** `ErrnoLoc`, `LockKeys` and `Preempt`.

### P15. A thread for another core gets its whole stack mapped at creation (`pthread/mwc.c`, `pthread/create.c`, `incl-local/internal/mwc.h`, `vscript`) - commit `978cdb1`

**Problem.** The third step towards MWC. MWC's rule (`Multicore/mwc/INTERFACE.md`) is that every page an aux thread touches must already be mapped, because a fault on a worker core stops the thread.

UnixLib's thread stacks come from `ARMEABISupport_StackOp`, which maps only the top page at allocation. ARMEABISupport maps the rest a page at a time when each is first touched, by handling the abort on core 0. That path has known limits (M3, C10, `TouchRead`) and isn't multicore-safe.

**Change.**
- **The commit:** for a thread that is asked for MWC with MWC present (P14), `pthread_create` loads a byte of every page of its stack from ARM code, before the thread is linked into the thread list (`__ul_commit_stack`).
  - The range comes from StackOp `GET_BOUNDS`: from the top page down to the first usable page. The guard page is never touched.
  - It's a load, so nothing on the stack is written; the value the first touch returns is discarded.
- **Threads still all run on core 0.**
- **Programs that don't ask are unchanged:** one comparison.
- **Cost for a thread that asks:**
  - its whole stack is in RAM for the thread's life (1 MB by default, or the attribute's stacksize);
  - `pthread_create` takes longer (589 µs against 16 on a Pi 4 for 1 MB), with switching held off as for the rest of `pthread_create`.
- **Out of RAM while mapping:** ARMEABISupport's abort handler fails and the program gets a data abort in `pthread_create`, rather than EAGAIN (review). A "commit" StackOp in ARMEABISupport that returns an error would fix that; added to the list for Lee Noar.
- **Left for gate 5:** other areas mapped on first touch (mmap pages given back with `madvise` MADV_DONTNEED/MADV_FREE).

**Verification.**
- **Peer-reviewed.** No defects. It checked against ARMEABISupport's source:
  - `GET_BOUNDS` gives base + guard pages and an exclusive, page-aligned top;
  - each first touch claims and maps a page;
  - StackOp FREE unmaps and releases the whole block at thread clean-up.

  It also asked for the out-of-RAM note and a relative threshold in the test.
- **Pi 4 with MWC 0.01 test 9 loaded: new test `MWCStack`** (`mstktest`), PASS. Reading 200 deep stack pages costs 25 ns a page in a thread asked for MWC, against 2.2 µs a page (an abort each) in an ordinary thread.
- **Also pass:** `MWCAsk`, `ErrnoLoc`, `LockKeys` and `Preempt`.

### P16. A thread for another core gets an `mmap` stack, mapped when it's made (`pthread/mwc.c`, `pthread/create.c`, `pthread/context.c`, `pthread/np.c`, `pthread/newnode.c`, `sys/vfork.c`, `incl-local/pthread.h`, `incl-local/internal/mwc.h`) - commit `6e2d3bc`

**Problem.** P15 mapped such a thread's ARMEABISupport stack by touching every page. That cost 589 µs per 1 MB, and if RAM ran out the program got a data abort in `pthread_create` instead of EAGAIN. Multicore agreed `mmap` stacks were the better answer (`Multicore/handoffs/2026-12-01-unixlib-reply-suggestions-rc6.md`).

**Change.** For a thread asked for MWC with MWC present (P14):
- **The stack:** it comes from `ARMEABISupport_MMapOp` MAP: anonymous, read/write, every page mapped at allocation. The lowest page is PROTECTed `PROT_NONE` as the guard. The block is given back with UNMAP when the scheduler cleans the thread up.
  - These are direct SWIs: UnixLib's `mmap`/`munmap` take the library lock, which isn't safe in the scheduler.
  - New fields `mmap_stack` and `mmap_len` are added at the end of the internal `struct __pthread_thread`.
- **Not enough memory:** `pthread_create` gives EAGAIN.
  - **Free pool first:** the free pool (dynamic area 6) is checked before MAP, because ARMEABISupport 1.08 leaves a phantom block, and so a dynamic area that can never be freed, when MAP fails for want of memory (review). Racy, but it keeps that rare.
  - **Huge sizes:** a size near 4 GB gives EAGAIN instead of wrapping to one page (review).
- **If the guard page can't be made:** an ordinary stack, committed as in P15.
- **`fork` from such a thread** saves its stack as it does an ARMEABISupport one (review: it didn't know the `mmap` stack). Most EABI programs' heaps are in a dynamic area, where `fork` refuses anyway.
- **`pthread_getattr_np`** describes the stack: the lowest usable byte, the size and a 4 KB guard.
- **Programs that don't ask are unchanged.**
- **On core 0 today:** a stack overflow into the guard page hits ARMEABISupport 1.08's bug below and dies with SIGILL rather than SIGSEGV. It's fatal either way. On a worker core MWC handles the fault itself.

**ARMEABISupport 1.08 bug found here** (`mmap-asm.s`, `mmap_abort_handler`): on any fault inside an `mmap` block, the live code runs a leftover `REPORT_TEXT` debug line. That is `SWI &74C81`, with the message text placed straight after it.
- **Without the Reporter module,** the X SWI fails and returns to the next word, so the text runs as code. The result is "Illegal Instruction" in SVC mode, which reaches the program as a fatal SIGILL.
- **Any program is affected:** UnixLib's own `mmap`+`mprotect PROT_NONE` and a read of that page shows it. This is probably what Strada's JavaScriptCore guard pages met.
- **With the debug lines gone,** the handler passes the fault on and the program would get SIGSEGV.
- To report to Lee Noar, with the MAP leak above.

**Verification.**
- **Peer-reviewed.** It checked the ARMEABISupport source:
  - MAP is eager and page aligned;
  - PROTECT works page by page;
  - UNMAP frees the whole block, guard included;
  - unmapping in the scheduler is safe;
  - blocks of threads never cleaned up are freed at exit.

  It found the `fork` and wrap defects (fixed) and the MAP leak (worked round).
- **Pi 4 with MWC 0.01 loaded: `MWCStack`** (`mstktest`), 14 checks, PASS:
  - deep stack pages read in 25 ns in such a thread, against 2.2 µs in an ordinary one;
  - `pthread_create` takes 124 µs (P15: 589);
  - ARMEABISupport reports the stack read/write (7) and the guard `PROT_NONE` (0);
  - a joined thread's stack is given back;
  - 3.75 GB and `SIZE_MAX` stacks give EAGAIN;
  - 200 threads with 8 MB stacks are made and given back in turn.
- **Also pass:** `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch`.

### P17. Gate 5: threads asked for MWC run on the other cores (new `pthread/mwcrun.c`; `pthread/_ints.s`, `_yield.s`, `create.c`, `exit.c`, `join.c`, `detach.c`, `lock.c`, `cond.c`, `sem.c`, `mutex.c`, `context.c`, `pthinit.c`, `newnode.c`, `np.c`, `heldwait.c`, `testcancel.c`; `sys/_jmp.s`, `sys/exec.c`, `sys/vfork.c`; `unix/unix.c`, `unix/sysconf.c`; `signal/post.c`, `signal/sleep.c`; `time/clock.c`, `time/clk_gettime.c`; `stdlib/alloc.c`; `incl-local/pthread.h`, `incl-local/internal/mwc.h`; `vscript`) - commit `abbf8fd`

**Problem.** P13–P16 prepared for threads on the Pi's other cores under Multicore's MWC module (`Multicore/mwc/INTERFACE.md`, level 1), but every thread still ran on the program's own core.

**Change.** A thread asked for MWC (`pthread_attr_setmwc_np`, or `UnixLib$MWC=1`), with MWC 0.02 or later loaded, is made with `MWC_ThreadCreate` on its `mmap` stack (P16). It runs on a worker core: an "aux" thread. Threads on the program's own core ("core 0") are scheduled as before.
- **The big lock.** UnixLib's critical regions hold thread switching off (`__pthread_disable_ints`, `PTHREAD_UNSAFE`). Once the first aux thread is made (`__ul_mwc_on`), the same calls also take one recursive cross-core lock, so all of UnixLib's ~300 lock sites stay correct.
  - Aux threads wait for it with `MWC_FutexWait`.
  - Core-0 threads spin in user mode, with IRQs on and a SWI now and then, so MWC's callback can run an aux thread's SWI meanwhile. They share one owner token: while one holds it, the switcher is held off.
  - On core 0 the lock is let go of when the switcher's semaphore falls below the depth at which it was taken. Signal code that raises the semaphore directly (in SVC mode, where the lock isn't taken) is covered by `PTHREAD_UNSAFE` then taking its own level (review).
  - `setjmp`/`longjmp` keep an aux thread's own hold depth and leave core 0's globals alone.
- **Identity.** Library code reads the running thread through `__pthread_running_thread`, now a macro: TPIDRURO on an aux thread, the switcher's variable on core 0 (the files that set it define `__UL_RAW_RUNNING_THREAD`). So `errno`, keys, `__thread`, cancellation and the error buffer are per thread on aux threads too.
- **Waits.**
  - A blocked aux thread futex-waits on its own `state` word, and whoever makes it runnable wakes it (`__pthread_wake`, `__pthread_block`). This covers mutexes, condition variables, semaphores and join.
  - Timed waits use MWC deadlines in counter ticks.
  - A core-0 waiter yields as before.
- **The idle thread.** A hidden core-0 thread keeps the switcher from running out of threads while core-0 threads wait for aux threads. It is also where core 0:
  - reports faults (`MWC_SetFaultWord`): a line naming the thread, the fault, pc and address, then SIGSEGV or SIGILL;
  - acts on `exit`/`_exit` and signals raised on aux threads (forwarded: neither can run there);
  - frees ended detached aux threads.
- **Time.** On aux threads the monotonic clock and `clock ()` come from CNTVCT, mapped once at the first aux thread (`MWC_ReadCounter` with UnixLib's own clock; `MWC_Info`'s anchor for centiseconds). `nanosleep`, `usleep` and `sleep` are `MWC_FutexWait` deadlines.
- **Join and detach.** Join waits for MWC's state word (finished, killed or faulted: 3–5; 6 and 7 are a thread in a SWI, still alive), then frees MWC's record and unmaps the stack (safe once the thread has ended: the kernel's TLB maintenance is inner shareable, MWC confirmed).
- **Exit, exec and vfork.**
  - `MWC_TaskExit` is called before anything an aux thread could use goes: at exit and before exec.
  - `MWC_Park`, with the big lock taken, and `MWC_Resume` around `vfork`/`system`. The child neither makes aux threads nor ends the parent's.
  - The main thread calling `pthread_exit` while aux threads run waits, on its own stack, and ends the program when they have all ended. Ending it on another thread's stack crashed in SharedUnixLibrary's exit, which frees that stack.
- **Also fixed** (would have bitten core-0 threads too): exit from a thread other than the main one, after the main thread had called `pthread_exit`, switched to the main thread's destroyed VFP context and failed over and over. It now makes a fresh context in static memory.
- **Heap.** No trimming in `free` once aux threads exist (agreed with MWC). `sysconf (_SC_NPROCESSORS_ONLN)` is workers + 1 with `UnixLib$MWC=1` (`UnixLib$Processors` still wins).
- **MWC's worker SWIs** (ThreadExit, FutexWait, FutexWake, Yield) are called through `OS_CallASWIR12` with the number from `MWC_Info`'s chunk, so no number is built in. That needs MWC 0.02: 0.01 forwarded `OS_CallASWIR12` to core 0 with the wrong r12, which looped there and hung the machine. With 0.01, MWC isn't used.
- **Limits.**
  - No signal delivery on aux threads.
  - Cancellation is deferred only, at cancellation points.
  - `pthread_suspend_thread` and `pthread_get_thread_registers` give ENOTSUP for an aux thread.
  - A thread made from an aux thread is always an aux thread (EAGAIN if MWC is full).
  - At most 63 aux threads at once (MWC); beyond that, from core 0, an ordinary thread.
- **Test builds:** `UnixLib$MWCTrace` set to a file name makes core 0 append a line at each MWC step (opened and closed each time, so it survives a hang).
- **Programs that don't ask for MWC are unchanged:** `__ul_mwc_on` stays 0, and the hold calls take their old paths after one extra load.

**Verification.**
- **Peer-reviewed** (findings fixed):
  - the new fields weren't initialised for ordinary threads (that would have affected every program);
  - signal-path and `longjmp` locking;
  - missing barriers;
  - a fault lost to a join;
  - the ticker stopping under the idle thread;
  - and others.
- **MWC bugs found here and fixed in MWC 0.02:** the `OS_CallASWIR12` forwarding, and core-0 SWIs changing r1–r3.
- **Pi 4 with MWC 0.02: `MWCRun`** (`mwcruntest`), all 12 steps, 16 checks, PASS:
  - identity;
  - 3 aux threads in parallel ×1.8–1.9;
  - 100,000 mutex increments by 5 threads (70–86 ms);
  - 100,000 malloc/free by 5 threads;
  - condition variables between aux and core-0 threads;
  - timed waits and sleeping on aux threads;
  - an aux thread's clock agrees with core 0's;
  - 2,000 semaphore round trips (11–12 µs each);
  - `errno`, `__thread` and keys per thread;
  - stdio and files from 3 aux threads at once;
  - 200 detached aux threads (more than MWC's 63 at once).
- **`MWCModes`, all as expected:**
  - `system ()` with aux threads parked and running on afterwards;
  - the main thread's `pthread_exit` (the program ends after the aux threads, exit code 0);
  - `usleep` on core 0 (SIGALRM) while aux threads use the lock;
  - `exit (3)` from an aux thread (exit code 3);
  - a guard-page fault reported and ending the program with SIGSEGV.
- **Also pass:** `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt`, `FirstTouch`.

### P18. MWC per program; an explicit "no" wins; names and parents for MWC's monitor (`pthread/mwc.c`, `pthread/attr.c`, `pthread/mwcrun.c`, `pthread/np.c`, `include/pthread.h`, `incl-local/internal/mwc.h`, `Makefile.am`) - commit `1a82bf2`

**Problem.** Requests from Multicore (`Multicore/handoffs/2026-12-01-unixlib-mwc-per-program-opt-in.md`, `…-mwc-0.04-level-3-and-a-scheduler-fix.md`):
- **Opting in a whole program:** a Wimp program (FFmpeg's Reel) can't reach the attributes of the threads libavcodec and dav1d make. Its only switch was `UnixLib$MWC`, a global system variable, which also opts in every UnixLib program started while it is set.
- **Keeping one thread home:** a program couldn't keep a particular thread on its own core (a network reader, SDL's audio thread) once all its threads were asked for: the variable won over `pthread_attr_setmwc_np (attr, 0)`.
- **The monitor:** MWC 0.04's monitor (!Cores) can show each aux thread's name and its creator, given them.

**Change.**
- **`pthread_mwc_default_np (int on)`** (new, `<pthread.h>`, `_GNU_SOURCE`): with 1, every thread the program creates afterwards asks for MWC, unless its attribute says no. `sysconf (_SC_NPROCESSORS_ONLN)` then gives workers + 1, as with `UnixLib$MWC=1`. New public symbol: libtool `-version-info` 12:0:7.
- **An explicit "no" wins:** `pthread_attr_setmwc_np (attr, 0)` now marks the attribute "no" ("MN" in the top half of `detachstate`, as P14's "MW" marks yes). Such a thread stays on the program's own core whatever the program or `UnixLib$MWC` asked. An attribute where neither was set follows them, as before. A thread made from an aux thread is still always an aux thread (P17).
- **`UnixLib$MWC`** is still read once, at the first `pthread_create` or `sysconf (_SC_NPROCESSORS_ONLN)`. Multicore's interim set-latch-unset workaround keeps working.
- **MWC interface level 3** (`MWC_Info` r8 ≥ 3):
  - `MWC_ThreadCreate` gets the thread's name (r3 bit 1, r6; at most 15 characters) and, from the program's own core, the creating thread as the parent tag (bit 0, r5);
  - `pthread_setname_np` on an aux thread also calls `MWC_SetThreadName`.

**Verification.** Pi 4 with MWC 0.04:
- **`MWCModes` `optin`** (new), PASS:
  - a thread with no attribute, and one with a plain attribute, run on another core with the program default set;
  - an explicit "no" stays on this core;
  - `pthread_mwc_default_np (2)` gives EINVAL;
  - the name reads back;
  - `sysconf` gives 4.
- **`MWCAsk`** (`set 0 keeps detached`: the "no" mark is hidden from `pthread_attr_getdetachstate` like "yes"), `MWCRun`, the other `MWCModes`, `MWCStack`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` all pass.

### P19. Core 0 sleeps while it waits for aux threads (`pthread/mwcrun.c`) - commit `50ce330`

**Problem.** Multicore measured core 0 at 83–88% busy while FFmpeg (r147, AV1 decode) waited for frames from dav1d's workers (`Multicore/handoffs/2026-12-01-unixlib-reply-rc9.md`). With rc9, a core-0 thread waiting for an aux thread never let core 0 rest:
- **The idle thread** looped (faults, exits, signals, a SWI for MWC's callback, yield) whenever every other core-0 thread waited for an aux thread.
- **A core-0 join of an aux thread** polled MWC's state word and yielded.

**Change.** Uses `MWC_Core0Wait` (SWI chunk + 21, interface level 5, MWC 0.06; asked for in `UnixLib/handoffs/2026-12-01-unixlib-mwc-core0-wait-level5-request.md`).
- **A poll word for core 0:** an aux thread bumps it, then, if core 0 is waiting on it, calls `MWC_FutexWake` on it (after the store, as MWC asks). It does so when it:
  - wakes a core-0 thread (mutex, condition, semaphore, join);
  - ends (`pthread_exit`);
  - asks for an exit, or forwards a signal.
- **The idle thread** waits on the word with `MWC_Core0Wait` when nothing on core 0 can run:
  - no fault, signal or exit is pending;
  - no other core-0 thread is runnable or in a timed wait. A timed wait counts as runnable, so the switcher still times it out.
  - The check is repeated after the "core 0 is waiting" flag is set, so a wake in between isn't lost.
  - Every interrupt ends the wait, so the ticker, callbacks and MWC's SWI forwarding run within a centisecond.
- **A core-0 join of an aux thread** blocks as a joining thread. The aux thread wakes it from `pthread_exit` (or the fault handler does, for a faulted one). It then waits the few microseconds until MWC's state word says ended.
- **The main thread's final wait** (after its `pthread_exit`) sleeps the same way.
- **Without level 5** (MWC 0.05 or earlier, `MWC_Info` r8 < 5), core 0 spins as in rc9. Programs that don't use MWC are unchanged.

**Verification.** Pi 4 with MWC 0.06:
- **`MWCModes` `core0`** (new), PASS. Core 0 joined 3 spinning aux threads in 200 ms: the idle thread went round 81–84 times and slept each time (in rc9 it spun). Making and joining a short aux thread took 296–416 µs; an 8 MB-stack one took 9 ms in `MWCStack` (about 28 ms in rc8).
- **`MWCRun`** (16 checks), the other `MWCModes`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` all pass.

### P20. Timed condition waits to the microsecond with MWC; core 0 sleeps through them (`pthread/cond.c`, `pthread/context.c`, `pthread/mwcrun.c`, `pthread/sem.c`, `pthread/newnode.c`, `incl-local/pthread.h`, `incl-local/internal/mwc.h`) - commit `1a4d8eb`

**Problem.**
- **Every timed wait was in centiseconds.** `pthread_cond_timedwait` rounded its deadline up to whole centiseconds (`condtimeout`), on core 0 and on aux threads alike. A 1 ms wait lasted 10–20 ms. FFmpeg's Reel mwc8 polls the HEVC block with 1 ms timed waits (`FFmpeg/handoffs/2026-12-01-ffmpeg-multicore-mwc8-block-kept-going-rc10.md`).
- **Timed waits stopped core 0 sleeping (P19).** P19 counted a core-0 thread in a timed wait as able to run, so the idle thread spun for as long as one existed.

**Change.**
- **A deadline in counter ticks.** Once MWC is in use, `pthread_cond_timedwait` also works out its deadline in MWC counter ticks and keeps it in the thread (`mwc_deadline`, a new field at the end of the internal thread structure). The counter is read directly on a worker, and with `MWC_ReadCounter` on core 0. `condtimeout` is still set, as a backstop.
- **On core 0,** the switcher times the wait out when either deadline has passed.
- **On an aux thread,** `MWC_FutexWait` is given that deadline.
- **Semaphore waits** still use centiseconds; they clear the field.
- **The idle thread** no longer counts a timed wait as runnable.
  - It takes the first deadline among core-0 timed waits, and sleeps in `MWC_Core0Wait` (with that deadline) while it is more than a centisecond away.
  - Nearer deadlines are watched by its loop and the switcher instead. Core0Wait notices a deadline only when an interrupt ends its WFI, and only the OS's centisecond ticker is sure to come.
- **Without MWC, or before the first aux thread,** waits are unchanged.

**Verification.** Pi 4 with MWC 0.06:
- **`MWCModes` `timedms`** (new), PASS:
  - 200 waits of 1 ms on core 0 averaged 1004 µs with `CLOCK_MONOTONIC` and 1005 µs with `CLOCK_REALTIME`;
  - on an aux thread they averaged 1214 µs;
  - 50 ms waits on core 0 took 50004 µs, and core 0 slept 71 times during them.
- **`MWCRun`**, the other `MWCModes` (including `core0`), `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` all pass.

### P21. OS_UpCall 6 for GPU waits: other threads run meanwhile (`pthread/upcall6.c`, `pthread/_upcall6.s` (new), `pthread/context.c`, `pthread/ticker.c`, `pthread/mwcrun.c`, `pthread/newnode.c`, `incl-local/pthread.h`, `incl-local/internal/mwc.h`, `Makefile.am`, `vscript`) - commit `ec8a884`

**Problem.** A thread waiting for the GPU (riscos-mesa's libdrm calling V3DRender's SYNCOBJ_WAIT or WAIT_BO) held core 0 in V3DRender's WFI loop, so the program's other threads couldn't run meanwhile. V3DRender asked for an `OS_UpCall 6` ("sleep on a poll word") route, as TaskWindow offers tasks. UnixLib can't sleep a thread inside a SWI: its threads share one SVC stack and switch only on the way back to USR. The agreed shape is instead to end the SWI and wait in UnixLib (`MESA/handoffs/2026-12-01-v3drender-unixlib-upcall-sleep-shape-agreed.md`; V3DRender 0.52's side: `…-v3drender-0.52-upcall6-side-ready.md`).

**Change.**
- **The handler.** While the thread ticker runs (more than one thread), UnixLib claims UpCallV. The handler is in a small RMA block (copied from `_upcall6.s`, like the ticker routines), because UpCallV is called whichever task is paged in.
  - It acts only on reason 6, and only when this program is paged in: SUL's upcall handler and R12 are the current ones, the same check the ticker makes.
  - It then calls `__ul_upcall6_wait` in the program (SVC mode).
- **When it claims:**
  - more than one thread;
  - no critical section (both thread semaphores 0);
  - the caller is a core-0 thread, running, not the MWC idle thread;
  - no MWC aux thread is in a forwarded SWI (states 6/7), which could be the real caller;
  - the poll word is word-aligned and still 0;
  - another core-0 thread can run now.
- **On a claim:**
  - the thread is marked to wait on the word for at most 5 cs (a safety net);
  - the handler calls `OS_SetCallBack` and claims with r0 = 0;
  - V3DRender ends the wait with EINTR, and libdrm (riscos-mesa 27test11) repeats the ioctl when the thread runs again.
- **The switcher** (as the SWI returns to USR) leaves the thread out until the word is non-zero or the limit passes. Such a thread counts as a timed wait for the deadlock check.
- **Otherwise** the UpCall is passed on, and V3DRender (or TaskWindow) waits as before.
- **The vector is released** when the ticker stops (exit, exec, vfork, one thread left).
- **`UnixLib$UpCall6` = 0** turns it off for programs started afterwards.
- **Without V3DRender's `sleep on`** no UpCall is made, so nothing changes.

**Limits.**
- Shared-library (PIC) builds don't claim the vector.
- If the callback doesn't switch threads (rare), the thread runs on and may later be left out for up to 5 cs at its next switch.

**Verification.** Pi 4, MWC 0.06 loaded:
- **New `UpCall6` test (`up6test`):** a thread makes `OS_UpCall 6` while another plays the GPU, setting the word 2 ms later and yielding.
  - all 100 waits claimed;
  - each lasted 2.002 ms on average (2.004 ms at most);
  - the other thread ran meanwhile;
  - none resumed before the word was set;
  - not claimed with one thread, or with the word already set.
- **`up6test off`** (`UnixLib$UpCall6=0`): nothing claimed, and the handler isn't installed.
- **Regressions, all PASS:** `MWCRun`, `MWCModes`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt`, `FirstTouch`.
- **With V3DRender 0.52 and a real GPU program:** to be measured by riscos-mesa (ctxbench10, GW1).

### P22. Suspending threads on other cores; exits and signals set MWC's forward word (`pthread/mwcrun.c`, `pthread/np.c`, `pthread/newnode.c`, `incl-local/pthread.h`, `incl-local/internal/mwc.h`) - commit `c2c44df`

**Problem.** JavaScriptCore's collector suspends every thread that runs JavaScript and reads its registers (`pthread_suspend_thread`, `pthread_get_thread_registers`, `pthread_resume_thread`). Strada's stage 2 runs WebKit's main thread on another core, and for such a thread `pthread_suspend_thread` gave ENOTSUP (P17) (`Web Browser/handoffs/2026-12-01-strada-unixlib-multicore-suspend-aux-thread.md`). MWC 0.08 (interface level 6) added `MWC_ThreadSuspend` and `MWC_ThreadResume`, in the shape agreed in `UnixLib/handoffs/2026-12-01-unixlib-multicore-strada-suspend-shape-agreed.md`.

**Change.**
- **Suspending a thread on another core** calls `MWC_ThreadSuspend`, then "looks again" until MWC says the thread is off every core. A running thread stops at its next 1 ms tick; one in a forwarded SWI stops when the SWI returns.
  - **The lock.** If the thread stopped holding UnixLib's big lock (malloc, stdio, mutexes), it is resumed and the suspend tried again, so the caller can't deadlock on its next malloc or printf. Holds last microseconds.
  - **Nothing in the wait takes the lock,** because the thread can be stopped holding it at any moment until the suspend completes. On core 0 the wait is a SWI (callbacks, and MWC serving forwarded SWIs, run on its exit). On another core it's `MWC_Yield`.
  - **On core 0, thread switching is held off meanwhile.** The switcher's semaphore is raised, without the lock, as some signal code does. Before this, UnixLib's own callback switched to the idle thread, which then waited forever for the lock that the stopping thread held: found on the Pi.
  - MWC's state word isn't read to decide whether the thread has ended: it can pass through other values during a forwarded SWI (also found on the Pi). MWC's own error says so.
- **UnixLib's suspend is a flag, not a count,** as on core 0. MWC is called only when it changes.
- **`pthread_get_thread_registers`** copies r0–r15 from MWC's saved context while the thread is suspended, and gives EINVAL otherwise.
- **A core-0 thread suspended from another core** is skipped by the switcher from its next switch. The caller waits until core 0 isn't running it (a tick or two), so its registers are in its saved context.
- **Without MWC level 6:** ENOTSUP, as before.
- **Exits and signals from aux threads (MWC level 7, MWC 0.09).** These reach core 0 through UnixLib's own poll word, not MWC's forwarding, so they didn't set MWC's new "forward word" (`MWC_SetForwardWord`), which a Wimp program's pump uses as its `Wimp_Poll` poll word. They now make one forwarded SWI (`OS_ReadMonotonicTime`), so the word is set and core 0 looks.
- **Diagnostics:** when core 0's wait for the big lock is reported, the owner's MWC state, suspended flag, lock depth and saved pc and lr are printed too.

**Verification.** Pi 4 with MWC 0.09:
- **`MWCModes` `suspend`** (new), 44 checks, run 15 times: PASS every time. It covers:
  - a spinning aux thread (stopped in 0.3–1 ms, still while suspended, sp in its stack, runs again after resume);
  - one making forwarded SWIs nonstop (stopped in 30–84 µs);
  - one doing malloc/free nonstop: 300 suspends with a malloc while suspended each time, never deadlocking (slowest 15–29 ms);
  - one in a condition wait, signalled while suspended (it doesn't run until resumed);
  - an aux thread suspending an aux thread, and a core-0 thread;
  - EINVAL for suspending yourself.
- **Before the two fixes above,** the malloc phase deadlocked in about one run in two.
- **Regressions, all PASS:** `UpCall6`, `MWCRun`, the other `MWCModes` (`auxexit` and `exitmain` with the forward-word SWI), `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt`, `FirstTouch`.

### P23. UpCall 6: a new wait on a poll word lets other waiters on it go (`pthread/upcall6.c`) - commit `95f6b0f`

**Problem.** Strada (`Web Browser/handoffs/2026-12-02-strada-v3drender-unixlib-sleep-on-two-gpu-threads-lost-wakeup.md`): with V3DRender's `sleep on` and GPU painting, two threads draw through one DRM file (the compositor and Skia's tile painter). While the page scrolled, the compositor's waits lasted 43–67 ms (23.9 fps, 52 frames over 50 ms; 48 fps with `sleep off`).
- V3DRender keeps one poll word per file and clears it at the start of each wait.
- So when the second thread began a wait after the compositor's job had set the word, the set was lost. The compositor, left out by P21, waited for UnixLib's 5 cs safety net.

**Change.**
- **On every UpCall 6 for a word** (before deciding whether to claim it), any other thread left out on the same word is made runnable. It runs again and repeats its ioctl, which finds its work done or waits again. A spare wake costs one request: microseconds.
- **The safety net is 2 cs instead of 5 cs.** It still catches the case UnixLib can't see: another wait on the file clears the word and finds its own work done, so it makes no UpCall.
- **A complete fix needs V3DRender** not to lose the set, for example by not clearing a word while a claimed wait on the file is outstanding. That has been suggested to V3DRender.

**Verification.** Pi 4, MWC 0.09:
- **`up6test` gains a shared-word case.** A thread is left out on a word. A second thread sets and clears the word (the lost wake), then makes its own UpCall on it.
  - With rc13 (`up6old`) the first thread came back after 49.9 ms on average: the safety net, as Strada saw.
  - With P23 it came back after 1.0 ms, when the second waiter arrived.
- **The rest of `up6test` and `up6test off`, `MWCModes` (including `suspend`, 5 runs), `MWCRun`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch`** all pass.

### P24. The exit runs to its end on one thread; a second exit leaves at once; the exit's steps are traced (`unix/unix.c`, `pthread/mwcrun.c`, `pthread/upcall6.c`) - commit `0dba6ad`

**Problem.** Strada's stage 2 (`UnixLib/handoffs/2026-12-02-strada-stage2-0.0.0.121-desktop-stopped-0950-no-fault.md`): the web task exited (its WebKit main thread is on another core), and `UnixLib$MWCTrace` showed `MWC_TaskExit` done. Then the task stayed paged in, running user code on core 0 without polling, for over 17 minutes, and the desktop stopped.

Its memory, read through TestAgent while it was stuck, showed:
- the core-0 idle thread, which runs an exit asked for by an aux thread: state "running", its last saved pc in the program's code, and in its error buffer "Internal error: abort on data transfer at &9B2CB6F4";
- the pump (Main Thread): also "running";
- a fontconfig thread in a condition wait.

So the exit had been switched away from, and a fault had happened on core 0. Two weaknesses in the exit path fit this:
- **Thread switches in the middle of the teardown.** UnixLib's switcher could still run between `MWC_TaskExit` and the end of the exit: a callback already set by the ticker, or the Wimp post-filter.
  - If the exit was switched away from just as the ticker stopped, nothing switched back.
  - The other thread then ran for ever. Here that was a pump whose `Wimp_PollIdle` fails after `Wimp_CloseDown`.
- **A fault during the teardown** (`__free_process`, `__dynamic_area_exit`, or code they call) raised a signal whose default action called `__exit_status` again. That repeats a teardown already half done (freed RMA block, closed files, perhaps no heap), which can fault again, round and round.

**Change.**
- **From just after `MWC_TaskExit`,** `__exit_status` raises the switcher's semaphore for good (`__pthread_disable_ints`, never undone). So the rest of the exit runs on the thread that started it.
  - Not in a fork/vfork child, whose semaphore is the parent's (`__pthread_ticker_owner`). The Pi's `ForkThreads` test failed without this exception.
- **`__pthread_prog_fini` moves to the very end,** after `__env_riscos`. It stops the ticker and frees the RMA block that UnixLib's callback handler works from. A callback can't then reach that handler with the block already gone.
- **A second `__exit_status` for the same process** (a fault while exiting) traces "exit: again", puts the RISC OS handlers back (`__env_riscos`) and calls `OS_Exit` with the status at once. A vfork child's exit has its own process block, so the parent's later exit isn't mistaken for a second one.
- **The UpCall 6 handler** no longer walks the thread list (P23's wake) while switching is held off, since the list may be in the freed heap by then.
- **With `UnixLib$MWCTrace` set,** each step of the exit is traced:
  - "exit: asked for by an aux thread";
  - "atexit and destructors" (with the thread), "… done";
  - "streams closed";
  - "status" (with the thread);
  - "descriptors closed";
  - "heap freed";
  - "to SharedUnixLibrary";
  - or "again".
- **Without the variable,** nothing is written.

**Verification.** Pi 4, MWC 0.12:
- **`Stage2`** (`stg2test`, new mode `exitfn`: `exit (3)` from an aux thread, and an atexit handler that calls `Wimp_CloseDown`, as riscos-gtk's does): rc 3, and the trace shows every step. `exit`, `free` and `lock` give rc 3, 203 and 203.
- **`ForkExec`, `ForkOnly`, `ForkThreads`, `ForkWorker`, `ExitJoin` and `EABIExit`/`EABIExitRunning`** all pass.
  - Before the fork exception, `ForkThreads` and `ForkWorker` failed: the threads stopped after a child's exit.
- **`MWCModes`** (including `suspend`), `MWCRun`, `UpCall6`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` all pass.
- **Not reproduced:** the fault itself during an exit. Strada can now place it with the trace.

### P25. An exit doesn't wait for, or fault on, what killed aux threads left (`pthread/lock.c`, `pthread/mwcrun.c`, `unix/unix.c`, `incl-local/internal/mwc.h`) - commit `2a477aa`

**Problem.** `MWC_TaskExit` (in `__exit_status`) kills the task's threads on other cores wherever they are. What they held stays held:
- **The big lock** was already handled: UnixLib releases it after TaskExit, and takes it over from a faulted or killed owner.
- **A pthread mutex** owned by a killed thread was not: a later lock on core 0 would wait for ever. Multicore asked about this (`Multicore/handoffs/2026-12-02-strada-unixlib-0950-stop-is-the-web-task-exit.md`).
- **Strada's 09:50 stop:** its web task's exit hit a data abort at `close` + &58. A descriptor's `devicehandle` was non-zero but pointed at unmapped memory, as `__free_process` closed descriptors (`UnixLib/handoffs/2026-12-02-strada-unixlib-0950-pcs-close-abort-rc15-merged.md`).

**Change.**
- **Mutexes.** `__pthread_lock_lock` takes a mutex over (owner and count cleared) when its owner is a thread on another core that `MWC_TaskExit` has killed (`__ul_mwc_owner_gone`). That's only possible during an exit.
- **Descriptors.** `__free_process` checks each `devicehandle` with `OS_ValidateAddress` before closing it, and drops one that isn't readable instead of faulting.
  - Together with P24, an exit now neither waits for ever nor faults on what a killed thread left half done.
  - Ordinary descriptors are closed as before.

**Verification.** Pi 4, MWC 0.13: `Stage2` (all four modes), the fork and exit tests, `MWCModes` (including `suspend`), `MWCRun`, `UpCall6`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` all pass. The two takeovers themselves aren't reproduced on the Pi.

### P26. The exit doesn't use the heap after freeing it (`pthread/ticker.c`) - commit `4e0636a`

**Problem.** With rc15/rc16, closing Strada (stage 2 off, MWC 0.13) gave "Internal error: abort on data transfer" at `malloc_unlocked` + &BC, in the Wimp's error box. Then its web task held core 0 in SVC and the desktop stopped (`UnixLib/handoffs/2026-12-02-strada-unixlib-multicore-rc16-close-faults-and-stops.md`). rc14 closed cleanly.
- P24 moved `__pthread_prog_fini` to after `__dynamic_area_exit` and `__env_riscos`, so that the ticker's RMA block is freed only once the RISC OS handlers are back.
- `__pthread_prog_fini` first calls `__pthread_ticker_write_stats`, which read `UnixLib$TickerStats` with `getenv ()`. For a name with `$`, `getenv` frees its last buffer and mallocs a new one, even when the variable is unset.
- With the heap in the wimpslot that went unnoticed. With the heap in a dynamic area (`<prog>$Heap`, as Strada's), the area is gone by then, so `malloc` aborted. The handlers were already RISC OS's, so the abort went to the Wimp. The exit never reached the ticker stop: the Filter Manager filters, pointing into the task's code, stayed registered, which fits the SVC hang.

**Change.** `__pthread_ticker_write_stats` reads the variable with `OS_ReadVarVal` into a static buffer. Nothing in `__pthread_prog_fini` (stats, `__pthread_stop_ticker`, `__ul_upcall6_off`, `set_filters`, `__pthread_ticker_fini`, freeing the RMA block) now touches the heap. The exit order of P24 stays.

**Verification.** Pi 4, MWC 0.13: `Stage2` with the heap in a dynamic area (`stg2test$Heap`, all four modes, now part of the `Stage2` obey file) and without, the fork and exit tests, `MWCModes`, `MWCRun`, `UpCall6`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass. The old fault itself wasn't rerun on the Pi (it could stop the machine).

### P27. exit () during the exit's teardown leaves at once, and cleans up (`unix/unix.c`, `pthread/pthinit.c`) - commit `3338ff9`

**Problem.** Strada's stage 2 with rc17 (`Multicore/handoffs/2026-12-02-strada-unixlib-multicore-rc17-stage2-exit-loops-atexit.md`). WebKit's main thread on another core ended the task (`_exit`, exit request 2). Core 0's idle thread ran `__exit_status`: TaskExit, then "descriptors closed". Then the trace showed "atexit and destructors 1" / "... done 1" 10,814 times, with no "streams closed" or "heap freed", and core 0 held in SVC.
- UnixLib itself never calls `exit (1)`, but its error handler (after `SIGOSERROR`), exception handler and OS_Exit handler (`__h_exit`) all end in `exit (EXIT_FAILURE)`.
- So something during the teardown entered one of those. `exit (1)` ran the atexit handlers (once), then `_Exit` → `__stdioexit`. With the descriptor table already freed, that entered such a handler again, and so on.
- P24's second-time guard is in `__exit_status`, which `exit` never reached.
- A cut-short exit also leaves the ticker's Filter Manager filters registered (rc16's stop).

**Change.**
- `exit ()` and `_Exit ()`, once this process's `__exit_status` has begun, go straight to it. Its second-time path puts the RISC OS handlers back and leaves.
  - Traced as "exit: exit () during the exit, from" with the caller's address, to name the handler.
  - An `exit` from an atexit handler during an ordinary `exit` isn't affected: the teardown hasn't begun then.
- The second-time path, the first time it's taken, now also:
  - removes the heap's dynamic areas, if the first exit hadn't got there;
  - then, with the RISC OS handlers back, calls `__pthread_prog_fini`. That stops the ticker, removes its filters and UpCall 6, and frees the RMA block. It is now run at most once.
  - Taken again after that, it only leaves.

**Verification.** Pi 4, MWC 0.14: `Stage2` (with and without the heap in a dynamic area), the fork and exit tests, `MWCModes`, `MWCRun`, `UpCall6`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass. The re-entry itself isn't reproduced by a test: what Strada's exit entered is still to be found (the new trace line names it).

### P28. The heap growing the wimpslot from an aux thread asks MWC to re-capture it (`sys/stackalloc.c`, `pthread/mwcrun.c`, `incl-local/internal/mwc.h`) - commit `276023c`

**Problem.** riscos-mesa's 20.3.5-28test3 runs Mesa's GL thread on an MWC worker (`UnixLib/handoffs/2026-12-03-mesa-0ad-glthread-prototype-28test3.md`). Its first run, with an 8000K slot, stopped with a data abort on core 2:
- pc in `sysmalloc`, lr in `__stackalloc_incr_wimpslot`;
- the address was just past the old slot, FSR &807 (a translation fault).

`malloc` on the worker had grown the wimpslot (`Wimp_SlotSize`, forwarded to core 0), but the new memory wasn't mapped for the worker. MWC 0.14 doesn't retry translation faults. Reproduced with a new test: an aux thread filling 24 MB in 64 KB blocks with a 2000K slot gets SIGSEGV on rc18.

**Change.** After `__stackalloc_incr_wimpslot` grows the slot on an aux thread, it calls `MWC_Refresh` (interface level 1; forwarded to core 0 like the slot change), which re-captures the task's application space before the new memory is used. On core 0, or without MWC, nothing changes. An error from it is ignored, which is the old behaviour.

**Verification.** Pi 4, MWC 0.14:
- `mwcruntest slotgrow` (new, in `MWCModes`): rc18 SIGSEGV twice; with P28, 384 blocks filled, PASS, twice.
- `Stage2` (with and without a dynamic-area heap), the fork and exit tests, `MWCModes` (including `sockerr`), `MWCRun`, `UpCall6`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

### P29. UpCall 6 from a forwarded SWI returns before touching any thread (`pthread/upcall6.c`) - commit `3ba26eb`

**Problem.** 0 A.D. with riscos-mesa 28test7 (GL thread on an MWC worker, `V3DM$GLQueue 64`) crashed once in two runs (`0AD/handoffs/2026-12-03-0ad-mesa-28test7-queue-works-busy-checks-600us-and-one-crash.md`):
- **The fault:** SIGSEGV at `pthread_yield` + &CC, which is `__pthread_yield_return`'s `pop {fp, pc}`, on the main thread's stack, while UnixLib named "MWC idle" as the running thread.
- **What was waiting:** the main thread was in Mesa's queue-full `pthread_cond_timedwait`. The GL thread on the worker was forwarding GPU busy checks (V3DRender, which may make UpCall 6).
- **Multicore's point:** MWC serves forwarded SWIs in a transient callback on core 0, which can run whenever core 0 returns to user mode, including inside UnixLib's user-mode thread code. `__ul_upcall6_wait` walked the thread list and changed other threads' `upcall_word` (P23) before checking `__ul_mwc_forwarding ()`.

**Change.** The "forwarded from another core, or the idle thread is running" check is now the first thing `__ul_upcall6_wait` does. A forwarded SWI's UpCall 6 then touches nothing and is passed on, as before.

**Status.** This removes the one place where UnixLib's UpCall 6 handler acted on core-0 thread state for a forwarded SWI. That makes it a likely contributor, but the crash wasn't reproduced, so it isn't proven to be the cause.

**Verification.** Pi 4, MWC 0.16: `UpCall6` (claims and the shared-word case as before), `MWCModes`, `Stage2`, the fork and exit tests, `MWCRun`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

### P30. MWC 0.18's serving word tells UpCall 6 a forwarded SWI exactly (`pthread/mwc.c`, `pthread/mwcrun.c`, `incl-local/internal/mwc.h`) - commit `4a8453d`

**Why.** P29 made `__ul_upcall6_wait` check first whether the UpCall comes from a SWI forwarded from another core. That check scanned the aux threads for states 6 and 7. Multicore's MWC 0.18 (interface level 10) returns, in `MWC_Info` r9, the address of a word that holds the thread's handle while core 0 runs a forwarded SWI, and 0 otherwise (`Multicore/handoffs/2026-12-03-multicore-unixlib-0ad-mesa-mwc-0.18-serving-word.md`).

**Change.** `__ul_mwc_detect` keeps r9 at level 10 or later in a new internal field at the end of `struct __ul_mwc` (`serving`). `__ul_mwc_forwarding ()` reads the word when it's there, and scans as before when it isn't.

**Tried and not kept** (on the Pi, 3 Dec):
1. **Claiming UpCall 6 whenever aux threads may need core 0** (V3DRender's option 2):
   - **The trouble:** UpCall 6 is RISC OS's general "sleep" UpCall, not only V3DRender's. With that rule, an Obey file running several Wimp test programs stopped part-way, and once a ROM abort box appeared.
   - **The condition for trying again:** only for UpCalls known to be V3DRender's.
2. **Letting the idle thread sleep while a thread is left out for UpCall 6:** with `UnixLib$MWCTrace` on, `stg2test exitfn` stopped in its exit every time; without the change, it never did.

**Verification.** Pi 4, MWC 0.18:
- `up6test fwd` (new): 200 UpCalls from an aux thread with a core-0 thread runnable; the handler saw all 200 and claimed none.
- `UpCall6` (claims, shared word, off), `Stage2` (with the trace on), `MWCModes`, the fork and exit tests, `MWCRun`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

### P31. The exit trace counts and names munmaps made during the exit (`sys/mman-armeabi.c`, `unix/unix.c`, `incl-local/internal/mwc.h`) - commit `1570dd0`

**Why.** Multicore's MWC 0.26 watchdog caught Strada's close lock (`Multicore/handoffs/2026-12-04-multicore-strada-unixlib-mesa-close-lock-last-seen-armeabisupport-pmp.md`): core 0 stopped for good in ARMEABISupport, right after an `OS_DynamicArea 21` (a PMP page operation), i.e. its mmap/munmap code. They asked whether the munmaps made during the close could be logged.

**Change.**
- A flag is set when `exit ()`, `_Exit ()` or `__exit_status ()` starts.
- From then on, UnixLib's `munmap` counts each call and its length. With `UnixLib$MWCTrace` set it also traces the first 16 calls ("exit: munmap" address, length) before calling ARMEABISupport.
- The running count goes on the "exit: atexit and destructors done" line. A new line, "exit: munmaps during the exit (count, bytes)", comes just before "exit: to SharedUnixLibrary".
- Without the trace variable, the cost is one flag test and two additions per munmap during an exit.
- **How to read it:**
  - if a stop comes before "to SharedUnixLibrary", it was in the program's own teardown, and the last munmap lines say which;
  - if it comes after, UnixLib was finished. What remains is ARMEABISupport freeing the task's mappings (and stacks) itself, at task end.

**Verification.** Pi 4, MWC 0.26:
- **`stg2test exitmap` (new):** its atexit handler munmaps two 1 MB mappings, and the trace shows both and "2, &200000".
- **The rest:** `Stage2`, `UpCall6` (with `fwd`), `MWCModes`, the fork and exit tests, `MWCRun`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

### P32. The exit trace names each atexit handler, destructor and .fini_array entry, and which task (`stdlib/atexit.c`, `pthread/mwcrun.c`) - commit `eed98c1`

**Why.** Strada's 18:07 close lock happened with no worker threads (`Multicore/handoffs/2026-12-04-strada-multicore-unixlib-lock-1807-workers-off-in-destructors.md`):
- **Where it stopped:** one task's trace ended inside its atexit handlers and C++ static destructors, before "done".
- **Where core 0 was:** Multicore's watchdog put it in the kernel's page-remap cache and TLB maintenance.
- **The ask:** name each handler as it runs. Several tasks also wrote to one trace file, and nothing said which line was whose.

**Change.**
- **`__cxa_finalize`:** during an exit (P31's flag, called for the whole program), it traces "exit: atexit handler (function, argument)" before each call, up to 256. That covers `atexit` functions and the C++ static destructors registered through `__cxa_atexit`.
- **The `.fini_array` runner:** it traces "exit: .fini_array entry (function, index)".
- **Every trace line now starts with whose it is:**
  - **`t` and the low 16 bits of the Wimp task handle paged in** (`Wimp_ReadSysInfo 5`);
  - **or `p` and UnixLib's pid,** when there's no task: after `Wimp_CloseDown`, or a command-line program.
- **Map the function addresses with the program's link map,** adding its load offset if it is relocated.

**Verification.** Pi 4, MWC 0.30:
- **`stg2test exitmap` with the trace:** the trace names the program's three atexit functions, including the test's own handler, and its `.fini_array` entry. Lines carry `t3A0C` until the handler's `Wimp_CloseDown`, then `p3295`.
- **The rest:** `Stage2`, `UpCall6` (with `fwd`), `MWCModes`, the fork and exit tests, `MWCRun`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

### P33. `UnixLib$ExitTicker=0` stops the thread ticker before the atexit handlers (`unix/unix.c`) - commit `7f171ff`

**Why.** At Strada's 18:07 close lock, the frames at &206B06A0/&206B06E8 on core 0's SVC stack were PThreadTicker's OS_CallEvery handler (`OS_SetCallBack`, `OS_ChangeEnvironment 16`). Core 0 was in the kernel's page-remap maintenance while a task ran its atexit handlers (`Web Browser/handoffs/2026-12-04-strada-multicore-unixlib-206b06a0-is-pthreadticker.md`). Strada asked whether the ticker still runs and switches threads during the handlers. It does: it's only stopped at the end of the exit (`__pthread_prog_fini`).

**Change.** An opt-in experiment. With `UnixLib$ExitTicker` set to `0`, `exit ()` stops the ticker before the atexit handlers and destructors run (`__pthread_stop_ticker`: OS_CallEvery, the Wimp filters, the UpCall 6 handler), and traces "exit: ticker stopped before the atexit handlers".
- **What changes for the handlers:** threads then switch only when one waits or yields. A handler that busy-waits for another thread without yielding would hang.
- **Without the variable:** nothing changes.

**Verification.** Pi 4, MWC 0.30:
- **With the variable:** `stg2test exitmap` and `exitfn` run with it set end with rc 3, with the trace line.
- **The rest:** `Stage2`, `UpCall6`, `MWCModes`, the fork and exit tests, `MWCRun`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.
- **A test-harness hang seen once:** in an earlier attempt of the same run, one `stg2test exitmap` without the variable didn't come back after its atexit handlers, holding its output file open. Run alone three times it passed, and so did the full run afterwards.

### P34. stdio: `fread` refills its buffer, and file streams get 64 KB buffers (`stdio/fread.c`, `stdio/newstream.c`) - commit `a6f007f`

**Problem.** Lumen's MWC stage 1 ran slower on the Pi than on one core: thumbnails took 39 s against 11 s, with about 93,000 SWIs forwarded to core 0 (`UnixLib/handoffs/2026-12-05-multicore-unixlib-lumen-stdio-fread-refill-and-64k-buffers.md`). Most were stdio:
- **`fread`** took what was in the buffer and read the rest **straight from the file, for exactly the size asked**. Only `getc` refilled the buffer. So libjpeg's 4 KB `fread`s made one `OS_GBPB` each, and libpng's 4–8-byte ones too.
- **Disc files had 4 KB (`BUFSIZ`) buffers.**
- **From a thread on another core,** every one of those calls is a SWI forwarded to core 0, waiting for the task's turn and within MWC's budget.

**Change.**
- **`fread`:** on a buffered **read-only** stream, a request smaller than the buffer refills the buffer with one `read ()` and copies from it, repeating as needed, as glibc does. A request as big as the buffer, or bigger, still reads straight from the file.
  - **`__offset`/`i_cnt` are kept as `__filbuf` keeps them,** so `ftell`, `fseek` and `ungetc` work as before. EOF and errors set `__eof`/`__error` with an empty buffer.
  - **Read/write streams keep the direct read,** because `fgetpos` there (an older limitation) doesn't count what is left in the read buffer.
- **`__stream_init`:** file streams (not pipes or ttys) get 64 KB buffers instead of `BUFSIZ`.
  - **`UnixLib$StdioBuf`,** read once, sets the size from 512 bytes to 1 MB.
  - **If the memory isn't there,** it falls back to `BUFSIZ`.
  - **`BUFSIZ` and `FILE` are unchanged.**
- **`fwrite` is unchanged:** with 64 KB buffers, 4 KB writes simply fill the buffer.

**Verification.**
- **Host test** (`tests/host/stdio`, now 20 checks):
  - refills: 100 bytes in 5-byte pieces is 7 `read ()`s, not 20, with the data and position right;
  - a short last refill and EOF;
  - a large request read direct;
  - a read/write stream unchanged;
  - a device that gives 3 bytes at a time.
- **Pi 4, MWC 0.30, `mwcruntest stdio`** (new, in `MWCModes`): an aux thread, 1 MB file, data and `ftell` checked.

  | | rc24 | P34 |
  |---|---|---|
  | 4 KB `fwrite`s | 269 SWIs, 1.4 s | 45 SWIs, 0.4–0.55 s |
  | 4 KB `fread`s | 524 SWIs, 425 ms | 44 SWIs, 150–180 ms |
  | 8-byte `fread`s | 262,156 SWIs, 6.9 s | 44 SWIs, 180 ms |

- **The full set passes:** `Stage2`, `UpCall6`, `MWCModes`, the fork and exit tests, `MWCRun`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch`.

### P35. `fwrite` flushes on a newline only for line-buffered streams and descriptors 0–2 (`stdio/fwrite.c`) - commit `02c0b22`

**Problem.** In the buffered path, a write ending in `\n` called `__flsbuf` on **every** stream, not only line-buffered ones. A text file written a line at a time cost one `OS_GBPB` per line, whatever its buffer size; from a thread on another core each is a SWI forwarded to core 0. SolveSpace's StepConv took 15 s for 50,000 lines (5 Dec).

**Change.** The newline flush now happens only when the stream is line buffered, or its descriptor is 0, 1 or 2. So output redirected to a file still appears line by line, and isn't lost if the program then dies by a signal. Memory streams (`fd == -1`) never flushed and still don't. Full buffers and `fflush`/`fclose` behave as before.

**Verification.**
- **Host test** (`tests/host/stdio`, now 24 checks): a fully buffered file stream writing `"ab\n"`, `"cd\n"` makes 0 flushes; a line-buffered stream makes 1; descriptor 1 makes 1.
- **Pi 4, MWC 0.30/0.34, `mwcruntest lines`** (new): 20,000 `fprintf` lines to a file, read back and checked. rc25: 453–927 ms; P35: 41–92 ms.

### P36. An aux thread spins longer for the big lock before sleeping (`pthread/mwcrun.c`) - commit `02c0b22`

**Problem.** `bkl_lock_aux` spun 100 `yield`s (well under a microsecond) once, then slept on the futex on every later try. With four threads calling `malloc` (held for under a microsecond) almost every contended call became a futex sleep and wake. CuraEngine saw about 1.1 million a slice, and 4 threads were slower per item than 1.

**Change.** An aux thread now spins up to 4000 `yield`s (about 10–20 µs on a Pi 4). It reads the lock word without storing, so the cache line isn't fought over, and tries the compare-and-swap only when the word is free. It spins again after each wake. When core 0 holds the lock it may be descheduled, so the limit stays 100 then.

**Verification.**
- **Pi 4, MWC 0.34, `mwcruntest mallocs<N>`** (new): 100,000 malloc/free pairs per thread, 1 aux thread vs 4 at once, with N busy loops between.

  | loops between | futex sleeps rc25 → P36 | 4 threads, ms rc25 → P36 |
  |---|---|---|
  | 0 | 10,566 → 95 | 229 → 191 |
  | 100 | 4,128 → 92 | 234 → 246 |
  | 400 | 1,360 → 68 | 262 → 240 |

- **Futex sleeps drop about a hundredfold. Throughput barely changes,** because the one lock still serializes `malloc`. A per-thread cache for aux threads would be the real fix for that.
- **The full set passes,** with return codes identical to rc25: `Stage2`, `UpCall6`, `MWCModes`, the fork and exit tests, `MWCRun`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch`.

### P37. Large malloc blocks get dynamic areas of their own (`stdlib/alloc.c`, `sys/brk.c`, `incl-local/unistd.h`) - commit `de0b740`

**Problem.** Strada's 128 MB zlib buffer (Octane, 5 Dec) failed with "Out of memory" once other areas sat after the heap.
- **Why:** a large request always came from the heap (dlmalloc's mmap path was off on ARMEABI, because ARMEABISupport's `mmap#N` areas were left behind at exit). A block can't cross the gap between heap segments, so a large one needed that much room directly after the heap.

**Change.**
- **The threshold:** with the heap in a dynamic area, a request of at least 16 MB goes through dlmalloc's mmap path, now backed by UnixLib's own areas (`__heap_big_map`), not ARMEABISupport's mmap.
  - **The areas:** one area wherever RISC OS puts it, named `<heap name> Block`. If one area can't be that big, a few side by side.
  - **`free`** removes them. **`realloc`** resizes the last area in place when it can, and otherwise moves the block as before.
  - **At exit,** `__dynamic_area_extra_exit` removes any left.
  - **If the areas can't be made,** the request comes from the heap as before.
  - **Up to 32 such blocks at once.**
- **`UnixLib$MallocArea`** sets the threshold in MB (1 to 1024); `0` turns it off. Read once, when malloc starts up.
- **Not without a dynamic-area heap,** and not in a forked child while it shares its parent's areas (`__dynamic_area_refcount` above 1). There nothing is made, removed or resized, so a child can't take away its parent's block; its large requests use the heap.

**Verification.**
- **Pi 4, MWC 0.35:**
  - **`mwcruntest bigblock`:** a 128 MB malloc lands in a Block area and can be written end to end; a 20 MB calloc comes back zeroed; realloc from 20 to 17 MB stays in place, and from 17 to 30 MB moves with the data kept; a 1 MB malloc still comes from the heap; an aux thread mallocs and frees 40 MB. No Block areas are left after the frees.
  - **`bigoff`:** with `UnixLib$MallocArea 0`, or without a dynamic-area heap, a 32 MB malloc makes no Block area.
  - **`bigleak` then `bigcount`:** a 20 MB block not freed before exit leaves no area behind.
  - **The exit trace** reports the block still allocated: "heap freed (large blocks) 1".
- **The rest of the set** gives the same results as rc26 (see P38 for the one sequence left out).

### P38. The exit trace says whether the heap's areas were removed (`unix/unix.c`) - commit `de0b740`

**Problem.** Strada once found about 450 MB of one task's heap and mmap areas left after a session (5 Dec), and couldn't tell which exit path had left them.

**Change.** With `UnixLib$MWCTrace` set:
- **When the areas are removed,** the line reads "exit: heap freed (large blocks)" and gives the number of P37 blocks still allocated.
- **When they're kept,** the line says the heap was kept because a forked child still shares it, with the share count. `__dynamic_area_exit` removes the areas only when `__dynamic_area_refcount` reaches 0.
- **The "exit again" path (P27)** reports the same way.

**Verification.** Seen in the Pi traces above ("heap freed (large blocks) 00000000 00000000" for each normal exit).

**A hang found while testing rc27 that rc26 also has.**
- **The sequence:** four `stg2test` runs with a dynamic-area heap (exit, exitfn, and the two aux-thread faults), then `stg2test exitfn` with the trace on.
- **What happens:** the traced run sometimes stops in a file call during its exit, leaving its output and trace files open (the trace file 4–7 MB).
- **It isn't new:** rc26 does it too (1 of 3 tries on MWC 0.35), and it's in code P37 and P38 don't change. The first hang came at a different point each time.
- **rc27's full run** therefore did the dynamic-area runs and the rest of the set separately, and left out the traced `stg2test` runs after them. The traced `stg2test` runs passed on their own.
- **Passed to Multicore** for MWC 0.35.
- **Since found and fixed in UnixLib:** see P41.

### P39. A small malloc cache for each thread on another core (`stdlib/alloc.c`, `pthread/mwcrun.c`, `pthread/newnode.c`, `incl-local/pthread.h`, `incl-local/internal/mwc.h`) - commit `020eaa1`

**Problem.** malloc's lock is UnixLib's big lock, so with several aux threads calling malloc and free, every call waited for the others.
- **After P36**, the waits spin instead of sleeping, but the lock still serializes the calls.
- **CuraEngine's slicing loop on rc26** (5 Dec) took 4–5 times as long per allocation with 4 threads as with 1, so it couldn't scale past about 1.3 times.

**Change** (as glibc's tcache):
- **`free` on an aux thread** of a small block (a chunk of up to 520 bytes) keeps it in the thread's own cache, up to 16 of each size.
- **`malloc` of that size** on the same thread takes one back, without the lock.
- **A malloc that finds none** takes the lock as before, and also takes up to 4 more blocks of the size for the cache.
- **What doesn't change:**
  - To dlmalloc, a cached block is still in use, so any thread may free or realloc a block from any other.
  - Only the thread itself touches its cache, so the cache needs no lock.
  - calloc, realloc and memalign go through the locked path as before.
  - Threads on core 0, and programs without MWC, don't use the cache.
- **The cache is made** on the thread's first locked malloc. **It goes back to the heap** when the thread's node is freed (`aux_free`).
- **`UnixLib$MallocCache` set to `0`** turns it off.
- **`struct __pthread_thread`** has a new internal field, `mwc_tcache`, at the end.

**Verification.** Pi 4, MWC 0.36:
- **`mwcruntest tcache`** (new):
  - 4 aux threads, 3 rounds of new threads;
  - mallocs of 1–600 bytes, callocs checked for zeros, reallocs, and blocks passed to another thread to check and free;
  - every block's contents checked;
  - 0 wrong, three times, and with the cache off.
  - **A first version** indexed past the cache for requests of 513–519 bytes (chunk 528): `tcache` and `mwcruntest 99` faulted. This was fixed before release.
- **`mwcruntest mallocs<N>`:** 100,000 malloc/free pairs per thread, 4 threads.

  | loops between | rc27, 4 threads | P39, 4 threads | the work alone |
  |---|---|---|---|
  | 0 | 181 ms, 85 futex sleeps | 5 ms, 1 | — |
  | 100 | 197 ms, 98 | 39 ms, 0 | 34 ms |
  | 400 | 196 ms, 64 | 139 ms, 1 | 134 ms |

  With the cache off, the mallocs100 run matches rc27 (196 ms).
- **The rest of the set:** the same results as rc27 (run as in P38, with the traced `stg2test` runs first, on a fresh boot).

### P40. The aux-thread malloc cache also keeps blocks of up to 16 KB (`stdlib/alloc.c`) - commit `8f91221`

**Problem.** With rc28, CuraEngine's 4-thread slice fell from 7.0 s to 4.7 s, but its slicing loop still did twice the single-thread work.
- **Its size histogram** (5 Dec): 6.7% of the loop's 6.4 million allocations were over 512 bytes, about 425,000 a slice. These are `std::vector` buffers growing.
- **Each one** was a trip through the big lock for the malloc and another for the free.

**Change.**
- **New classes:** above P39's 64 exact bins (chunks up to 520 bytes), 20 classes a quarter of a power of two apart, for requests up to 16 KB. Their chunk sizes run from 648 to 16392, which is 8 more than the round request sizes (640, 768 … 16384) that vector growth asks for.
- **Placement:** a freed block goes in the largest class it can serve. A request takes from the smallest class that can serve it, so a block may be up to a class larger than asked for.
- **Limits:** 4 kept per class, and no extra blocks fetched on a miss. That's at most about 0.5 MB per thread.

**Verification.** Pi 4, MWC 0.36:
- **`mwcruntest tcache`** now uses a quarter of its blocks up to 20 KB, and reallocs up to 18 KB: 0 wrong, three times, and with the cache off.
- **`mwcruntest mallocsv<N>`** (new: sizes 24 bytes to 12 KB, doubling as vectors grow), 4 threads × 100,000 pairs:

  | loops between | cache off | P40 | the work alone |
  |---|---|---|---|
  | 0 | 198 ms | 13 ms | — |
  | 100 | 212 ms | 45 ms | 34 ms |
  | 400 | 206 ms | 153 ms | 134 ms |

- **The rest of the set** gives the same results as rc28.

### P41. The thread switcher doesn't preempt a thread running `exit ()` (`unix/unix.c`, `pthread/context.c`, `incl-local/pthread.h`) - commit `678ebea`

**Problem.** The intermittent hang noted under P38 (a traced `stg2test exitfn`/`exitmap`, rc26 to rc28, any MWC version).
- **What was seen:**
  - the program stopped part-way through its exit, at a different point each time (atexit handlers, `.fini_array`, after "streams closed", after "exit: status");
  - its files were left open, one with a write half done (the file extended, never written);
  - core 0 sat idle in the Wimp, the desktop carried on, and MWCUpTrace saw no UpCall 6.
- **The cause:**
  - In `exitfn`, an aux thread calls `exit (3)`, which runs on core 0 on the MWC idle thread. The program's main thread is a Wimp pump.
  - The atexit handler (as riscos-gtk's) calls `Wimp_CloseDown`.
  - Until P24 holds switching off in `__exit_status`, the thread ticker could switch to the pump thread. Its next `Wimp_Poll`, no longer a task's, never returned to the program.
  - It needed a switch to land in that window. The trace's file calls made that more likely.

**Change.**
- **`exit ()` records the core-0 thread running it** (`__ul_exit_thread`) as the exit begins.
- **`__pthread_context_switch` leaves that thread running** while it can go on.
- **Other threads still run when it waits** (a join, a mutex, a condition variable), as before, so atexit handlers that wait for threads still work. A handler that busy-waits with `sched_yield` for another core-0 thread would now spin, the same caveat as P33.
- **`UnixLib$ExitPin` set to `0`** keeps the old behaviour.

**Verification.** Pi 4, MWC 0.36, on a fresh boot:
- **Repeated traced runs:** 48 traced `stg2test exitfn`/`exitmap` runs, 16 of them straight after the faulting dynamic-area runs that used to precede the hang, 0 hangs. Before the change, about one in three hung.
- **The rest of the set:** run in its old order (traced `stg2test` first, the dynamic-area runs, then the rest), it gives the same results as rc28.

### P42. `UnixLib$LockStats`: which calls threads on other cores still take the big lock for (`pthread/mwcrun.c`, `pthread/_ints.s`, `pthread/pthinit.c`, `stdlib/alloc.c`) - commit `1bb19ab`

**Problem.** With rc29, CuraEngine's 4-thread slice still did about 1.9 times the single-thread work, with about 125,000 futex sleeps a slice. Their thread pool accounted for almost none of them (5 Dec). Nothing showed which UnixLib calls their threads were still queueing for.

**Change.** With `UnixLib$LockStats` naming a file (read once, by the first aux thread to take the lock):
- **Every outermost taking of the big lock by an aux thread is counted,** by the code that took it, with the number of times it slept for it.
  - **The code that took it** is the caller of `__pthread_disable_ints`, or of a `PTHREAD_UNSAFE` function's protection (`_ints.s` now passes the caller's return address to `__ul_bkl_protect_slow`).
  - **The table** has 128 slots and is updated with the lock held.
- **The malloc cache counts** its hits, misses, blocks kept, and frees not kept (class full, too big, or mmapped). These are counted only while the stats are on.
- **At exit,** `__pthread_prog_fini` appends the totals, the cache counts and the 40 busiest callers (as addresses, to look up in the program's symbol map) to the file. It uses the file SWIs only, after the heap has gone, as P26 does.
- **Without the variable,** each taking costs one extra load and compare.

**Verification.** Pi 4, MWC 0.36:
- **`mwcruntest mallocsv100`:** 15,233 takings, all `malloc`/`free` misses. The cache: 492,394 hits, 7,601 misses, 7,456 frees not kept because the class was full.
- **`mwcruntest 99`:** 303,580 takings, led by `pthread_mutex_lock`/`unlock` and `__pthread_lock_*` (86,064 with 6,022 sleeps; 85,493; 52,378 …).
- **The rest of the set:** the same results as rc29.

### P43. The aux-thread malloc cache is deeper, and moves blocks to and from the heap in batches (`stdlib/alloc.c`, `pthread/mwcrun.c`) - commit `5b8a69d`

**Problem.** rc30's `UnixLib$LockStats` on CuraEngine (5 Dec), 4 threads, per slice:
- **Takings:** 2.47 million takings of the big lock by aux threads, 1.74 million of them from `free` and 0.72 million from `malloc`. Mutexes accounted for about 3,000.
- **The cache:** 1.93 million frees found their size already full (16 kept, or 4 above 512 bytes), against 91% hits.
- **Why:** CuraEngine frees a layer's polylines and vectors in a burst, far more of one size than the cache kept, so most of the burst went one by one through the lock. The next layer's mallocs then missed.

**Change** (as tcmalloc and jemalloc do):
- **Deeper sizes:** each size keeps up to 64 blocks (chunks up to 264 bytes), 32 (to 520) or 8 (the larger classes), and at most 1 MB per thread in all.
- **Batched frees:** a free that finds its size full gives half of that size back to the heap under **one** taking of the lock. If the thread's bytes are still over the limit, it also gives back from the largest sizes. Then it keeps the block.
- **Batched mallocs:** a malloc that misses takes half a size's worth (32, 16 or 4 blocks) under its one taking.
- **Larger classes:** a miss on a larger class asks the heap for the whole class size, so the block returns to the same class when freed.
- **LockStats** also counts the blocks given back.

**Verification.** Pi 4, MWC 0.36:
- **`mwcruntest bursts`** (new): 4 aux threads each, 50 times, malloc 2,000 blocks of 8 bytes to 3 KB, then free them all.

  | | time | big-lock takings | frees not kept / given back |
  |---|---|---|---|
  | rc30 | 388 ms | 446,165 | 348,888 frees not kept |
  | P43 | **102 ms** | **31,773** | 16,743 batches of 283,520 blocks |
  | P43, cache off | 216 ms | — | — |

- **`tcache`, `mallocs`, `mallocsv`:** as rc30.
- **The rest of the set:** the same results as rc30.

### P44. `select` and `poll` on a thread on another core sleep between checks (`unix/ul_select.c`) - commit `7275d98`

**Problem.** Found by Strada (6 Dec), with WebKit's main thread on a worker core.
- **How `select` waits:** while nothing is ready it loops: `Socket_Select` with a zero timeout, `clock ()` for the timeout, then `pthread_yield ()`.
- **On an aux thread:** the first two are SWIs carried out on core 0, and `pthread_yield` returns at once when nothing else is waiting for that core. `poll` goes through `select`.
- **The cost:** one thread waiting kept core 0 serving its SWIs for the whole wait, about 51,000 a second. Strada's network task took 186 s to start instead of about 1 s.

**Change.**
- **On an aux thread, the loop sleeps on its own core between checks,** with a futex wait (`__ul_mwc_sleep_ns`). The sleep starts at 1 ms, doubles to 10 ms while nothing is ready, and never runs past the timeout.
- **Threads on core 0 still yield,** as before.

**Verification.** Pi 4, MWC 0.36, `mwcruntest selwait` (new): an aux thread waits 300 ms in `select`, then in `poll`, on a UDP socket with nothing to read.

| | select | poll |
|---|---|---|
| rc31 | 312 ms, 13,866 SWIs to core 0 | 319 ms, 13,760 |
| P44 | 305–314 ms, 24–25 | 302–313 ms, 24–25 |

- **The rest of the set:** the same results as rc31.

### P45. `__pthread_block` backs off when FutexWait doesn't sleep, and counts why (`pthread/mwcrun.c`) - commit `00d7927`

**Problem.** Strada (6 Dec, stage 2, rc31, MWC 0.36): GLib's "gmain" thread, an aux thread made by an aux thread, sat idle in GLib's poll.
- **What it did:** it went round `__pthread_block` for good, 26.6 million slices in 50 s, keeping a worker core busy.
- **The samples** alternated between just after `MWC_FutexWait` and just after `MWC_Yield`, i.e. the loop's `r < 0` ("shouldn't happen") path.
- **Before:** results 1 (value differed) and 3 (word unreadable) went round again without even yielding.

**Change.**
- **A wait that doesn't sleep backs off:**
  - after an error or an unreadable word, it yields;
  - after 64 rounds in a row that didn't sleep, it yields;
  - past 4,096 such rounds it also sleeps 1 ms with a deadline (`__ul_mwc_sleep_ns`).
- **Recording:** the results are counted (woken, differed, unreadable, timed out, errors), and the first error's number and message are kept. They're written as a line in `UnixLib$LockStats`' file (P42).
- **The cause isn't known yet:** MWC's FutexWait is documented never to set V. Multicore has been asked what SPSR a woken FutexWait returns with.

**Verification.** Pi 4, MWC 0.36:
- **`mwcruntest nestwait`** (new): an aux thread's child waits 1.5 s on a condition variable. It woke after 1,500 ms, with LockStats showing "woken 1 … errors 0". It didn't reproduce Strada's spin.
- **`mwcruntest 99` with LockStats:** woken 3,304, differed 7, timed out 1, errors 0.
- **The rest of the set:** the same results as rc32.

### P46. `_exit` and fatal exits are pinned and recorded before anything can switch (`unix/unix.c`) - commit `4337ba8`

**Problem.** Strada (6 Dec, stage 2: WebKit's main thread on a worker) called `_exit (0)` on its worker after Octane.
- **What the trace showed:** "exit: asked for by an aux thread", then "exit: status 0", then a second "exit: status &100" (another thread's `exit (1)`), and nothing after.
- **What was left:** with no "heap freed" line, the task's heap and mmap areas stayed behind, about 600 MB. The next start failed with "Unable to allocate logical address space".
- **Why:** `__exit_status` wrote its first trace line (file SWIs, where the ticker can switch threads) before recording the process as exiting, and P41's pinning applied only to `exit ()`. So another core-0 thread could run and begin a second exit that P27 didn't recognise as one.

**Change.**
- **`__exit_status` now pins the exiting thread first,** with the same rule and `UnixLib$ExitPin` as P41 (now one function, `exit_pin`).
- **It records the process as exiting (P27's `exit_proc`) before its first trace line,** so a second exit takes P27's "leave at once" path. That path removes the heap's areas.

**Verification.** Pi 4, MWC 0.36: `stg2test exit` (an aux thread's `_exit`) and the traced runs. All 16 traced runs show "exit: status" and "heap freed (large blocks)". The rest of the set gives the same results as rc33. The two-exits race wasn't reproduced here.

### P47. The time of day on a thread on another core without a SWI per read (`pthread/mwcrun.c`, `time/clk_gettime.c`, `time/gettod.c`, `time/time.c`) - commit `615304f`

**Problem.** `CLOCK_REALTIME`, `gettimeofday` and `time` were each an `OS_Word 14`, carried out on core 0 when called from an aux thread. Each waits for the task's turn there, typically 2–15 ms.
- **How often WebKit reads it:** `Date.now ()`, several times a frame, and every timed wait (ParkingLot, `pthread_cond_timedwait`). A 1 ms timed wait could take tens of ms (Strada, 6 Dec).

**Change.**
- **The anchor:** on an aux thread, these read an anchor, one `OS_Word 14` reading taken by an aux thread and timed at the middle of its forwarded call. They add the counter's movement since. The anchor is kept for 10 s, then read again.
- **Publishing:** it's published under a sequence count (a writer takes the count odd with a compare-and-swap).
- **Precision:** better than the RISC OS clock's centisecond, and it follows the clock to within the time a forwarded call takes. A change to the clock is seen within 10 s.
- **Core 0 is unchanged.**

**Verification.** Pi 4, MWC 0.36, `mwcruntest walltime` (new): an aux thread reads all three 10,000 times each.
- **3 SWIs to core 0,** against one per read before.
- **9 ms in all.**
- **Never back by more than 0 ms.** All three agree, and core 0's reading afterwards is 0–10 ms later.
- **Unchanged:** `timedms` and the `99` clock stage are as before.

### P48. With MWC on, the heap grows by at least 1 MB more than asked (`stdlib/alloc.c`) - commit `ffa2be8`

**Problem.** Every heap growth is an `OS_ChangeDynamicArea`. From an aux thread, that's a SWI carried out on core 0 with the big lock held, and every other thread waits. dlmalloc's top pad was 0, so the heap grew 32 KB at a time (Strada, 6 Dec).

**Change.**
- **The top pad is 1 MB** when MWC is first used (`__ul_malloc_no_trim`), if the heap is in a dynamic area.
- **Why only then:** trimming is already off under MWC, so this costs at most 1 MB of the heap's area. With the heap in the wimpslot it's left at 0, where a padded growth near the slot's limit could fail when the exact one fits.

**Verification.** The full set (with `bursts` and `bigblock` on a dynamic-area heap) gives the same results as rc33.

### P49. Counter ticks to nanoseconds by a multiply and shift (`pthread/mwcrun.c`) - commit `615304f`

**Problem.** The aux monotonic clock's `ticks_to_ns` made four 64-bit divides, and Strada reads it thousands of times a second.

**Change.**
- **A multiplier is worked out once:** 10^9 · 2^24 / freq, rounded.
- **The conversion is two 32×32 multiplies and shifts.** It stays monotonic, and the error is about 12 µs after 5 hours of counting at 54 MHz.
- **A counter under 4 MHz** keeps the divides.

**Verification.** The same results as rc33 (`99`'s clock stage, `timedms`, `walltime`).

### P50. The flags are cleared before MWC's worker SWIs whose V UnixLib reads (`pthread/mwcrun.c`) - commit `932a059`

**Problem.** Multicore (6 Dec, with Strada's `__pthread_block` spin):
- **MWC's behaviour up to 0.37:** a SWI answered on the worker returned with the flags it was called with. Their test20 had `XMWC_Yield` come back with V still set 15 times in 15.
- **The risk for UnixLib:** `futex_wait`/`futex_wake` read V after the SWI (`mvnvs r0, #0`). So a V left set by the code just before the SWI would have read as an error. MWC 0.38 clears V itself.

**Change.** `futex_wait`, `futex_wait_err` (P45) and `futex_wake` clear the flags (`msr APSR_nzcvq, #0`) just before the SWI. That's correct whatever MWC version is loaded.

**Verification.** Pi 4, MWC 0.38: the full set gives the same results as rc34.

### P51. `pthread_cond_timedwait` never times out before its deadline on `CLOCK_MONOTONIC` (`pthread/cond.c`) - commit `542f50d`

**Problem.**
- **How the deadline is kept:** with MWC, a timed condition wait's deadline is kept in the counter's ticks (P20). Core 0's `CLOCK_MONOTONIC` (the HAL timer, interpolated) and the counter can differ by some parts per million.
- **What showed it:** with MWC 0.38's quicker wakes, `mwcruntest timedms`' 50 ms waits on core 0 ended a microsecond early by the caller's clock (49,998–49,999 µs, 4 tries in 4). rc34's binary fails the same way under 0.38, and passed under 0.36 (50,005 µs).
- **Why it matters:** POSIX doesn't allow a timed wait to report a timeout before its deadline.

**Change.**
- **When a wait times out on a `CLOCK_MONOTONIC` condition,** the clock is read again. A few microseconds short are waited out.
- **More than 2 ms short:** it's reported as a spurious wakeup (0) rather than `ETIMEDOUT`, so the caller waits again for the rest.
- **`CLOCK_REALTIME` isn't checked:** core 0 reads it only to the centisecond, so a check would hold short waits back by up to 10 ms.

**Verification.** Pi 4, MWC 0.38, `timedms` four times each:

| | 50 ms waits on core 0 |
|---|---|
| rc34 | 49,998–49,999 µs (fail) |
| P51 | 50,001 µs |

The 1 ms waits are unchanged (1,003–1,004 µs on core 0, 1,213–1,218 µs on another core). The full set gives the same results as rc34.

### P52. `mallinfo`, `malloc_stats` and `UnixLib$MallocStats` (`stdlib/alloc.c`, `sys/brk.c`, `include/malloc.h`) - commit `0cec7f9`

**Problem.**
- **Strada's Speedometer runs slow down iteration by iteration** (15.5 to 4–7 runs a minute) while JavaScriptCore's heap stays flat. Strada suspects dlmalloc 2.7.2's large bins: keeping them sorted, and merging the fast bins, cost more as the heap fragments.
- **There was no way to look.** `mallinfo ()` and `malloc_stats ()` were declared in dlmalloc but never defined in UnixLib.
- **Strada's stage-2 run ran out of memory with 1 GB free.** Nothing recorded why the heap couldn't grow.

**Change.**
- **`mallinfo ()` and `malloc_stats ()`** are defined, with `struct mallinfo` in `<malloc.h>` (glibc's layout). `arena` is the heap taken with sbrk; `hblks`/`hblkhd` are blocks in areas of their own (P37). libtool `-version-info` 13:0:8.
- **Counts of malloc's work are kept** (a few increments under malloc's lock): calls that reach the heap, fast-bin merges on a large request and on a free that makes a chunk of 128 KB or more (and the chunks merged), unsorted chunks binned, large-bin inserts and the steps their sorting took, large-bin scans and their steps, sbrk calls and failures, failed requests and the last size.
- **`sys/brk.c` records the last error RISC OS gave the heap:** growing an area (the SWI's error), or no address space for even a 1 MB area.
- **`*Set UnixLib$MallocStats <file>`** before a program starts. A line is added to the file every 5 seconds (`UnixLib$MallocStatsEvery <seconds>`, 1–3600) while the program mallocs, and one at exit while the heap is still there. Each line has:
  - the heap: its size, its areas' size and the address space their maxima hold, and segments;
  - in use, free, the top chunk, the free chunks by kind with their bytes, and the largest;
  - mapped blocks and Block areas;
  - the counts since the previous line;
  - failed requests and the last heap error.
- **How it's written:** with the file SWIs (no stdio, no heap) and malloc's lock held. The time is looked at once every 4,096 calls. Each line walks the free chunks.

**Verification.** Pi 4, MWC 0.38, `mwcruntest mstats` (new), with the heap in a dynamic area, in the application slot, and with the stats off:
- `mallinfo` adds up (in use + free = arena) before and after a 1 MB block, and after two threads (one on another core) churn about 14 million blocks of mixed sizes for 2.5 s.
- The file gets a line a second and one at exit. In that churn, about 720,000 large-bin inserts took 4.4 million sorting steps (6 a chunk).
- `auxabort`, `auxfault` and `auxtrap` (new) check P46 against a crash on another core. An aux thread with a 20 MB block calls `abort ()`, reads its guard page, or runs an undefined instruction. Each time the program ends with the signal and `bigcount` finds no Block area left.
- The full set gives the same results as rc35.

### P53. malloc's large bins: a ring of sizes, and 128 bins (`stdlib/alloc.c`) - commit `087fdc0`

**Problem.**
- **How dlmalloc 2.7.2 kept its large bins:** each bin of free chunks of 256 bytes and over was kept in size order by walking it chunk by chunk. That happened when a chunk went into the bin, and again when a large request searched its own bin.
- **What it cost Strada:** P52's statistics on its Speedometer runs (Pi 4, 7 Dec) showed free large chunks climbing from about 5,000 to 30,000–62,000. Steps per insert went from 45 to 1,400–1,750, and steps per search to over 1,000. The web task's malloc calls fell from 1–1.8 million to about 150,000 per 5 seconds, and the score from 12 to 4 runs a minute.

**Change.**
- **A ring of sizes, as in glibc.** In a large bin, the first chunk of each size is on a ring of the bin's sizes (`fd_nextsize`, `bk_nextsize`). These fields are in the free chunk, past `bk`, and aren't part of `MIN_CHUNK_SIZE`. An insert or a search now visits each size once, not each chunk:
  - a chunk of a size already there goes second in its size, so the ring doesn't change;
  - a search goes up the ring from the smallest size, and takes a chunk after the first of its size when there is one;
  - `unlink` puts the next chunk of the same size in a first chunk's place, or takes the size out of the ring.
- **Every large chunk put on the unsorted list has `fd_nextsize` 0,** which `unlink` checks. That's from `free`, `malloc_consolidate` and the three split remainders.
- **128 bins, not 96:** 8 a power of two from 256 bytes to 64 KB, and 4 from 64 KB to 16 MB. That spreads the sizes WebKit's DOM, strings and styles churn over twice as many bins.

**Verification.**
- **Host test (new), `tests/host/malloc`,** run by `make check`. `alloc.c` is built with fakes for the heap:
  - 2 million random mallocs, frees, reallocs, callocs and memaligns of 1 byte to 300 KB, with every block's contents checked;
  - every large bin checked 400 times: in order, the first of each size on the ring and the rest off it, the ring complete both ways, and unsorted chunks off it;
  - `mallinfo` adds up.
- **A fragmented heap:** 20,000 free chunks of 1,000 sizes, then 20,000 malloc/free pairs.

  | | Steps an insert | Steps a search |
  |---|---|---|
  | rc36 | 1,459 | 1,431 |
  | P53 | 19 | 19 |

- **Pi 4, MWC 0.38, `mwcruntest mstats`:** a large-bin insert took 1.5 steps, against 6 on rc36. Each 2.5 s churn made 2.53 million pairs on core 0, against 2.17 million on rc36.
- **The full set,** including `tcache` and `mallocs`, gives the same results as rc36.

### P54. Anonymous `mmap` in UnixLib's own area, with a cache of freed pages; malloc maps blocks of 64 KB and over there; `mallopt` (`sys/mman-pmp.c`, `sys/mman-armeabi.c`, `stdlib/alloc.c`, `include/malloc.h`) - commit `d54ae25`

**Problem.**
- **ARMEABISupport's mapping areas stay behind.** Every anonymous `mmap` went to an ARMEABISupport "mmap#N" area. Those can't be removed once made, so each program that mapped memory left areas until a restart (OpenTTD, Strada).
- **The heap never shrinks.** It's in dynamic areas that only give memory back from the top, so a large block that was freed stays with the program.
- **riscos-unixlib-web already solved both.** W29 and W34–W42 serve anonymous `mmap` from areas of the program's own and map malloc's blocks of 64 KB and over there. But every page `mmap` took and `munmap` gave back cost two or three SWIs.
  - From a thread on another core each of those SWIs waits for core 0. In Strada's stage 2 that was 11,747 calls and 1.1 s of waiting per Octane run (MWC 0.40's table, 7 Dec).

**Change.**
- **From the web tree** (W29, W34, W36, W37, W42, W47c, W48, by Andrew Youll):
  - **`sys/mman-pmp.c` serves anonymous `mmap`** from physical memory pool areas named "<program> mmap", "… mmap 2" and so on, up to 8. They're removed at exit, after a fatal signal too, with their pages given back. `munmap`, `mprotect`, `madvise`, `msync` and `mremap` work on these mappings.
  - **When the areas are full,** a mapping goes to ARMEABISupport as before.
  - **`*Set UnixLib$MMap armeabi`** gives the old way. **`UnixLib$MMapLog 1`** reports each fallback.
  - **Not brought over:** the web tree's file mappings (W33) and thread stacks (W30).
- **Areas default to 64 MB,** not 96. Each area holds its maximum of address space, and a browser with eight ran the machine out of it.
- **New: a cache of freed pages.**
  - `munmap` keeps read/write pages claimed and mapped, and `mmap` takes them first, zeroed, with no SWI.
  - Above the limit, pages are given back, highest first, down to three quarters of it. The limit is 32 MB, set with `UnixLib$MMapCache <MB>`; 0 turns the cache off.
  - Page lists carry up to 128 pages a SWI (was 64).
  - The search for free pages starts at a hint per area.
  - A page claimed but not mapped when the map SWI fails is now given back.
- **malloc (W42):** a block of 64 KB or more that the heap's top can't take is mapped in the own area, so `free` gives its memory back. P37's areas still take blocks of 16 MB and over, falling back to the own area.
- **`mallopt` (W48):** it was declared but never defined. `M_MMAP_THRESHOLD` sets the 64 KB, and `M_MMAP_MAX` limits P37's blocks (0 stops both). `<malloc.h>` now declares `mallopt` and the `M_` constants.
- **`UnixLib$MallocStats`** adds a line for the own area: maps (and how many came from the cache), unmaps, pages taken and given back, SWIs, and pages cached.
- **libtool `-version-info` 14:0:9.**

**Verification.** Pi 4, MWC 0.40.
- **`mwcruntest mapcache` (new):**
  - 1 MB mapped, filled, unmapped and mapped again comes back at the same place, all zero, from the cache, with no SWI.
  - Then 2,000 malloc/free pairs of 100 KB–2 MB, 8 blocks live, each block checked:

    | | This core | Another core |
    |---|---|---|
    | Cache on: SWIs a pair | 0.04 | 0.00 |
    | Cache on: time | 653 ms | 629 ms |
    | Cache off (`UnixLib$MMapCache 0`): SWIs a pair | 9.9 | 9.8 |
    | Cache off: time | 1,329 ms | 3,523 ms |

  - The same with the heap in the slot.
- **From the web tree:**
  - `pmptest`: zeroed, writable, a 16 MB read/write/execute block with guard pages runs code, `PROT_NONE` and back keeps contents, `mremap` in place and moved, and the area is gone after exit.
  - `bigmaptest`: 40, 128 and 70 MB in three areas of its own; after `munmap`, 100 MB in the area the 128 MB left; no "mmap#N" area made; none left after exit.
  - `heapfulltest`: with the heap capped at 8 MB, 200 MB of 64 KB blocks, twice.
- **The full set gives the same results as rc37.**

### P55. `pread`, `pwrite`, `pread64`, `pwrite64` (`unix/pread.c`, `unix/dev.c`, `include/unistd.h`) - commit `45b8ea1`

**Problem.** UnixLib had no `pread` or `pwrite`. Programs had to `lseek`, `read` and `lseek` back, and another thread could move the position in between. SQLite and other libraries use `pread`/`pwrite` when they're there.

**Change (from riscos-unixlib-web W41, by Andrew Youll).**
- **How it works:** read or write at an offset without moving the descriptor's position. The switcher is held off while `OS_GBPB` 3 or 1 runs and the file pointer is put back, so other threads never see the position move.
- **RISC OS files only:** other descriptors give `ESPIPE`, as POSIX says. A position remembered past the end of the file isn't touched.
- **libtool `-version-info` 15:0:10.**

**Verification.** Pi 4, MWC 0.40, `preadtest` (from the web tree), all checks ok:
- the position is unchanged after a `pread` and after a `pwrite`;
- the end of the file gives 0 or the rest;
- an offset of -1 gives `EINVAL`;
- a `pwrite` past the end fills the gap with zeros;
- a pipe gives `ESPIPE`;
- three threads' `pread`s and a sequential reader on one descriptor all read the right bytes.

### P56. `UnixLib$MMapTrace` (`sys/mman-armeabi.c`) - commit `90ffd52`

**Change (from riscos-unixlib-web W38).**
- **`*Set UnixLib$MMapTrace 1`** traces every `mmap`, `munmap`, `mprotect`, `madvise` and `mremap` on stderr, with its arguments and result.
- **Written with `write ()`, not stdio:** each line is formatted into a buffer of its own first. malloc maps through here (P54) with its lock held, and a stdio buffer made now would go back into malloc.

**Verification.** `pmptest` with the trace on: 16 lines, each mapping's arguments and result.

### P57. File mappings in the own area (`sys/mman-armeabi.c`, `unix/unix.c`) - commit `90ffd52`

**Problem.** Every program that mapped a file (fontconfig's caches, SQLite) left a 100 MB ARMEABISupport "mmap#0" area behind until a restart.

**Change (from riscos-unixlib-web W33).**
- **What it does:** a mapping of one of UnixLib's RISC OS files lives in the own area (P54), read in with `pread64`. A shared writable mapping is written back with `pwrite64` by `munmap`, by `msync`, and at exit (before the descriptors close).
- **Changes from W33:**
  - the descriptor's position never moves;
  - a shared writable mapping keeps a dup of its descriptor, so closing the original (as POSIX allows) or reusing its number doesn't lose or misdirect the write-back;
  - `munmap` of part of one keeps the rest, and a hole splits it in two;
  - `mremap` follows it;
  - `EACCES` for a descriptor not open as the mapping needs;
  - only the mapped bytes are written back;
  - when the table of 64 is full, the mapping goes to ARMEABISupport as before.

**Verification.** Pi 4, `fmaptest` (from the web tree, with checks added), all ok:
- private and shared mappings are in the own area, hold the file's bytes, and read zeros past its end;
- writing a private mapping leaves the file alone;
- `msync` and `munmap` write a shared one back;
- the write-back still happens after the descriptor was closed;
- `munmap` of the middle page writes it back, and both ends are still written back by their own `munmap`s;
- the file's length is unchanged;
- no "mmap#N" area is made;
- `fmaptest exit` leaves a written shared mapping, and `fmaptest check` finds it written back by the exit.

### P58. `UnixLib$Profile`: a sampling profile (`pthread/context.c`, `signal/_signal.s`, `unix/unix.c`) - commit `90ffd52`

**Change (from riscos-unixlib-web W27, W40, W43).**
- **`*Set UnixLib$Profile <prefix>`** writes "<prefix><pid>" when the program ends, however it ends. It's written from `__exit_status` here; W35's `__unixlib_at_any_exit` isn't in this tree.
- **The samples:** each ticker thread switch counts the interrupted pc, lr and three likely return addresses, weighted by the time since the last.
- **Ticks the switcher can't switch at** (pc outside the program: JIT code, ROM) are noted by `signal/_signal.s` and counted one each.
- **Limits:** only threads on core 0 are sampled, and a single-threaded program has no switches to sample.
- **The file:**
  - a `ref` line (the address of `__pthread_context_switch`);
  - a `total` line;
  - then one line per sample point: pc, lr, centiseconds, count and the three callers.

**Verification.** Pi 4, `mwcruntest profile` (two threads spinning for 1 s on core 0, then `_exit`) and `profcheck`: 104 cs in all, the heaviest line 46 cs in the spin loop.

### P59. Alt+Break's Stop ends the program as SIGKILL would (`signal/_signal.s`, `sys/_syslib.s`, `unix/unix.c`, `unix/dev.c`) - commit `874187b`

**Problem.**
- **How Stop reaches UnixLib:** the Wimp's Watchdog (Alt+Break, Stop) stops the current task with `OS_Exit` from a callback. So UnixLib's exit handler was entered with whichever thread was running stopped anywhere: inside malloc, or holding a lock.
- **What it did then:** it called `exit (EXIT_FAILURE)` on the 4 KB signal handler stack. That ran the atexit functions, C++ destructors and the stdio flush, with the other threads still being switched to.
- **The result:** on the Pi with rc39, a busy threaded program stopped that way died of "EMT trap … ARMEABISupport could not handle an abort", and left a fault box to dismiss. Strada's tasks hung the desktop.

**Change (from riscos-unixlib-web W47 and W47b, by Andrew Youll).**
- **`__h_exit` moves to the top of the main thread's stack,** recorded at start-up (`__ul_main_stack_top`), then calls `__unixlib_exit_handler`.
- **`__unixlib_exit_handler`** makes the main VFP context active, stops thread switching, and calls `__exit_status` with SIGKILL's status.
- **What `__exit_status` still does:**
  - stops threads on other cores (P17);
  - closes the descriptors, so sockets end;
  - writes back shared file mappings (P57);
  - releases the dynamic areas and the handlers.
- **Left out, because they'd use the heap** (`__unixlib_stopped`): no atexit functions or stdio flush, the `UnixLib$MallocStats` and `UnixLib$Profile` files, and an unlinked file's removal.

**Verification.** Pi 4, MWC 0.40, `stoptest` (from the web tree), stopped by Alt+Break and Stop through TestAgent, then `stoptest check`.
- **The program:** a Wimp task that holds the machine for 30 s while 3 threads malloc, one writes a stdio stream, one maps and unmaps memory and writes a shared file mapping, and one holds a mutex for ever.
- **With P59** (twice):
  - the desktop came straight back, StopTest was gone, and there was no fault box;
  - the atexit function didn't run, and no StopTest area was left;
  - the shared file mapping was written back on the way out.
- **The same program linked with rc39:** the fault box above.
- **The full set gives the same results as rc39.**

### P60. `__unixlib_mmap_cache_mb`: a program's own limit for the mmap page cache (`sys/mman-pmp.c`) - commit `ef2d6ea`

**Problem.** In Strada's stage-2 Octane run (web39 = rc38, 7 Dec), P54's page cache sat at its 32 MB limit for most of the run.
- **Hits:** 24% of maps came from the cache.
- **SWIs:** OS_DynamicArea calls fell from 11,747 to 3,324, not to nearly none.

Strada asked for a way to set the limit from the program, as it already sets its area size.

**Change.**
- **The program's own limit:** `int __unixlib_mmap_cache_mb = <MB>;` in the program sets it (0 turns the cache off, at most 4096).
- **The environment still wins:** `UnixLib$MMapCache` overrides it, for trying other sizes.
- **The default stays 32 MB.**

**Verification.** Pi 4, MWC 0.40, `mcachetest` (new), which sets 4 MB:
- 8 MB unmapped left 4,096 KB cached;
- with `UnixLib$MMapCache 16`, 8,192 KB;
- then 200 maps of 2 MB all came from the cache, with no SWI.

`mapcache`, `pmptest`, `bigmaptest`, `heapfulltest`, RunK0 and RunL3 give the same results as rc40.

### P61. `sysconf` is no longer declared `__attribute__ ((__const__))` (`include/unistd.h`) - commit `201a6d7`

**Problem.**
- **The answers change while a program runs:** `_SC_NPROCESSORS_ONLN` is 1 until `pthread_mwc_default_np (1)`, and then the workers + 1 (rc9). `_SC_OPEN_MAX` follows `setrlimit`.
- **Declared const,** GCC may reuse an earlier answer, or call `sysconf` before the call that changes it.
- **Found by the Octave port (7 Dec):** its OpenBLAS benchmark opted in and then asked, but the compiled code asked first, so it saw 1 processor on a Pi 4 with MWC. The documented MWC pattern (Reel, CuraEngine) is open to the same thing.

**Change.** Declared with `__THROW` only, as glibc does. A header change only, so programs pick it up when they're rebuilt.

**Verification.**
- **`sysconftest` (new):** `sysconf`, opt in, `sysconf` again, at `-O2`. With the old header GCC emits one call to `sysconf`; with the new one, two.
- **On the Pi 4 (MWC 0.40):** 1 processor before the opt-in, 4 after.

### P62. Threads on core 0 get P39's malloc cache too (`stdlib/alloc.c`, `pthread/context.c`) - commit `f7e08e2`

**Problem.**
- **Measured by Strada (7 Dec)** with 1,000,000 free/malloc pairs of 16–512 bytes:

  | Where | Time |
  |---|---|
  | Worker thread | 65 ms |
  | Main thread, before any worker thread | 208 ms |
  | Main thread, after a worker thread has existed | 380 ms |

- **Why:** core-0 threads had no cache, so every call took the lock, and once MWC had run a thread, the big cross-core lock too.
- **Who pays it:** WebKit's main thread in normal mode always does, and so do other programs' core-0 threads (SolveSpace, CuraEngine, Lumen).

**Change.**
- **`tc_thread` now gives the running thread on core 0** as well as an aux thread.
- **No lock is needed:** a core-0 thread can be switched by the ticker at any point, but only the thread itself uses its cache, and a thread switched away and back is still the running thread. So the lookup and the cache are safe without a lock.
- **A finished core-0 thread's cache goes back to the heap** in `__pthread_cleanup_idle`, when it can no longer run.
- **With one thread** (the thread system not running), the miss path takes no lock, as malloc's own doesn't.
- **`UnixLib$MallocCache 0`** still turns the caches off.

**Verification.** Pi 4, MWC 0.40, `mwcruntest mallocs0` (new), times in ms:

| | Main thread, before a worker | Worker | Main thread, after | Another core-0 thread |
|---|---|---|---|---|
| rc42, 16–512 bytes | 210 | 51 | 383 | 385 |
| P62, 16–512 bytes | 49 | 50 | 52 | 54 |
| rc42, 1–8 KB | 410 | 139 | 409 | 407 |
| P62, 1–8 KB | 138 | 145 | 138 | 139 |

- **With the cache off** (`UnixLib$MallocCache 0`), the times are as rc42's.
- **`tcache0` (new):** 4 core-0 threads pass blocks between them for 3 rounds, with every block checked: 0 wrong, three times.
- **The full set,** including `tcache` and `mallocs`, gives the same results as rc42.

### P63. The malloc cache's thread lookup reads the MWC register once (`stdlib/alloc.c`) - commit `986bba6`

**Problem.** Strada (8 Dec) measured a worker's free/malloc pairs 10–18% slower with P62 than before it: 77 against 65 ms (16–512 bytes) and 142 against 132 ms (1–8 KB). P62's `tc_thread` read the register through `__ul_mwc_thread`, then on core 0 again through `__pthread_running_thread`'s macro (which reads it once more), and GCC laid out the worker's path with two extra taken branches.

**Change.** `tc_thread` reads the register once, with the worker's answer first in a straight line (`__builtin_expect`), and on core 0 reads the switcher's `__pthread_running_thread` variable directly (an `__asm__` name for it, as the macro hides it). A worker's `malloc` and `free` compile to the same code as before P62.

**Verification.** Pi 4, MWC 0.40, `mwcruntest mallocs0`, two runs each, ms:

| | Main thread | Worker | Main thread again | Another core-0 thread |
|---|---|---|---|---|
| rc43, 16–512 bytes | 49–50 | 51 | 52 | 55 |
| P63, 16–512 bytes | 50 | 51 | 51 | 53–54 |
| rc43, 1–8 KB | 138 | 135–136 | 138–139 | 139 |
| P63, 1–8 KB | 137 | 133–134 | 137 | 141 |

Our test didn't show Strada's 10–18% on rc43; P63 removes the extra work that was there.

### P64. The pthread types are in `<bits/pthreadtypes.h>` (`include/bits/pthreadtypes.h`, `pthread.h`, `stdio.h`, `signal.h`, `errno.h`, `semaphore.h`) - commit `7fb8b07`

**Problem.** The GNU Octave port (8 Dec, its item 10). `<stdio.h>`, `<signal.h>`, `<errno.h>` and `<semaphore.h>` got `pthread_t` by including `<pthread.h>` part-way (`__need_pthread_t`). Two failures with gnulib:
- **A `<pthread.h>` wrapper** (gnulib's) took that part-way include for the real one, so a later `#include <pthread.h>` declared nothing: no `pthread_mutex_lock`, `PTHREAD_MUTEX_INITIALIZER`, `PTHREAD_ONCE_INIT`, `pthread_mutexattr_gettype`.
- **A cycle** `<pthread.h>` → `<sched.h>` → `<sys/types.h>` → `<sys/select.h>` → `<sys/time.h>` → `<signal.h>` → `<pthread.h>` (still being read) left `pthread_t` unknown in `pthread_kill`'s declaration.

**Change.**
- **The types block moved, unchanged,** from `<pthread.h>` into `<bits/pthreadtypes.h>`, as glibc has them. Still guarded by `__pthread_t_defined`. It includes only `<features.h>`, `<stddef.h>` (`size_t`), `<time.h>` (`clock_t`, `clockid_t`) and `<bits/sched.h>`: nothing that leads back to `<pthread.h>` or `<signal.h>`.
- **The four headers include it**, and `<sched.h>`, which the part-way include brought, so nothing they made visible before goes missing.
- **`<pthread.h>` includes it.** A program that defines `__need_pthread_t` itself still gets the types alone.
- **No layout changes:** the same types, in the same order.

**Verification.** `tests/abi/check.sh` 11: a gnulib-style wrapper (`tests/abi/gnulibwrap/pthread.h`, one `#include_next` inside its own guard) after the four headers, in C and C++ (`p64wrap.c`); with rc43's headers it fails to compile. `<signal.h>` alone (`p64sig.c`). What `<stdio.h>` brought before: `size_t`, `clock_t`, `clockid_t`, `pthread_t`, `sched_yield` (`p64old.c`).

### P65. `<stdio_ext.h>` in full (`include/stdio_ext.h`, `stdio/fbufsize.c` and 11 more) - commit `7fb8b07`

**Problem.** The Octave port's item 11. `<stdio_ext.h>` was `#if 0`'d apart from `__fpurge`. gnulib's `freading`, `fseterr`, `freadahead`, `fseeko` and others then `#error` unless taught UnixLib's `FILE`; the port taught them.

**Change.**
- **glibc's functions:** `__fbufsize`, `__freading`, `__fwriting`, `__freadable`, `__fwritable`, `__flbf`, `__fpending`, `_flushlbf`, `__fsetlocking`, and the `FSETLOCKING_*` constants.
- **musl's:** `__freadahead`, `__freadptr`, `__freadptrinc`, `__fseterr`, which gnulib uses when it finds them.
- **"Last operation."** UnixLib keeps input and output buffers apart and doesn't record which came last. So `__freading` means: opened read-only, or input is buffered (or pushed back by `ungetc`). `__fwriting` means: opened write-only, or output is buffered and not yet written.
- **`ungetc`'s character** counts in `__freadahead`; `__freadptr` gives it on its own first; `__freadptrinc` over it restores the buffer, as `__filbuf` does.
- **`__fsetlocking`** returns `FSETLOCKING_INTERNAL` and changes nothing (glibc allows this): the streams always lock themselves.
- **One function to a file,** so a program with its own copy of one (gnulib's `__fpending`, built where it was missing) still links with the rest.
- **Not for SCL:** declared under `#ifndef __TARGET_SCL__`, as before only `__fpurge` was.

**Verification.** `gnuxtest` (new) on a `w+` file, a read-only and a write-only stream, and a line-buffered one: 23 checks, all right. `tests/abi/p68own.c` links a program that defines `__fpending` and uses `__freading`.

### P66. `getlocalename_l` (`locale/setlocale.c`, `include/locale.h`) - commit `7fb8b07`

**Problem.** The Octave port's item 12: no way to get a `locale_t`'s name. gnulib's `getlocalename_l` and `localename` modules wrap `newlocale`, `duplocale` and `freelocale` to remember names otherwise.

**Change.** POSIX 2024's `getlocalename_l (category, locale)`: the name `setlocale (category, NULL)` would give for that locale (`LC_GLOBAL_LOCALE` for the global one). `LC_ALL` gives the composite string `setlocale (LC_ALL, NULL)` would. A bad category or a null locale: `NULL`, `EINVAL`. The names come from territory numbers, so each distinct string is kept once, for the life of the program, in a list an atomic compare-and-swap adds to. The pointer outlives the locale, which more than meets POSIX.

**Verification.** `gnuxtest`: the global locale's names match `setlocale`'s, before and after `setlocale (LC_ALL, "")` ("en-GB" on the Pi); the same pointer twice; "C" from `newlocale (LC_ALL_MASK, "C", 0)`, still valid after `freelocale`; `EINVAL` for category 99.

### P67. `mprotect` and `madvise` aren't stubs on EABI (`gen-auto.pl`) - commit `7fb8b07`

**Problem.** The Octave port's item 13: `<unixlib/stubs.h>` defined `__stub_mprotect` and `__stub_madvise`, so autoconf's "choke me" check said they always fail. They came from `sys/mman.c`, which only the non-EABI build compiles; on EABI `sys/mman-armeabi.c` has real ones (P54 and ARMEABISupport). `gen-auto.pl` scanned every `.c` file.

**Change.** `gen-auto.pl` puts the stubs of the files built only without EABI (`sys/mman.c`) under `#ifndef __ARM_EABI__`. The other stubs (`link`, `setsid`, `chown`, `mknod` ...) are as before: they are stubs.

**Verification.** `tests/abi/p67stubs.c` against the built `stubs.h`: no `__stub_mprotect` or `__stub_madvise`, `__stub_link` still there.

### P68. Functions gnulib had to supply (`time/timespec_get.c`, `stdlib/`, `unix/`, `pwd/getlogin_r.c`, `pthread/spin.c`, `include/sys/random.h`) - commit `7fb8b07`

**Problem.** The Octave port's item 14 (and items 6–8 from libgfortran's configure): gnulib replaced all of these.

**Change.**
- **`timespec_get`:** `<time.h>` defined `TIME_UTC` but declared `timespec_get` only for the SCL build, and UnixLib had no `timespec_get`. Now `clock_gettime (CLOCK_REALTIME)` for `TIME_UTC`, 0 for anything else.
- **`reallocarray`** (BSD, glibc, POSIX 2024): `ENOMEM` if `nmemb * size` overflows.
- **`canonicalize_file_name`:** `realpath (name, NULL)`.
- **`secure_getenv`:** `getenv` (no set-user-ID programs on RISC OS).
- **`mkostemp`, `mkostemp64`:** `mkstemp` with `O_APPEND`, `O_CLOEXEC` and the like added.
- **`getlogin_r`:** `getlogin` into the caller's buffer; `ERANGE` if too small.
- **`eaccess`, `euidaccess`:** `access` (one user).
- **`getrandom`, `getentropy`** (new `<sys/random.h>`; `getentropy` also in `<unistd.h>`): bytes from the CryptRandom module, as `/dev/urandom` gives, loading it if need be. The flags change nothing (it doesn't block). `getentropy` over 256 bytes: `EIO`, as glibc.
- **`pthread_spin_init`, `_destroy`, `_lock`, `_trylock`, `_unlock`,** with `pthread_spinlock_t` (`volatile int`, as glibc) in `<bits/pthreadtypes.h>`. An atomic exchange, so it works between threads on any core; a waiter tries 64 more times and then yields (on core 0 the holder can't run until it does).
- **Each in a file of its own,** for the same reason as P65.
- **libtool `-version-info` 16:0:11** (functions added).

**Not done:** `strptime`, the `*at` functions (`openat`, `fstatat` ...), `posix_spawn`, `sched_getaffinity`: larger, and gnulib's replacements work. `link` stays a stub (FileCore has no hard links); `setsid` too.

**Verification.**
- **`gnuxtest` (new),** Pi 4: 49 checks in all, 0 wrong. 1000 random bytes twice differ; four core-0 threads take a spin lock 100,000 times each, yielding while holding it: 400,000 exactly, in 25 ms.
- **`mwcruntest spinlock` (new):** 3 aux threads and 2 core-0 threads, 200,000 each: 1,000,000 exactly, in 96–101 ms, twice.
- **`tests/abi/check.sh` 11:** every new function declared and linked (`p68new.c`, with `-Werror=implicit-function-declaration`); a program with its own `mkostemp` still links (`p68own.c`).
- **The full set** (K0, L9, L1, L0, L3, N0, P0) gives the same results as rc43.

### P69. `clock ()` counts from the program's start (`time/clock.c`, `unix/unix.c`, and the library's own timing) - commit `1364f70`

**Problem.** The GNU Octave port (8 Dec, its item 16). `clock ()` returned `OS_ReadMonotonicTime` as it is (or the same from the counter on another core), counting from the machine's start. `getrusage (RUSAGE_SELF)` puts `clock ()` into `ru_utime`, and `times ()` into `tms_utime`, so a program's "processor time" was the machine's uptime: Octave's `cputime` reported 72,113 s at start-up. C means `clock ()` as the processor time the program has used.

**Change.**
- **`clock ()` subtracts its value when the program started,** taken at the top of `__unixinit` (`__ul_clock_base`). RISC OS can't separate a program's processor time from the time it has been running, so it is that. Differences between two calls are as before.
- **The library's own timing keeps the machine-based count,** now called `__ul_clock_os ()` (the old `clock ()`). Its users: the switcher's `condtimeout` (`pthread/context.c`, `upcall6.c`, `cond.c`, `sem.c`), MWC's centisecond anchor (`mwcrun.c`'s `clock_to_ticks` compares the two), `sleep`, `select`, the tty and sound drivers, and the centisecond `CLOCK_MONOTONIC` fallback. Their base doesn't change, so nothing that mixes their values with MWC's moves.
- **`getrusage` and `times`** use `clock ()`, so they count from the start too.

**Verification.** `attest` (new) on the Pi: `clock ()` is 0 at start (was about 7,695,200), `ru_utime` 0.000000 s; 30 cs over 300 ms of `CLOCK_MONOTONIC`. `mwcruntest timedms` (1 ms waits: 1005 us on core 0, 1216 us on another core; 50 ms: 50006 us) and `walltime` as before; the full set as rc44.

### P70. The `*at` functions (`unix/atpath.c`, `unix/openat.c` and 12 more; `fcntl.h`, `sys/stat.h`, `unistd.h`, `stdio.h`) - commit `1364f70`

**Problem.** Missing (Octave's item 14; Multicore's sysbench and 7-Zip builds, 8 Dec): `openat`, `fstatat`, `utimensat`, `futimens`, `AT_FDCWD` and the rest. gnulib replaced them; other programs failed to build.

**Change.**
- **New:** `openat` (and `openat64`), `fstatat` (and `__unixlib_fstatat64`, which `fstatat` and `fstatat64` go to with `_FILE_OFFSET_BITS=64` / `_LARGEFILE64_SOURCE`, as `stat` does), `faccessat`, `fchmodat`, `fchownat`, `mkdirat`, `unlinkat`, `renameat`, `readlinkat`, `symlinkat`, `utimensat`, `futimens`.
- **Constants (glibc's values):** `AT_FDCWD`, `AT_SYMLINK_NOFOLLOW`, `AT_REMOVEDIR`, `AT_EACCESS`, `AT_SYMLINK_FOLLOW` in `<fcntl.h>`; `UTIME_NOW`, `UTIME_OMIT` in `<sys/stat.h>`. Declared for `__USE_ATFILE` or `__USE_XOPEN2K8`, not for SCL.
- **`DIRFD`:** `AT_FDCWD`, or a directory opened with `open ()` (UnixLib keeps its canonical name, as `fchdir` uses). That name, made a Unix path with `__unixify_std`, is joined to a relative `PATH` and the plain function called. A `PATH` that is absolute (`/`, or a RISC OS path: a filing system or path variable, `$`, `<`, `%`, `&`, `@`, `\`, `^`) ignores `DIRFD`. `EBADF` for a bad `DIRFD`, `ENOTDIR` for a file's descriptor, `ENOENT` for `""`.
- **Times:** RISC OS keeps one time, the modification time, to the centisecond. `utimensat` and `futimens` set it from `TIMES[1]`; `UTIME_OMIT` there leaves it (once the file is known to exist); `UTIME_NOW` or `TIMES` NULL sets it to now; a bad `tv_nsec` is `EINVAL`. `futimens` takes a RISC OS file's or directory's descriptor (its canonical name).
- **Flags:** `fstatat`'s `AT_SYMLINK_NOFOLLOW` is `lstat`; `unlinkat`'s `AT_REMOVEDIR` is `rmdir`; `faccessat`'s `AT_EACCESS` makes no difference (one user); `fchmodat` with `AT_SYMLINK_NOFOLLOW` is `EOPNOTSUPP` (as glibc on Linux); other flags `EINVAL`.
- **One function to a file,** so a program with gnulib's copy of one still links.

**Not done:** `fdopendir` (UnixLib's directory descriptor and `DIR` would both own the same stream), `linkat` (`link` is a stub), `mknodat`, `mkfifoat`.

**Verification.** `attest` on the Pi (45 checks in all, 0 wrong). On a directory opened with `open ()`: `openat` (`O_CREAT`), `fstatat` (and `AT_SYMLINK_NOFOLLOW`), `faccessat`, `fchmodat` (0444 then not writable), `mkdirat`, `renameat`, `openat` of a path below and of a subdirectory used as `DIRFD`, `readlinkat` (`EINVAL` on a plain file), `utimensat` (a set time read back by `stat`, `UTIME_OMIT`, `UTIME_NOW`, bad `tv_nsec`), `futimens` (a file and the directory), `ENOTDIR`, `EBADF`, an absolute path with a bad `DIRFD`, `AT_FDCWD`, `""`, `unlinkat` (and `AT_REMOVEDIR`). `tests/abi/check.sh` 12: declared and linked; glibc's values; the LFS redirects.

### P71. `<sys/sysinfo.h>` (`unix/sysinfo.c`, `getnprocs.c`, `getphyspages.c`) - commit `1364f70`

**Problem.** Multicore (8 Dec): no `<sys/sysinfo.h>` / `sysinfo ()` for sysbench and 7-Zip.

**Change.** As glibc: `struct sysinfo` (glibc's 32-bit layout, 64 bytes), `sysinfo ()`, `get_nprocs ()`, `get_nprocs_conf ()`, `get_phys_pages ()`, `get_avphys_pages ()`.
- **Memory** in pages (`mem_unit` the page size): RAM from `OS_ReadMemMapInfo`, free from the free pool (dynamic area 6).
- **`uptime`:** seconds since the machine started.
- **Loads, shared, buffer, swap and high memory:** 0. `procs` is 1.
- **`get_nprocs`:** `sysconf (_SC_NPROCESSORS_ONLN)`, so 1 until the program opts in to MWC.

**Verification.** `attest` on the Pi 4: uptime 76,952 s, 490,240 pages of 4096 bytes, 451,770 free; `get_phys_pages` agrees; `sizeof (struct sysinfo)` 64.

### P72. `CLOCK_MONOTONIC` on core 0 from the counter, with MWC 0.41 (`time/clk_gettime.c`, `pthread/mwcrun.c`) - commit `ea5e38d`

**Problem.** Multicore (8 Dec): sysbench's memory test on a core-0 thread spent most of its time in `clock_gettime`. A core-0 read was two SWIs (`OS_ReadMonotonicTime` and the HAL counter, T8); on a worker it was a read of CNTVCT. User mode on core 0 couldn't read the counter (a probe trapped). MWC 0.41 (interface level 12) now allows it from when it loads.

**Change.**
- **With MWC at level 12 or later,** core 0's `CLOCK_MONOTONIC` is an anchor plus the counter's movement, with no SWI. The anchor is the counter at the first read, and the time the usual way then.
- **MWC is looked for on that first read** if it hasn't been yet (one SWI, once). A program that never makes a thread on another core still gets the cheap clock.
- **Aux threads take the same anchor** when the first is made, so both cores give the same time for the same counter value.
- **P20's `now_ticks` on core 0** reads the counter directly too, instead of `MWC_ReadCounter`.
- **Without MWC 0.41 nothing changes.**
- **A caveat:** if MWC 0.41 is unloaded while a program runs, MWC puts core 0's timer access back, and the program's next core-0 read traps.

**Verification.** Pi 4, MWC 0.41:
- **A core-0 `clock_gettime (CLOCK_MONOTONIC)`:** 571 and 568 ns with rc45, 167 and 166 ns with P72.
- **`mwcruntest clock0` (new), twice:**
  - level 12, 193 and 195 ns a read;
  - 500 ms of `CLOCK_MONOTONIC` moves `clock ()` 50 cs;
  - 40,000 reads taken in turn on core 0 and a worker: none went backwards.
- **`timedms`, `walltime` and the full set:** as rc45.

### P73. The main stack's size from `__stack_size` under EABI; a 64KB signal stack (`sys/_syslib.s`, `include/features.h`) - commit `e45b679`

**Problem.** The GNU Octave port (8 Dec, its gap 18).
- **The EABI main stack was a fixed 1MB** (256 pages from `ARMEABISupport_StackOp`). `__stack_size` was only read for chunked stacks. Octave's evaluator recursion ran out of stack (Linux gives 8MB).
- **The signal handler stack was one page, with no guard.** Octave reported "recursion of signal SIGSEGV" and thousands of lines after an overflow.

**Change.**
- **`__stack_size` sets the main stack under EABI.** A program that defines it (`int __stack_size = 16 << 20;`) gets that much, rounded up to pages, at least 1MB and at most 256MB. It's address space only until touched: ARMEABISupport maps pages as they are used. If that much can't be had, 1MB is tried, as before. Without `__stack_size`, it's 1MB.
- **The signal handler stack is 16 pages (64KB) with a guard page.**

**Verification.** Pi 4:
- **`stacktest` (new):** with `__stack_size` 16MB, 3,000 frames of 4KB+ (about 12MB) deep: PASS. With 1MB it would fault.
- **`stacktest over`:** runs out of a 16MB stack. One clean report, the same as rc45's with 1MB: "Unixlib detected stack overflow", then one backtrace line a frame (about 4,000 frames, so about 1,000 lines). No signal recursion in either.
- **The full set:** as rc45.

### P74. pthread mutexes without the big lock; a cheaper big-lock release (`pthread/mutex.c`, `pthread/lock.c`, `incl-local/pthread.h`, `pthread/mwcrun.c`) - commit `9bafb9e`

**Problem.** Multicore's review of why threaded programs run slower with MWC (9 Dec).
- **The cost:** an uncontended `pthread_mutex_lock` and `unlock` took 56 ns on core 0 before MWC and 213 ns after. Under RISC OS on Linux they took 324–460 ns on a worker.
- **Why:** both went through `__pthread_disable_ints`, which, with threads on other cores, is the program-wide big lock.

**Change.**
- **The fast path holds nothing.** A free mutex is taken with one atomic compare-and-swap of its owner (`__pthread_mutex_try_take`) and given up with an atomic store. This is the fast path of `pthread_mutex_lock`, `_trylock` and `_unlock`.
- **The general code takes a mutex's owner the same way,** and gives it up with a release store, so the two can't both have it. Read/write locks are unchanged.
- **Waiting is as before,** with one extra check:
  - **A waiting thread** adds itself to the list with the hold taken, then reads the owner once more, after a full barrier, before it sleeps.
  - **The fast unlock** clears the owner, then reads the list after a full barrier. If anyone is on it, it wakes the first, as the general code does (`__pthread_lock_wake`).
  - **So no wakeup is lost:** either the waiter sees the mutex free, or the unlocker sees the waiter. A woken waiter tries again, as before.
  - **Recursive and error-checking mutexes,** and a held mutex, go the general way.
- **The big lock's release** is a release store and one full barrier before the waiter count is read: two barriers where a SEQ_CST store and load made three.
- **An aux thread spins 1000 times** (was 100) before sleeping when core 0 holds the big lock.

**Verification.**
- **Host:** `tests/host/mutex` (new, in `make check`) builds `lock.c` and `mutex.c` against a stand-in for the hold, waiting and waking, and runs them on real host threads:
  - 8 threads, 200,000 rounds each, a seventh of them `trylock`s, switching away while holding every 64th time;
  - checks: the count is exact, never two inside, and it ends free with nobody waiting;
  - recursive and error-checking semantics;
  - three runs.
  - **Limit:** the race the extra check closes is narrow, and the test didn't catch its removal (a later unlock wakes the waiter anyway), so this rests on the reasoning above.
- **The ARM code:** `pthread_mutex_lock`'s fast path is one `ldrex`/`strex` loop and a `dmb`.
- **On the Pi (rc47, 9 Dec, MWC 0.44):** `mwcruntest mutexes`: an uncontended lock and unlock 47 ns on core 0 and 45 ns on a worker (rc46: 60 and 123); 5 threads on both cores 210 ms (rc46: 220), exact. The rest of the set as rc46.

### P75. `mprotect` skips pages whose access doesn't change; `tzset` kept a second (`sys/mman-pmp.c`, `time/tzset.c`) - commit `9d1f32a`

**Problem.** From Multicore's review (9 Dec).
- **`mprotect`:** in UnixLib's own mmap area it mapped every page of a run with `OS_DynamicArea` 22, including pages already mapped with the same access. WebKit's JavaScriptCore commits ranges that are partly committed already.
- **`tzset`:** it is called by `localtime`, `mktime`, `strftime`, `ctime_r` and `gettimeofday` each time, and made two Territory SWIs. From another core those were forwarded to core 0, with the big lock held.

**Change.**
- **`mprotect`:** only the pages whose access changes go to the SWI; if none do, no SWI.
- **`tzset`:** its answer is kept for a second, for the same `LC_TIME` territory. The check is made before the lock is taken. A time zone or daylight-saving change is seen within a second.

**Verification.** The build and `make check`. On the Pi (rc47, 9 Dec): `pmptest`, `mapcache` and the rest of the set as rc46.

### P76. `fprintf` to an unbuffered stream makes one write (`stdio/vfprintf.c`) - commit `7dcbf97`

**Problem.** "Look at the slowest calls" (Strada's Pi run, 9 Dec): in stage 2, 2,500 `OS_GBPB` calls were forwarded to core 0, which spent 779 ms running them. Earlier runs traced most to Strada's own stderr log. `__vfprintf` writes each piece between conversions with its own `fwrite`; on an unbuffered stream (stderr, or after `setvbuf (_IONBF)`) each is a `write ()`, an `OS_GBPB` on a file, forwarded from another core. `fprintf (stderr, "x %d y %s\n", ...)` made five. The fix for this (`__sbprintf`, from FreeBSD) was in the file but disabled.

**Change.** `vfprintf` on an unbuffered, writable stream with a descriptor formats into a 512-byte buffer on the stack (`__vsnprintf`), or a `malloc`ed one if the output is longer, and writes it with one `fwrite`. Same output and return value, `EOF` if the stream's error is set, as before. Without memory, or on an encoding error, it goes the old way. Buffered streams, string streams and read-only ones are unchanged. This is what glibc does.

**Performance and behaviour.** One `write` per `fprintf` instead of one per piece. On the Pi, 4 aux threads writing 1,500 lines each to an unbuffered file: 1,120 ms against 2,700 (rc47). Each call's output now arrives in one piece; before, the big lock held for the whole `fprintf` gave the same lines.

**Verification.** `mwcruntest eprintf` (new, Pi, twice each): return values (14, with `%n` 7; 1,503 for output longer than the buffer; 0 for none), and 4 aux threads x 1,500 lines: all whole, in order. rc47 (`mwcrun47`) passes the line check too, in 2,700 ms.

### P77. mmap's page SWIs without the big lock; MAP_FIXED keeps pages (`sys/mman-pmp.c`, `pthread/mwcrun.c`, `incl-local/internal/mwc.h`) - commit `b13b3ef`

**Problem.** Multicore's review, item 2 and 3 (9 Dec), and Strada's Pi run: `OS_DynamicArea` was the costliest forwarded SWI (3,136 calls, 719 ms waited).
- **The lock:** the page-list SWIs (21 claim/release, 22 map/unmap) were made with the big lock held, so every other thread that wanted it waited for core 0 too: about 250 µs a call on the Pi, 5.7 ms on RISC OS on Linux.
- **MAP_FIXED** over a mapping gave every page back (22 and 21) and claimed it again on commit (21 and 22): four SWIs a batch. A decommit made that way (a `PROT_NONE` `MAP_FIXED`), as JavaScriptCore can, cost four SWIs a batch in all, and a read/write `MAP_FIXED` over read/write pages four.

**Change.**
- **The lock is let go of** around each batch of page-list SWIs, and around the zeroing, when the calling thread is on another core and its own `__pthread_disable_ints` in mmap, munmap, mprotect or mremap is its only hold (`__ul_bkl_let_go_for_swi`: the lock's count is 1). Under malloc's lock, stdio's or any other hold, on core 0, or without MWC, nothing changes.
- **Pages in flight are never free:** two new kinds. **BUSY:** being given back (free only once the SWIs are done and the lock is held again). **KEPT:** cached pages taken for a mapping being made (out of the cache's count at once). Free pages in a new mapping become RESERVED before any SWI. Everything else (other pages, the cache's count, the hint, the pool's size, new areas) changes only with the lock held. A page another thread is giving back is left to it; `mprotect` on one fails (`ENOMEM`), and a commit over one fails rather than loop.
- **MAP_FIXED keeps memory** (`pmp_refix`): a read/write page under a new read/write or read-only mapping becomes KEPT (no SWI; the commit zeroes it). Any other page with memory is mapped out (one SWI a batch) and becomes **STALE** (third new kind): kept, not mapped, so any touch faults; the commit maps it in and zeroes it. A `PROT_NONE` one keeps pages only while they and the cache fit the cache's limit (`UnixLib$MMapCache`, 32 MB by default); past it, or with the cache off, they go back to RISC OS as before.

**Performance and behaviour.**
- **On the Pi**, 4 aux threads each mapping, filling, protecting, `MAP_FIXED`-ing over and unmapping 300 blocks of 64 KB to 1 MB (`mwcruntest pmpmt`): 1,065–1,134 ms with 2,064 SWIs, against 1,282–1,367 ms with 5,304 for rc47. Every block's contents right in both.
- **`PROT_NONE` `MAP_FIXED` over 64 read/write pages, then `mprotect` back:** 1 SWI and 1, against 2 and 2. A read/write `MAP_FIXED` over read/write pages: none, against 4.
- **Memory:** a `PROT_NONE` `MAP_FIXED` keeps up to the cache's limit claimed (it was given back). `munmap` gives it back as before.

**Verification.**
- **`pmptest`** (Pi): new checks of the SWI counts and that every `MAP_FIXED` gives zeros (read/write, read-only, and `PROT_NONE` then read/write/execute); rc47 (`pmptest47`) fails the two count checks, as it should. **`pmptest fixfault`** (new): touching a page a `PROT_NONE` `MAP_FIXED` replaced faults. As with `pmptest fault` on rc47 and rc48, the abort ends the program ("EMT trap") instead of reaching the `SIGSEGV` handler: that is older and separate.
- **`mwcruntest pmpmt`** (new, Pi, twice): 0 wrong.
- **Pi regression set (Test.UL336, MWC 0.44):** K0, L9, L1, L0, L3, N0, P0, Y0 and `mapcache`, `mcachetest`, `tcache`, `bursts`, `mwcruntest` give the same results as rc47; only area numbers, addresses and timings differ.

### P78. Pages in flight are BUSY; calls on them wait (`sys/mman-pmp.c`, `pthread/mwcrun.c`, `incl-local/internal/mwc.h`) - commit `8ccf9f4`

**Problem.** Multicore's review of P77 (9 Dec). P77's rule was that no page is free while the lock is let go of. That held, but a page waiting for its SWIs looked like any other page of a mapping: RESERVED during a claim, MAPPED, STALE or HIDDEN during a map or unmap, and RESERVED before the give-back when `pmp_release` ends in RESERVED. A second thread calling `mprotect` or `MAP_FIXED` on the same pages at that moment acted on them too. That could mean two claims of one page, or a claim of a page that still had one. Linux serialises such calls. Two threads changing the same pages at once is unusual but legal.

**Change.**
- **Every page of a let-go batch is BUSY,** whatever it will be after.
  - The thread that made the SWIs gives each page its new kind (a release store) before it takes the lock back. It doesn't need the lock for that, so a waiter holding the lock can't block it.
  - The page's `prot` is written before its kind.
- **A call settles its range first** (`pmp_settle`): with the lock held, it waits while any page is BUSY.
  - The wait is `__ul_mwc_pause`: a SWI on core 0, so that MWC can run the other thread's forwarded SWIs, and `yield` elsewhere.
  - This covers mmap `MAP_FIXED`, munmap, mprotect, mremap and `pmp_release`. After each batch that let the lock go, the rest of the range is settled again; `MAP_FIXED` settles the whole range between its two steps.
  - So calls on the same pages take turns a batch at a time. Each page's change is whole, as if one call came before the other.
  - A munmap no longer skips a page another thread is changing (P77 did), and `mprotect` no longer gives `ENOMEM` for one.
- **A note in `mwcrun.c`** (Multicore's second point): a signal handler must not longjmp out of the let-go window. That window is only SWIs and a memset of pages mapped read/write.

**Performance and behaviour.** The same number of SWIs. `pmpmt`: 1,072–1,111 ms, 2,065–2,075 SWIs, as rc48.

**Verification.**
- **`mwcruntest pmprace`** (new, Pi, three runs): 2 aux threads, 200 rounds on the same 512 KB. Both `mprotect` it read/write at once. Then one `MAP_FIXED`s it `PROT_NONE` while the other `mprotect`s it read/write. Every call succeeds, and it reads as zeros after.
  - rc48 and rc47 passed it too: on native MWC the SWIs are quick and the window is narrow. The change rests on the reasoning above.
- **Also run on the Pi:** `pmptest`, `pmpmt`, `eprintf`, `mapcache`, `mcachetest`, `bigmaptest`, `tcache`, `bursts` and `mwcruntest`, all as rc48.

### P79. `popen` and `pclose` hold no lock across `vfork` (`stdio/popen.c`) - commit `e803fe1`

**Problem.** Octave's gap 23 (9 Dec, Pi 4, MWC 0.44). Octave's `system ()` calls `popen`, which calls `vfork`. `vfork` runs the `pthread_atfork` prepare handlers, and OpenBLAS's handler joins its worker threads. `popen` had `PTHREAD_UNSAFE` (thread switching held off) for the whole call, so the join's wait called `pthread_yield` under the hold and aborted ("pthread_yield called with context switching disabled"). POSIX lets prepare handlers take locks and wait. `system ()` holds nothing, and a program's own `fork`/`vfork` is fine. Three smaller faults in the same file:
- `pclose` of a write-mode pipe that wasn't the newest unlinked the wrong entry from the list (`prev = pwr` was set after the step).
- That search used a `static` pointer.
- `popen` freed `pwr` before freeing `pwr->command` when `fdopen` failed.

**Change.**
- **`popen` and `pclose` take no hold for the whole call.** `vfork` needs none from its caller: it stops the thread switcher and parks threads on other cores itself, and the child has finished when it returns. `fdopen`, `fclose` and `fflush` take their own.
- **The write-mode list is changed under a short `__pthread_disable_ints`.**
- **`pclose` is a cancellation point** (`PTHREAD_SAFE_CANCELLATION`), as POSIX has it.
- The three faults above are fixed.

**Verification.** `mwcruntest popenfork` (new, Pi, MWC 0.44, twice): a prepare handler that joins an aux thread, and a parent handler that starts a new one, around 3 read-mode `popen ("Echo hello")`. Each reads "hello". Then three write-mode pipes are closed in the order 2, 1, 3; all three commands run and `pclose` succeeds. The same test built with rc48 aborts as in Octave's report. Also as before: `mwcruntest system`, `stdio` and the full `mwcruntest`.

### P80. After a child's failed command, the closed handle is replaced where it was used (`sys/vfork.c`, `sys/exec.c`) - commit `7b19372`

**Problem.** Octave's gap 24 (10 Dec, Pi 4, MWC 0.44). Octave ran with its output redirected by UnixLib (`… > run.b.out 2>&1`). Once a command run through `popen` failed (`tar`, which RISC OS doesn't have), everything Octave wrote afterwards was lost. The file also stayed open after Octave exited ("This file is already open").

**Cause.** When a RISC OS command run under redirection fails, the kernel closes the redirection handles. `__fork_post` already allowed for that: if the output redirection came back as 0, it reopened the file by name (`ul_out_pathname`, from the child's `exec`) and put the new handle under the parent's **fd 1**. That handle was the one the child's `exec` redirected to: the **child's** fd 1. For `system ()` that's the parent's fd 1 too, so it worked. For `popen (cmd, "r")` it's the pipe. So the parent's fd 1 was pointed at the pipe file, its output went there, and its own file's handle was never closed. `fork` + `exec` of a command that fails (Octave's builds 47/48) did the same.

**Change.**
- `exec` keeps the handle it gave `OS_ChangeRedirection` for output (`__ul_exec_out_handle`, beside `ul_out_pathname`).
- After the reopen, every descriptor of the parent on that handle (file or pipe) gets the new one, and no other. Dup'd descriptors share their handle record, so `2>&1` is covered.
- Nothing changes when the handle wasn't closed (a command that succeeds) or there was no redirection.
- **Not changed:** input redirection. A failed command's closed input handle (`pclose` of a write-mode pipe) isn't reopened, as before, because there's no position to reopen it at.

**Verification.** `mwcruntest popenfail > file 2>&1` (new, Pi, MWC 0.44): `popen` and `system` of commands that don't exist, one that does, and another that doesn't. The Obey file then Types the file.
- **rc51:** the file holds lines a to f, and nothing is left open (`mwcruntest closename` finds no handle on it).
- **rc50:** the file stops after "a", and its handle (239) is still open after the program has ended. That is the report exactly.
- Also as before: `popenfork`, `system` and `stdio`.

### P81. A fork's parent learns what its child's exec redirected (`sys/exec.c`, `sys/vfork.c`, `incl-local/internal/unix.h`) - commit `23683b0`

**Problem.** Octave's gap 24, the case left after P80 (10 Dec). Part A of Octave's test suite still lost all output after `toplev.cc-tst`. Its asynchronous `system` forks and execs `/bin/sh`, which RISC OS doesn't have.
- **The cause:** the child's fd 1 is the parent's stdout file. Its exec redirects output there, the command fails, and the kernel closes that handle.
- **Why the parent never noticed:** `exec` records what it did (the redirection it replaced, the handle and file name, a pipe's read position) in this program's memory. After a **fork**, the parent's own copy of application space is put back when the child ends, so those writes are gone. The parent therefore neither put the redirection back nor reopened the closed file, and every later write to stdout went to a closed handle. After a **vfork**, child and parent share memory, so P80 covered it.

**Change.**
- `__fork_pre` makes a block in the RMA for each fork or vfork (`struct __ul_exec_redir`, internal).
- The child's `exec` fills it: whether it ran, the output handle, the redirection it replaced, the pipe offset, and the file's name (up to 999 characters).
- `__fork_post`'s parent half reads the block if it was filled, and otherwise the variables as before. It puts the redirection back, reopens the closed file where it was used (P80), and frees the block.
- A vfork child's own fork stacks its block on the outer one. Without RMA for the block, the old way.
- **Also fixed:** after a fork, the previous redirection is now put back. Before, `-1, -1` only read it.

**Verification.** `mwcruntest popenfail2 > file 2>&1` (new, Pi, MWC 0.44). It runs, printing a line between each:
- `system` and `popen` of commands with their own `1>/dev/null 2>&1`;
- `vfork` + `execl ("/bin/sh", …)`;
- `fork` + `execl ("/bin/sh", …)`;
- `fork` + `execl` of another program that doesn't exist.

Results:
- **rc52:** the file holds a to f, and nothing is left open.
- **rc51:** the file stops at d, just before the first fork. That is part A exactly.
- **Also as before:** `popenfail`, `popenfork`, `system`, `stdio`.

### P82. `getrusage` and `CLOCK_PROCESS_CPUTIME_ID` to the microsecond (`resource/getrusage.c`, `time/clk_gettime.c`, `time/clk_getres.c`) - commit `b565787`

**Problem.** Gap 20 in the GNU Octave port's list (`Octave/work/UNIXLIB-GAPS.md`, 8 Dec; it hadn't come as a handoff). `getrusage`'s `ru_utime` came from `clock ()`, which counts centiseconds. Octave's `cputime` (which is `getrusage`) and `speed` therefore saw 0 for anything shorter ("speed: All running times were zero"). `clock_gettime (CLOCK_PROCESS_CPUTIME_ID)` gave `EINVAL`.

**Change.**
- **`__ul_process_ns`:** the time the program has been running, from the monotonic clock (a microsecond on a Pi). Its base is set on the first call from `clock ()`, so the two agree to a centisecond. As with `clock ()`, RISC OS can't tell processor time from running time.
- **`getrusage`'s `ru_utime`** and **`clock_gettime (CLOCK_PROCESS_CPUTIME_ID)`** use it. `clock_getres` gives the monotonic clock's resolution for it.
- **`clock ()` keeps `CLOCKS_PER_SEC` 100:** programs already built divide by it. `CLOCK_THREAD_CPUTIME_ID` stays `EINVAL`.

**Verification.** `mwcruntest cputime` (new, Pi, MWC 0.44, twice): 2 ms of work reads 2,001–2,007 µs through both, they agree with `clock ()` to a centisecond, and there are no backward steps in 100,000 reads. Built against rc52: 0 µs, `EINVAL`.

### P83. `NAME/<suffix>` is the Unix name when NAME is a directory (`common/riscosify.c`) - commit `38284b9`

**Problem.** Gap 17 in the Octave port's list (8 Dec; not sent as a handoff either). A directory named after a suffix (`c`, `h`, `cc`, …) couldn't hold files when made by a relative name: `untar` of Octave's test kit failed on `run/c/partC.m`.
- **The cause:** for a name whose last part is a suffix, `__riscosify` guesses between Unix and RISC OS. `run/c` was always read as the RISC OS name `run/c` (Unix `run.c`), as in `getopt/c`. So `mkdir ("run/c")` made a directory called `run/c` beside `run`.
- **The knock-on:** `run/c/partC.m` is read as Unix (`run.c.partC/m`), and it had nowhere to go.

**Change.** In that guess, if no RISC OS object of that name exists and the Unix reading's parent (`run`) is an existing directory, the name is read as Unix. A RISC OS name that exists, or one with no such directory (the usual `getopt/c` in the current directory), is read as before. It costs two or three SWIs, only for names ending in `/<suffix>`.

**Still as before (by design):** a directory named after a suffix is a suffix directory. `readdir ("run")` lists the file in `run/c` as `partC.m.c`, not a directory `c`. A program that wants real Unix directory names can turn suffix swapping off (`__riscosify_control`, or `UnixEnv$<prog>$sfix`).

**Verification.**
- **Host:** `tests/host/riscosify`, 6 new checks with fake objects: `run` a directory gives `run.c`; nothing there, `run` a file, or `run/c` existing gives `run/c`; `getopt/c` stays. The old code fails the first.
- **Pi, `mwcruntest sfixdir`** (new): relative names in a scratch directory. `mkdir ("run/c")`, then write and read `run/c/partC.m` (at `run.c.partC/m`), a file `run/h`, and RISC OS `getopt/c` is still that file. **PASS twice.** Built against rc52: "can't write run/c/partC.m". Run in a TaskWindow this time, leaving no screen behind.

### P84. `gettimeofday` and `CLOCK_REALTIME` to the microsecond on core 0 (`time/clk_gettime.c`, `time/gettod.c`) - commit `9129d58`

**Problem.** Octave's gap 20, second half (10 Dec, after rc53). On core 0, and without MWC, the time of day is read with OS_Word 14, so it moved in centiseconds. 20,000 of Octave's `time ()` calls gave 28 values.
- `tic`/`toc` of nothing read 0 a quarter of the time.
- `speed` dropped too many sizes.
- `rng ("shuffle")` twice within 10 ms gave the same seed.

Worker threads already read it to the microsecond (P47).

**Change.** `__ul_realtime_ns_fine`, used by `gettimeofday` and `clock_gettime (CLOCK_REALTIME)`:
- RISC OS's clock still gives the centisecond, one OS_Word 14 as before.
- Within it, the monotonic clock's movement since that centisecond was first seen is added, at most 9.999999 ms. The centisecond and its first sighting are kept with the switcher held off.
- **So it never goes back:** a new centisecond starts at or after anything the last one gave. It is never more than a centisecond from RISC OS's time, and setting the clock is seen at once.
- Without a fine monotonic clock it is the centisecond, as before.

**Verification.** `mwcruntest todfine` (new, Pi, twice):
- **rc54:** 20,000 `gettimeofday` on core 0 gave 17,465–17,842 changes, none backwards. 2,000 back-to-back `CLOCK_REALTIME` pairs gave 0 equal. It agrees with `time ()`.
- **rc53:** 1–2 changes, and all 2,000 pairs equal.
- **Cost:** 20,000 reads took 17–18 ms against 11 ms.
- **Also as before:** `walltime` (workers), `clock0`, `cputime`.

### P85. A hidden file named like a suffix isn't suffix-swapped (`common/riscosify.c`) - commit `e3ded03`

**Problem.** Octave's gap 26 (10 Dec). `fopen (".h", "wt")` failed with `ENOENT`, and a following `fopen ("h", …)` found a directory `h`. `.h` was read as an empty leafname with the suffix `h` (in `UnixFS$sfix`): the suffix directory `h` was made, then a file with no name.

**Change.** Suffix swapping only when something comes before the dot. `.h` is the RISC OS file `/h`, a hidden file, as `.octaverc` is `/octaverc`. `x.h` is still `h.x`.

**Verification.**
- **Host:** `tests/host/riscosify`, 4 new checks: `.h` gives `/h`, `dir/.c` gives `dir./c`, `x.h` gives `h.x`, and `.octaverc`. The old code fails the first two.
- **Pi, `mwcruntest hiddensfx`** (new): `.h` is written and read back (it's the RISC OS `/h`), no `h` appears, and a file `h` can be made after it. rc53 fails all five checks.

### P86. A directory called like a suffix is listed as itself unless it holds suffix files (`unix/dirent.c`) - commit `f1a6d50`

**Problem.** Octave's gap 17, the part P83 left (10 Dec, build 58). Files could be written into a folder `c`, but `readdir ("c")`, `dir ("c")` and `glob ("c/*")` gave nothing, and listing the parent showed `x.txt.c` and `y.c` instead of `c`.
- **The cause is UnixLib's suffix directories:** `foo.c` is `c.foo` on disc, so a directory named after a suffix is not a Unix directory. `opendir` of one always gave `ENOENT`, and `readdir` of its parent lists its files with the suffix added.
- **The effect:** `unzip`/`untar` of an archive with a `c` folder wrote the files but couldn't list them, and `dir`/`ls`/`pkg` didn't see the folder.

**Change.** `is_suffix_dir`: a directory named after a suffix is treated as a suffix directory only if it holds what one does: at least one entry, and only files whose names have no `/` (the Unix `.`; `foo.c` is `c.foo`, never `c.foo/x`). Otherwise it is an ordinary directory:
- its parent lists it as `c`;
- `opendir ("c")` opens it, and its entries are listed as usual (`x/txt` is `x.txt`).

A folder of C sources (`c.foo`, `c.bar`) is listed exactly as before. It costs one directory enumeration of each suffix-named directory met while listing, and in `opendir` of one.

**Still not the same as Unix:** a folder `c` that holds only files without a dot, such as `y` and `z`, is taken as a suffix directory (`y.c`, `z.c`), as before.

**Verification.** `mwcruntest sfixdir` (Pi, twice):
- `readdir ("run")` lists `c`, and `readdir ("run/c")` lists `partC.m`.
- `src/foo.c` (on disc `src.c.foo`) still lists as `foo.c`.
- rc54 lists `partC.m.c`, and nothing for `run/c`.
- `hiddensfx` and `mwcruntest` pass as before.

### P87. Faults a handler can recover from: SIGSEGV/SIGILL with the faulting context (`signal/_signal.s`, `signal/post.c`, `include/signal.h`) - commit `48a9578`

**Problem.** The OpenJDK port (handoff of 10 Dec, item 1). A JIT uses faults on purpose: a load from a protected page for safepoint polls and implicit null checks, an undefined instruction as a trap, and it carries on from the handler by changing the saved pc. On core 0 RISC OS reports a data abort, prefetch abort or undefined instruction as an error (&80000000-&80000002), not through the vectors:
- UnixLib raised SIGEMT for it, with no registers, so `arm_pc` and `si_addr` were meaningless;
- the program ended when the handler returned, so nothing could carry on.
The signals that do come through the vectors (on MWC's cores) had `arm_pc` past the faulting instruction (+4 or +8) and no `si_addr`.

**Change.**
- `__h_error`: an error &80000000-&80000002 calls `__ul_exception_from_error`. It reads RISC OS's exception register dump (`OS_ChangeEnvironment 13`) and raises SIGILL (undefined instruction) or SIGSEGV (aborts) with that context:
  - `arm_pc` is the faulting instruction (dump pc − 4 for undefined, − 8 for aborts); the flags and the Thumb bit come from the dumped CPSR;
  - `si_addr` is the data address for a data abort, decoded from the instruction (LDR/STR in all forms, LDRH/LDRD/SWP/LDREX, LDM/STM, VLDR/VSTR/VLDM/VSTM), or the pc for a prefetch abort;
  - `si_code` is `SEGV_ACCERR` for a page UnixLib's mmap holds (PROT_NONE etc.), otherwise `SEGV_MAPERR`; SIGILL has `ILL_ILLOPC`.
- On the vector path `arm_pc` is now the instruction's own address too (SIGILL − 4, Thumb − 2; data abort − 8, prefetch abort − 4), and a data abort gets the decoded `si_addr`.
- A handler that returns with `arm_pc` changed carries on there, with the condition flags and Thumb state restored (`__signal_restart`). A handler that leaves `arm_pc` alone ends the program as before, with the RISC OS error and the dumped registers printed.
- `signal.h` gains `SEGV_MAPERR`, `SEGV_ACCERR`, `ILL_ILLOPC` (macros only; no structure changes).

**Limits.**
- The page at 0 is readable on RISC OS, so a NULL load does not fault; a JIT needs explicit null checks (or a guard address of its own).
- A fault on one of MWC's cores cannot carry on: the thread ends as before (MWC's design).

**Performance and behaviour.** No cost unless a fault happens; a recovered fault takes 20-26 µs on the Pi 4. A program with no handler, or one whose handler returns without changing `arm_pc`, ends as before (SIGSEGV/SIGILL now instead of SIGEMT).

**Verification.** `mwcruntest faultresume` (Pi, twice): a load from a PROT_NONE page, `udf` and a jump into a PROT_NONE page, 10,000 each, all recovered with the right `arm_pc`, `si_addr` and flags, 0 wrong. `pmptest fault`/`fixfault` now reach their SIGSEGV handler; `stacktest over` still reports the stack overflow (rc 203); the regression set (K0, L0, L1, L3, L9, N0, P0, Y0) is as for rc48.

### P88. A handler set by sigaction stays set; `SA_RESETHAND` (`signal/post.c`, `signal/signal.c`, `signal/sigvec.c`, `include/signal.h`) - commit `e047c56`

**Problem.** The OpenJDK port (item 2). Every handler was reset to SIG_DFL when it ran, so a second fault killed the program even if the first was handled; POSIX resets only with `SA_RESETHAND`.

**Change.** `post_signal` resets the handler only when `sa_flags` has `SA_RESETHAND` (new, 0x80000000). `signal ()` and `sigvec ()` set it, so they behave as before; `sigvec`'s wrapper also had its `sa_flags` and `sa_mask` uninitialised, now set.

**Performance and behaviour.** No cost. Programs using `signal ()` see no change; programs using `sigaction ()` keep their handler, as on Linux.

**Verification.** `mwcruntest faultresume` takes 10,000 faults with one `sigaction`, and checks that a `signal ()` handler is still reset after one; `sleep`, `system` and the regression set as before.

### P89. A fault in a signal handler is delivered again, nested (`signal/post.c`) - commit `25d4382`

**Problem.** The OpenJDK port, after rc56. HotSpot's error reporter, `SafeFetch32` and `os::is_readable_pointer` read memory that may fault from inside the SIGSEGV handler, and carry on by moving the pc, as on Linux.
- On rc56 the second fault printed "UnixLib detected recursion of signal SIGSEGV. Exiting." and the program ended.
- So a Java crash report stopped after its header, and the VM's diagnostics couldn't probe memory.

**Change.** In `__unixlib_raise_signal`, a SIGSEGV or SIGILL that comes from a fault (RISC OS error &80000000-&80000002, P87) while a handler runs is delivered at once, nested, as POSIX does, when:
- it has a handler (not SIG_DFL or SIG_IGN);
- the thread hasn't blocked it with `pthread_sigmask`;
- fewer than 16 handlers are running (`__ul_global.executing_signalhandler`).

How it works:
- **The process mask is not consulted.** It holds the signal only because its own handler is running (`post_signal` adds it). HotSpot unblocks it with `pthread_sigmask`, and a fault can't be left pending anyway, since its instruction can't carry on.
- **Each delivery's context and siginfo are its own**, on its stack: no longer `ss->ucontext` and `ss->siginfo`. So the outer handler's context survives the nested one, and a `siglongjmp` out of the inner handler (HotSpot's crash protection) leaves nothing behind. `sigsetjmp` already restores `currently_handling`, `executing_signalhandler` and the pthread hold.
- **Resuming from a nested handler** (pc moved) undoes just that level: `executing_signalhandler` − 1 and one `__pthread_enable_ints`. The outer handler then carries on, still handling.
- **Otherwise as before:** with SIG_DFL (for example after `signal ()`'s reset), or beyond 16 levels, the recursion message ends the program.

**Performance and behaviour.** No cost without a nested fault; a nested level takes about 16 µs on the Pi 4. Programs whose handler doesn't fault see no change. A nested delivery runs on the outer handler's stack, about 370 bytes a level below it.

**Verification.** `mwcruntest faultnest` (Pi, three times): each level faults on its own address and checks its own `arm_pc`, `si_addr` and `arm_r1`, before and after the nested fault:
- 2, 3 and 16 levels: 1000, 1000 and 100 rounds, all right;
- an inner handler that `siglongjmp`s back into the outer one: 1000 of 1000;
- an ordinary fault afterwards is one level.
`faultnestmax` (17 levels) ends with the recursion message (rc 139). rc56 ends at the first nested fault (rc 139). `faultresume`, `pmptest fault`/`fixfault`, `faulttest`, `stacktest over` and `mwcruntest` are as before, and so is the regression set.

### P90. `uname ()` works on another core (`unix/uname.c`, `unix/unix.c`) - commit `9f716d8`

**Problem.** The OpenJDK port on MWC (10 Dec). `uname` finds the CPU architecture with `__get_cpu_arch`, which does `OS_EnterOS`, then reads the CP15 ID register.
- On a thread on another core, `OS_EnterOS` is forwarded to core 0, so the read runs in user mode: an undefined instruction, and the thread ended.
- HotSpot calls `uname` early in VM start-up, so every Java run on MWC died there.

**Change.** `__unixinit` (core 0, at start-up) finds the architecture once and keeps it (`__ul_cpu_arch1`); `uname` uses that. The other `OS_EnterOS` sites in UnixLib only run on core 0: the signal handlers, the context switcher, and `pthread_yield`, which goes to `MWC_Yield` on another core.

**Performance and behaviour.** One `OS_EnterOS` at start-up (it was already done once there, for the minimum-architecture check); `uname` no longer does it. Same answer on every core.

**Verification.** `mwcruntest workerfault` (Pi, twice): `uname`'s machine is "armv7l" on core 0 and on an aux thread. Linked with rc57 the aux thread faults ("undefined instruction at &0005519C") and the program ends.

### P91. An aux thread's fault: the signal names its instruction and address (`pthread/mwcrun.c`, `signal/post.c`) - commit `6987db1`

**Problem.** The OpenJDK port (10 Dec). When a thread on another core faults, it ends, and core 0 raises SIGILL/SIGSEGV for it (`handle_faults`, with `raise ()`). The handler's context was then core 0's own interrupted registers, so `arm_pc` and `si_addr` pointed into `__os_print` or the yield code, not at the faulting instruction. That sent the port's debugging the wrong way.

**Change.** `handle_faults` calls `__ul_exception_from_worker` with what `MWC_ThreadInfo` reports:
- `arm_pc` is the faulting instruction;
- `si_addr` and `fault_address` are the data address for a data abort, and the pc otherwise;
- `si_code` is SEGV_ACCERR or SEGV_MAPERR as in P87, and ILL_ILLOPC for SIGILL;
- MWC doesn't keep the other registers, so they are 0 (cpsr USR). The default action's "Registers saved at the fault" shows the same.

The thread has ended, so a handler that moves `arm_pc` changes nothing: the restart (P87) and the nested delivery (P89) don't apply to these.

**Performance and behaviour.** No change unless an aux thread faults.

**Verification.** `mwcruntest workerfault` (Pi, twice):
- `udf` on an aux thread: the handler gets SIGILL with `arm_pc` and `si_addr` the `udf`, and ILL_ILLOPC.
- A load from a PROT_NONE page: SIGSEGV with `arm_pc` the `ldr`, `si_addr` page + 8, and SEGV_ACCERR.
- Core 0 carries on, and the handler stays set.
- `faultnest`, `faultresume` and `mwcruntest` are as before; L3's `mwcruntest fault` (an aux fault with no handler) still ends with rc 203; the regression set is as for rc57.

### P92. A fault of a thread on another core can be handled on that thread (MWC level 14, opt-in) (`pthread/mwcrun.c`, `sys/sigsetjmp.c`, `signal/post.c`) - commits `0c3ea58`, `693be45`, `61c3285`

**Problem.** The OpenJDK port (10 Dec). Java's NullPointerException is a fault that the SIGSEGV handler carries on from (P87). On an MWC worker the faulting thread used to end, so Java couldn't run on the workers. MWC 0.45 (interface level 14) can hand a worker fault back to the thread itself: `MWC_SetFaultEntry`, a fault block below the thread's sp, and `MWC_ResumeContext`.

**Change.** With MWC level 14 **and `UnixLib$MWCFaults` set to `1`**, UnixLib registers `__ul_mwc_fault_entry`. On a worker fault:
- the program's SIGSEGV (aborts) or SIGILL handler runs on the faulting thread, with the block as its context: registers, `arm_pc`, `si_addr` and `si_code` as P87;
- if the handler moved `arm_pc`, `MWC_ResumeContext` carries on there (a new pc with bit 0 set means Thumb);
- faults in the handler nest up to 16 deep, and a `siglongjmp` out of an inner handler is allowed;
- otherwise (no handler, SIG_IGN, blocked with `pthread_sigmask`, too deep, or the pc not moved) the thread records the fault and ends, and core 0 reports it as before (P91). Join and the reaper treat it as faulted;
- the entry is cleared before `MWC_TaskExit` (exit and exec).

Also:
- `sigsetjmp`/`siglongjmp` on a worker save and restore the thread's own mask and leave core 0's signal state alone;
- a fault inside core 0's handler for a worker's fault (P91) nests as P89 does.

**Not used by default.** MWC 0.45 on a native Pi 4 can hard-lock the machine under many resumed faults (Multicore are working on it; it is fine on ROL). Until they clear it, `UnixLib$MWCFaults` is off unless set, and MWC 0.44a (installed) has no level 14.

**Verification.**
- **MWC 0.45 (Pi, before the review fixes):** one fault, and 10,000 PROT_NONE faults, were handled and resumed on the worker. Several longer runs then locked the Pi (MWC's side).
- **Three code reviews:** they found the depth leak on `siglongjmp`, the `sigsetjmp` state, and the order in `worker_fault_end`, all fixed.
- **MWC 0.44a:**
  - `workerresume` says it isn't in use;
  - `workerfault`, `faultnest`, `faultresume` and `mwcruntest` pass;
  - the regression set (K0, L0, L1, L3, L9, N0, P0, Y0) is as for rc58.

### P93. `statvfs`, `fstatvfs`, `fdopendir`; `statfs`, `fstatfs` work (`unix/statvfs.c`, `unix/fdopendir.c`, `include/sys/statvfs.h`, `include/dirent.h`) - commit `5eeb405`

**Problem.** The OpenJDK port's item 4: java.nio's FileStore and File.getFreeSpace/getTotalSpace need `statvfs`, and Files.walk's SecureDirectoryStream needs `fdopendir`. Neither existed, and `statfs`/`fstatfs` always failed with ENOSYS.

**Change.**
- **`statvfs`/`fstatvfs`, new in `<sys/statvfs.h>` with glibc's layout:**
  - also `statvfs64`/`fstatvfs64`, which are what `_FILE_OFFSET_BITS=64` uses;
  - sizes come from the file system holding the object: `OS_FSControl 55` (64-bit), or `49`;
  - counts are in 4 KB units, with no inode counts (0) and names up to 255 characters;
  - a device (not a RISC OS file or directory) gives ENOSYS.
- **`statfs`/`fstatfs`** now give the same numbers.
- **`fdopendir`:** a stream on the directory an fd was opened on (`open (dir, O_RDONLY)`). The stream then owns the fd: `dirfd` returns it and `closedir` closes it. A file gives ENOTDIR.

**Performance and behaviour.** One `OS_FSControl` call (plus a `stat`) per `statvfs`. No change elsewhere.

**Verification.** `mwcruntest statvfs` (Pi, twice):
- the scrap disc reads as 3,833,856 units of 4 KB (15.6 GB), with 1,143 MB free;
- `fstatvfs` and `statfs` agree with it, and a missing file gives ENOENT;
- `fdopendir` lists the directory's files, `dirfd` gives the fd back, `closedir` closes it, and a file gives ENOTDIR.
The 32- and 64-bit file-offset builds link to `statvfs`/`statvfs64` as intended.

### P94. Data races between cores, from an external audit (`pthread/once.c`, `pthread/mwcrun.c`, `pthread/mwc.c`, `pthread/np.c`, `incl-local/pthread.h`) - commit `a81bcef`

**Problem.** An external audit of the UnixLib diff, which the owner passed on through Multicore (10 Dec), found these. Multicore confirmed F-01 to F-04 in rc59. With MWC, threads run on several cores at once, and some state was published without the ordering another core needs:
- **F-01, `pthread_once`:** the fast path read `ONCE_DONE` with no acquire, and the completion was a plain store. A thread on another core could see DONE before the init routine's writes. This matters for C++ static initialisation and OpenJDK.
- **F-03, `ticks_to_ns`:** `tk_mul` and `tk_freq` were set lazily with no ordering. Another core could see the new frequency with the multiplier still 0, and turn counter ticks into 0 ns.
- **F-02, `thread->suspended`:** a 1-bit field sharing a word with the cancel and detach flags. It is written from core 0 and from aux threads, so a read-modify-write on one core could undo another's change to a different flag.
- **F-04, `owner_dead`:** core 0 asked MWC about the last-seen owner of the big lock through that thread's handle. The owner may have let go, ended and been freed in between, its node reused.
- **F-06, `__ul_mwc.asked`/`env_read`:** published after the data they guard, with compiler barriers only.

**Change.**
- **F-01:** `pthread_once` loads with acquire and stores `ONCE_DONE` with release.
- **F-03:** `ticks_to_ns` publishes `tk_mul` before `tk_freq` (release) and reads `tk_freq` first (acquire).
- **F-02:** `suspended` is a word of its own at the end of the internal thread structure, written with `__atomic` stores. Its old bit is kept unused, so nothing else moves.
- **F-04:** `owner_dead` takes the handle once, and believes MWC's answer only if the lock still has that owner, the handle is the same and the node is still a thread.
- **F-06:** release stores and acquire loads.

The audit's F-05 (UpCallV at MWC level < 10), F-07 and F-08 aren't changed; F-09 is a note on scalability.

**Performance and behaviour.** A barrier or two on paths that are already rare (pthread_once after the first call is a load-acquire). No public structure changes.

**Verification.** The regression set (K0, L0, L1, L3, L9, N0, P0, Y0) and `mwcruntest statvfs`, `workerfault`, `faultnest`, `faultresume` and `mwcruntest` all give the same results as rc59 (Pi 4, MWC 0.45 as Multicore left it loaded; L3 includes `mwcruntest suspend`).

### P95. `pthread_spin_lock` waits with a `yield` hint (`pthread/spin.c`) - commit `0f064ed`

**Problem.** From a performance note on MWC (the owner's, 10 Dec). The 64-load wait in `pthread_spin_lock` already tested with a plain load before the exchange, but spun without a hint to the core.

**Change.** `YIELD` each time round the wait, as the big lock's spin does.

**Verification.** `mwcruntest spinlock` (1,000,000 of 1,000,000, 99 ms) and Y0 as before.

### P96. `posix_spawn`, `posix_spawnp` and their attribute and file-action calls (`unix/spawn.c`, `include/spawn.h`) - commits `be8eb66`, `b2181b3`

**Problem.** The OpenJDK port's item 4 (ProcessBuilder). Not in UnixLib.

**Change.** A new `<spawn.h>` with glibc's types and flags.
- **The file actions are done in the parent, around a `vfork`.** On RISC OS a vfork child runs to its end before the parent goes on, and an exec'd program gets the descriptors as they are at the exec.
  - Each descriptor the actions touch is saved first (`F_DUPFD`) and put back afterwards.
  - A failed action is `posix_spawn`'s error, and nothing is left changed.
  - Doing them in the child (the first version) left a file it opened open after the child had gone.
- **In the child:** `SETPGROUP` and `RESETIDS`, then `execve` (`posix_spawnp` as `execvp`, which RISC OS resolves itself). `SETSIGDEF` and `SETSIGMASK` need nothing: the exec'd program starts with defaults, and changing them in the vfork child would change the parent's.
- **Exit statuses:** a child that can't exec ends with 127; a command RISC OS can't find ends with RISC OS's own status (and RISC OS shows "not found" on the screen).
- **Scheduling attributes** are accepted and ignored.

**Verification.** `mwcruntest spawn` (Pi, twice):
- the program spawns itself with a file action that opens a scrap file as the child's stdout;
- the child's line is in the file, `waitpid` gives exit 42, and the parent's stdout is unchanged;
- a file action on a missing directory gives ENOENT.

### P97. `getifaddrs`, `freeifaddrs` (`netlib/getifaddrs.c`, `include/ifaddrs.h`) - commit `a328a1f`

**Problem.** The OpenJDK port's item 4 (java.net.NetworkInterface). Not in UnixLib.

**Change.** A new `<ifaddrs.h>` with glibc's struct.
- The Internet module's `SIOCGIFCONF` list is read as 4.4BSD lays it out: a name, then a sockaddr of `sa_len` bytes.
- There is one entry per IPv4 address, with its flags, netmask, and broadcast or point-to-point address from the per-interface ioctls.
- One allocation per entry, freed by `freeifaddrs`.

**Verification.** `mwcruntest ifaddrs` (Pi) lists `lo0` 127.0.0.1/255.0.0.0 (up, loopback) and `ege0` 192.168.0.134/255.255.255.0, broadcast 192.168.0.255 (up).

### P98. `fork`, `vfork`, `execve` and `posix_spawn` refused on a thread on another core (`sys/vfork.c`, `sys/exec.c`, `unix/spawn.c`) - commit `16567d6`

**Problem.** The OpenJDK port (10 Dec, MWC 0.45f, rc61): a ProcessBuilder call on a worker (`Java$MWC 1`) ran `vfork` there.
- The program died with "undefined instruction at &205464A0", an address in the RMA.
- The desktop was upset at the same time.
- The child of a vfork runs on the caller's thread, in core 0's process, but SharedUnixLibrary's fork, the exec and the switch back are core 0's alone.

**Change.** On an aux thread these are refused with ENOSYS before anything is done (no atfork handlers run, nothing is parked):
- `fork` and `vfork` (in `__fork_pre`);
- `execve`, and so the `exec*` calls;
- `posix_spawn` and `posix_spawnp`, before any file action.

`system` and `popen` then fail as for a failed vfork (-1 and NULL). Run them from a thread on core 0.

**Verification.** `mwcruntest workerfork` (Pi, MWC 0.45, twice):
- on an aux thread, `posix_spawn` gives ENOSYS, as do `execve` and `vfork`, and `system` gives -1;
- `posix_spawn` from core 0 afterwards gives exit 42.

### P99. `ioctl (FIONREAD)` on a pipe (`unix/dev.c`) - commit `aaf4a5b`

**Problem.** The OpenJDK port: `FileInputStream.available ()` on a child's pipe failed with "Illegal seek".
- A pipe's `fstat` is `S_IFIFO`, so Java asks for `FIONREAD`, which was EINVAL.
- It then tried `lseek`, which rightly gives ESPIPE.

**Change.** A pipe's `ioctl` answers `FIONREAD` with the bytes between the read position and the end. Everything else is as before.

**Verification.** `mwcruntest fionread` (Pi): 0, 5, 3, 10 and 2 bytes as the pipe is written and read; `lseek` still gives ESPIPE.

### P100. Thread stacks in UnixLib's own mmap area, opt-in: `__unixlib_mmap_stacks` (`sys/mman-pmp.c`, `pthread/create.c`, `pthread/mwcrun.c`, `pthread/np.c`) - commit `190edef`

**Problem.** The OpenJDK port's item 3 (guard pages).
- HotSpot makes its own guard zones in each Java thread's stack: it maps the lowest pages with `mmap (MAP_FIXED|MAP_ANONYMOUS)`, then sets them `PROT_NONE` with `mprotect`.
- It finds the stack with `pthread_getattr_np` and steps over any guard UnixLib reports.
- A core-0 thread's stack is ARMEABISupport's, and `MAP_FIXED` there failed with ENOMEM. A worker's stack was an ARMEABISupport mapping, with the same problem.

**Change.** A program that defines `int __unixlib_mmap_stacks = 1;` (read at each `pthread_create`) gets each new thread's stack, on core 0 and on the workers, from the area anonymous `mmap` uses (P54).
- The whole stack is committed when the thread is made, as for a worker's stack (P16).
- The attribute's guard size is placed below the stack as `PROT_NONE`: glibc's one page without an attribute, and none for HotSpot's Java threads, which ask for 0.
- `pthread_getattr_np` reports it as glibc does: the range starts at the guard, and the guard size is given.
- `MAP_FIXED` and `mprotect` on these pages work both ways, as for any mapping in that area.
- The stack goes back to the area when the thread's node is freed.
- If the area isn't available, the usual stack is made.

Other programs are unchanged. `MAP_ANONYMOUS` is defined, as `MAP_ANON`.

**Verification.** `mwcruntest guard` (Pi, MWC 0.45):
- **Core-0 threads (guard 0 and 4096) and aux threads (guard 0, and the default attribute):** `getattr` reports the stack the thread is on, with the right guard. `MAP_FIXED` over the lowest 12 KB works, as do `PROT_NONE` and back.
- **Overflows on core 0:** 100 recursions into the zone each give SIGSEGV at an address in it, handled and left with `siglongjmp`.
  - On a worker that needs P92's opt-in, so it isn't run here.
- **Stacks given back:** 200 threads with zones (half on workers) come and go.
- **Without the variable:** an ordinary stack, as before.

### P101. `if_nametoindex`, `if_indextoname`, `if_nameindex`, `if_freenameindex` (`netlib/if_index.c`) - commit `5000428`

**Problem.** The OpenJDK port (NetworkInterface on `getifaddrs`, later). They were declared under `#if 0` and not in UnixLib.

**Change.** An interface's index is its place (1, 2, …) among the distinct names in the Internet module's `SIOCGIFCONF` list.
- An unknown name gives 0, and an unknown index gives NULL with ENXIO.
- `if_nameindex` returns one allocation, ended by `{0, NULL}`.

**Verification.** `mwcruntest ifindex` (Pi): `lo0` 1 and `ege0` 2, both ways.

### P102. The command line ends at its first control character (`unix/unix.c`) - commit `6b4d48b`

**Problem.** Found testing rc62 (10 Dec). In an Obey file, after a program had run a UnixLib child through `vfork` and exec, the next `mwcruntest spawn >>file 2>&1` stopped at start-up with "Bad redirection" (exit 129).
- **The cause:** OS_GetEnv's command line ended with a CR there, but UnixLib took the line to the first NUL. The next program, with a shorter command line than an earlier one, read the earlier line's tail after its CR, including a `>&`.
- The new message (below) showed this: `descriptor -1` on a line holding no `&` at all.

**Change.**
- The command line ends at its first control character, as the PRM has it for OS_GetEnv.
- The redirection parser no longer steps past the end of the line after a filename at the end.
- "Bad redirection" now gives the descriptor, the limit and the command line.

**Verification (Pi).**
- `spawnplain` followed by `spawn`, with `>>file 2>&1`, `>>file` and `2>&1 >>file`: all three now pass (rc62 failed all three).
- The `spawn` after `workerfork` in W0 passes.

### P103. The malloc caches: a free on a worker makes one; calloc and realloc use them; twice as deep (`stdlib/alloc.c`) - commit `940fc8a`

**Problem.** Strada's stage 2 (10 Dec, rc60's LockStats) took the big lock 846,044 times on the workers, 96% of them malloc's:
- 277,440 frees by threads with no cache (they free what others made, and never malloc);
- 247,979 misses;
- 159,511 frees that found their size full;
- 77,186 callocs and 53,424 reallocs, which never used the cache.

**Change.**
- A worker thread gets its cache on its first free, as on its first malloc. Not on core 0: a finished core-0 thread's node is freed while it is still the running thread, and a cache made then was written after the node had gone.
- `calloc` of up to 16 KB takes from the cache (`malloc` and zeroing).
- `realloc` of a block up to 16 KB: if it already fits, the block is kept; otherwise there is a new one through `malloc`, a copy, and a `free`, each through the cache.
- Each size keeps 128, 64 or 16 blocks (it was 64, 32, 8), so the batches moved under the lock are twice as big. The byte cap is unchanged (1 MB).

**Verification.** `mwcruntest mallocmix` (new) on the Pi: a thread mallocs, another frees (400,000 blocks), and two more churn calloc and realloc, with the contents checked.
- **rc62's library:** 1,328,299 takings of the lock, 446–452 ms.
- **rc63:** 31,751 takings, 216–222 ms.
- **The Y0 set** is as before. `mallocs0` is 51 ms on every thread (rc62: 75 ms off the main thread).

### P104. A fault resumed by moving the pc lets go of `__unixlib_raise_signal`'s hold (`signal/post.c`) - commit `85fb4d7`

**Problem.** The OpenJDK port (10 Dec, rc62): after HotSpot's handler moved the pc of a stack overflow (P87's resume), building the StackOverflowError needed a GC. The thread waited for the VM thread, and UnixLib aborted with "pthread_yield called with context switching disabled". This only happened once threads had run on other cores:
- the error handler takes its hold in SVC mode without the big lock;
- so `__unixlib_raise_signal`'s `PTHREAD_UNSAFE` took a level of its own, let go of by its diverted return;
- a resume through `__signal_restart` never returns, so that level stayed.

**Change.**
- `__unixlib_raise_signal` notes the levels its `PTHREAD_UNSAFE` took.
- The resume lets go of them before `__signal_restart`.
- Not for a nested delivery (P89): it takes none, and it doesn't touch the outer delivery's count.

**Verification.** `mwcruntest resumeblock` (new, Pi, MWC 0.46): after a thread on another core has run, 50 faults are resumed by moving the pc. Each is followed by a join, a timed condition wait and a sleep.
- rc62's library aborted in the first round; rc63 passes twice.
- `faultresume` and `faultnest` pass as before.

### P105. A vfork child's exit no longer leaves its exit state for the parent (`unix/unix.c`, `sys/vfork.c`) - commit `72e439e`

**Problem.** Found answering the OpenJDK port's question about the vfork child's fail pipe. A child that `_exit`s without exec (a failed exec, in Java) recorded its exit's state in memory it shares with the parent:
- the exiting process, used by P24 and P27;
- the exit thread (P41) and P31's exit counts.

Two things then went wrong:
- **The parent's next vfork child** was often given the same process block, was taken for an exit already begun, and left at once with OS_Exit. That ended the parent with status 127.
- **The thread switcher** kept to the old child's exit thread.

**Change.** The state is saved before the vfork (`__fork_pre`) and put back in the parent (`__fork_post`), with a few levels for a vfork child that vforks.

**Verification.** `mwcruntest vforkpipe` (new, Pi): three vforks in a row.
- Each child writes its errno to a pipe and `_exit`s 127; one closes the read end first, one does a `dup2`.
- The parent reads each value and status 127.
- rc62's library ended the program at the second vfork.

### P106. An exit on a thread whose stack is in the mmap area no longer leaves the areas behind (`unix/unix.c`, `sys/_syslib.s`, `sys/mman-pmp.c`) - commit `e0f33d6`

**Problem.** Strada (11 Dec, MWC 0.46): after two stage-2 sessions, about 1 GB of its dynamic areas were left after it quit (`MiniBrowser Heap`, `Heap 2`…`8`, `Heap Block`, `mmap`…`mmap 8`), one set per session. The cause:
- **The fault:** the exit removes the program's mmap areas while running on the exiting thread's stack. If that stack is in one of those areas, the removal faults. Those are P100's opt-in stacks, and riscos-unixlib-web's W30 thread stacks; with MWC the exit is done on core 0 for the thread that asked.
- **Why everything was left:** the fault sent the exit round its second-time path (P24, P27). `__dynamic_area_exit` had already taken the heap's share count down to 0 the first time, so the second call took it below 0 and removed nothing.

**Change.**
- **Exiting on such a stack:** `__exit_status` runs the rest of the exit on the signal handler stack. On another core, core 0 still does the exit, first, as before.
- **A second time round finishes the removal:** `__dynamic_area_exit` carries on at a count of 0 or below, and `__pmp_mmap_exit` removes the areas not yet removed (each is marked gone once it is).

**Verification.** `mwcruntest areaexit` (new) on the Pi: heap and mmap areas in use by three aux threads. It ends in five ways, each with the thread stacks in the mmap area and without:
- returning from `main`;
- `exit` and `_exit` on an aux thread;
- `pthread_exit` on the main thread;
- `abort` on an aux thread.

Results:
- **rc63:** with the stacks in the mmap area, the exit faulted (code 139) and left its heap and mmap areas (about 250 MB).
- **rc64:** all ten runs leave none ("areas" lists only the next run's own heap). The trace shows 20 mmap areas removed and the heap freed each time, never "again". Free memory is the same before and after.

### P107. A free on any thread running on another core makes its cache (`stdlib/alloc.c`) - commit `dfa3313`

**Problem.** Strada's stage 2 on rc64 (11 Dec): 278,934 of 553,686 aux takings were at one `free` call site. Those were frees by threads on the workers with no cache. P103 made a cache on a free only for threads made on another core (`mwc_aux`), and these weren't.

**Change.** A free also makes the cache when `__ul_mwc_aux_self ()` says the thread is running on another core. Threads on core 0 still get theirs only from malloc (P103's reason stands).

**Tried and left out:** giving back (and refilling) nearly a whole size at once for threads that only free (or only malloc) a size.
- `mallocmix` took the lock 39% less often.
- But it ran 4–11% slower (124–133 ms against 120 ms), because the longer holds made the other side wait.

**Verification (Pi, MWC 0.46).**
- `mallocmix`: 119–121 ms, as rc64.
- `ownaux` (new): threads with HotSpot's attribute and `__unixlib_mmap_stacks` 0 and 1 all run on other cores.
- The full regression set and `areaexit` are as for rc64.

### P108. `free (NULL)` returns at once, without the lock (`stdlib/alloc.c`) - commit `c33fa34`

**Problem.** Strada's stage 2 on rc65 (11 Dec): 277,318 of 534,132 takings of the big lock on the workers were at one `free` call site.
- Mapped against our build's disassembly, that site is the plain path, which `free (NULL)` took: the null pointer went past the cache and through `free_unlocked` under the lock.
- WebKit frees null pointers often.
- P107 (a cache on a worker's first free) couldn't help, since these frees never reached the cache.

**Change.** `free (NULL)` returns before anything else.

**Verification (Pi, MWC 0.46).** `mwcruntest freenull` (new): 1,000,000 `free (NULL)` on an aux thread take 3.3 ms, and LockStats counts 3 takings for the whole program. The full regression set is as for rc65.

### P109. `getauxval` (`unix/getauxval.c`, new `<sys/auxv.h>`) - commit `75f745a`

**Problem.** Strada (11 Dec): libraries that check for NEON the Linux way (pixman, libjpeg-turbo, libwebp) have no `getauxval` on RISC OS. Asking RISC OS instead (OS_PlatformFeatures, VFPSupport_Features) from a thread on a worker waits for core 0: about 410 ms each time in stage 2.

**Change.**
- `getauxval` returns:
  - `AT_HWCAP` with Linux's 32-bit ARM bits: VFP, VFPv3/D16, VFPv4, VFPD32 and NEON from VFPSupport_Features' MVFR0/MVFR1; TLS, EDSP, HALF, THUMB and FAST_MULT from the architecture; SWP from `__probe_cpu_caps`;
  - `AT_HWCAP2` (0) and `AT_PAGESZ` (4096);
  - `AT_CLKTCK` and `AT_PLATFORM` ("v7l", or "v8l" if `__get_cpu_arch` reports 8);
  - `AT_SECURE` and the user and group ids.
- Other types give 0 with errno ENOENT.
- The values are read once in `__unixinit` on core 0, so asking needs no SWI.
- `<sys/auxv.h>` has the `AT_` numbers, `HWCAP_ARM_*`, and the kernel's `HWCAP_NEON`, `HWCAP_VFP*` names.
- `-version-info` 21:0:16.

**Verification (Pi 4).**
- `mwcruntest freenull`: HWCAP &9B0D6 (NEON, VFP, VFPv3, VFPv4, D32, TLS); platform "v7l"; page size 4096; an unknown type gives 0 and ENOENT.
- The same HWCAP on an aux thread.

### P110. mmap claims pages ahead into the cache (`sys/mman-pmp.c`) - commit `2ca37e2`

**Problem.** Strada's stage 2 with `UnixLib$MMapCache 256` (11 Dec): about 3,672 of UnixLib's own `OS_DynamicArea` SWIs, nearly all the forwarded ones.
- Nearly all came from mmaps of fresh pages: two SWIs for each (21 claim, 22 map).
- A bigger cache didn't help, because those pages had never been in it.

**Change.** When an mmap's fresh claim reaches the end of its range, the free pages just after the range are claimed and mapped by the same two SWIs, up to `UnixLib$MMapAhead` KB in all.
- The default is 512 KB, one SWI's worth (128 pages). Setting it to 0 turns this off.
- The extra pages go into the page cache: read/write, and not zeroed. A commit zeroes cached pages before use, as before. Following mmaps then take them with no SWI.
- Only within the cache's limit, and only where the physical limit allows. If the claim fails with the extra pages, those claimed are given back and the run is claimed alone.
- Pages are BUSY while the lock is let go of, as for the run itself (P78).
- `__pmp_stats_ahead ()` counts them. `UnixLib$MallocStats` shows the count as "(ahead N)". `__pmp_stats` is unchanged, because callers' arrays hold 8.

**Verification (Pi, MWC 0.46).** `mwcruntest mapahead` (new) makes 200 fresh 64 KB maps, each checked as zero on arrival, then unmaps and remaps them all:

| `UnixLib$MMapAhead` | SWIs |
|---|---|
| 0 | 412 |
| 256 | 110 |
| 512 (default) | 60 |

- 0 wrong in every case.
- `mapcache` is unchanged: 0.03 SWIs a pair.
- The full regression set is as for rc66.

### P111. `UnixLib$MallocCacheDepth` (`stdlib/alloc.c`) - commit `07c287a`

**Change.** An opt-in multiplier, 1 to 8 (default 1, so as before), of the per-thread malloc cache:
- each size's limit (capped at 255, the count's range);
- the byte cap.

It is read when the first cache is made. Strada asked for it, to try depths.

**Verification (Pi, MWC 0.46).** `mwcruntest mallocmix`:

| Depth | Time |
|---|---|
| 1 | 122 ms |
| 2 | 168 ms |
| 4 | 172 ms |

- 0 wrong at every depth.
- Deeper is slower here, as with the adaptive batches tried for P107. That is why it is opt-in.

### P112. Executable maps served from the page cache get execute access (`sys/mman-pmp.c`) - commit `711dfb1`

**Problem.** Strada 0.0.0.198 on rc67 (11 Dec): stage 2's web task took a prefetch abort in JIT code on a worker, at pc = address &A60DBC40, and Octane never drew. With `UnixLib$MMapAhead 0` the page loaded normally.

**Cause.** A commit of cached (or kept) pages gave them the asked-for access only when `ap != ap_fill`, on the assumption that they were already `ap_fill`. But cached pages are plain read/write. For `PROT_READ|PROT_WRITE|PROT_EXEC`, `ap == ap_fill`, so they stayed read/write, without execute. Code written there and jumped to aborted.
- The bug dates from P54, but it was met rarely: cached pages came only from munmap.
- P110 put pages ahead into the cache, right where JSC maps its executable memory, so it showed at once.
- On core 0 the same test with rc67 hung in the abort; it took Alt+Break to stop.

**Change.**
- The cached/kept run is compared with the read/write access (`ap_rw`), so a different access, execute included, is set by OS_DynamicArea 22.
- Pages taken ahead are mapped read/write, not with the run's access, so they match what the cache assumes.

**Verification (Pi, MWC 0.46c).**
- `mwcruntest mapexec` (new) makes read/write maps, then read/write/execute maps that take cached pages, then writes and runs code in each, on this core and on another. Result: 0 wrong, with `UnixLib$MMapAhead` unset and with 0.
- The rc67 build of the same test hangs.
- `mapahead` is unchanged (60 and 412 SWIs). The full regression set is as for rc67.

### P113. `__unixlib_malloc_cache_depth` (`stdlib/alloc.c`) - commit `8192d55`

**Change.** A program's own cache depth: `int __unixlib_malloc_cache_depth = <1-8>;`, or the same int set at run time before the first cache is made.
- It is read when the first thread cache is made.
- `UnixLib$MallocCacheDepth` still overrides it.
- The default stays 1.

**Why.** Strada's stage 2 on rc67 (Octane):

| Depth | Octane | Aux takings |
|---|---|---|
| 1 | 4969 | 264,578 |
| 2 | 5123 | 157,403 |
| 4 | 4867 | 142,670 |

- Strada sets depth 2 for stage 2 only, as it does its heap sizes.
- Our `mallocmix` is slower at 2 (123 ms against 168 ms), so no change of default.

### P114. The program's malloc cache depth is followed at any time (`stdlib/alloc.c`, `pthread/mwcrun.c`) - commit `e572f18`

**Problem.** Strada 0.0.0.199 (11 Dec) set `__unixlib_malloc_cache_depth = 2` in the web task's main, and LockStats showed depth 1 still: 263,772 aux takings, the same as depth 1.
- P113 read the int only when the first thread cache was made.
- Since P62 core-0 threads have caches too, so the first cache is often made before `main`. That latched the depth.

**Change.** The int is looked at whenever the lock is held for the cache:
- when a cache is made;
- on a miss's refill;
- when a full size is given back.

A change therefore takes effect for every thread's cache from then on. Changing it is safe: a size over its new limit, or a cache over the byte cap, is given back on its next free.
- `UnixLib$MallocCacheDepth` still wins.
- LockStats' "malloc cache" line ends with `depth N`.

**Verification (Pi, MWC 0.46c).** `mwcruntest depthlate` (new) runs mallocmix's threads three times, setting the int to 2 and then 1 between runs.

| | Depth after each run | Times |
|---|---|---|
| Int set late | 1, 2, 1 | 121, 163, 120 ms |
| `UnixLib$MallocCacheDepth 4` | 4, 4, 4 | 166 ms each |

- LockStats shows `depth 1` at the end.
- The full regression set is as for rc68.
- `freenull` reads 5.6 ms against 3.3 ms, from the same code (`cmp r0, #0; bxeq lr` at `__free`). It moved in the image, so the difference is placement, not the change.

### P115. `pthread_join` of a thread MWC has already ended and freed returns (`pthread/mwcrun.c`) - commit `71a0fce`

**Problem (Octave's gap 27, 11 Dec).** At `Wimp_CloseDown`, and at Service_NewApplication, MWC ends a task's threads on other cores and frees its records of them, state words included. OpenBLAS's library destructor then joined its threads. `pthread_join` watched the freed state word and waited for ever on core 0, which froze the desktop at Octave's exit. Octave worked around it by stopping OpenBLAS's threads before `Wimp_CloseDown`.

**Change.** The join first asks `MWC_ThreadInfo` about the thread, and again on each pass while it waits. An error means MWC no longer knows the thread, so the thread has ended:
- with its `pthread_exit` value, if it got that far (the value is in its node);
- otherwise as if cancelled (`PTHREAD_CANCELED`).

Its handle is forgotten, not passed to `MWC_ThreadFree`, because the number may belong to another thread now. Its stack and node are freed as usual.
- A normal join is unchanged apart from that one `MWC_ThreadInfo` call: the trace shows the usual `ThreadFree`.

**Verification (Pi, MWC 0.46c).** `mwcruntest closedown` (new) does the following, as a Wimp task:
1. Starts a sleeping thread and one that returns 77.
2. Calls `Wimp_CloseDown`.
3. Joins both.

Both joins return within 0.6 ms: the sleeper with `PTHREAD_CANCELED`, the other with 77. The trace shows "join: gone" for both.
- The full regression set is as for 5.0.3.13.
- `*MWCInfo` shows 0 live threads after it.
- I did not run the old library's behaviour; it would hang core 0.

### P116. Anonymous mmaps of 2 GB and more are refused at once (`sys/mman-pmp.c`, `sys/mman-armeabi.c`) - commit `cc76965`

**Problem (OpenJDK, 11 Dec).** A 32-bit HotSpot whose `getrlimit (RLIMIT_AS)` said "no limit" probes for memory:
- `mmap (PROT_NONE)` of 3800 MB, then halving towards 2 GB, then `munmap`;
- each probe that fit no existing area made a new area of that size, up to 8.

After such a run, no later program on the Pi could reserve 64 MB until a reboot. Exit removes the areas (`__pmp_mmap_exit`), so what was left behind isn't known. The reproducer wasn't run on the old library, because it may need a reboot afterwards.

**Change.** An anonymous mapping of 2 GB or more fails with ENOMEM before any area is made, and isn't passed on to ARMEABISupport.
- Half the 32-bit address space can't be given anyway.
- `(len + PAGE - 1)` would also wrap near 4 GB.

**Verification (Pi, MWC 0.46c).**
- `mwcruntest bigmap` (new): 3800, 2900 and 2048 MB are refused with ENOMEM in under 5 µs, with no new area. 64 MB `PROT_NONE` still reserves.
- OpenJDK's `bigmap` reproducer, built with this library: every probe of 2 GB and more fails at once, "allocatable: 2047 MB". `bigmap check` (64 MB) then succeeds.

### P117. pread and pwrite remember the position instead of setting it back (`unix/dev.c`) - commit `4251c67`

**Problem (OpenJDK, 12 Dec).** Java's font test took 38.2 s on worker cores against 11.1 s on core 0. MWCInfo showed 18,139 `OS_Args` calls, which waited 26.9 s for core 0 to do 3 ms of work. Each `pread` was four SWIs:
1. `OS_Args` GetFilePtr;
2. `OS_Args` GetExtent;
3. `OS_GBPB 3`;
4. `OS_Args` SetFilePtr, to put the pointer back.

From a worker, each of these is a round trip to core 0.

**Change.** The descriptor's position goes into the table of remembered positions instead of being set back. That table is already used for a position past the end (W28): it is set as the file pointer by the next read, write or exec, and lseek and the next pread read it with no SWI. A run of preads is two SWIs each (GetExtent and `OS_GBPB 3`). `pwrite` is the same, with one SWI each.
- A handle that stays open after close (one from the OS, such as a redirection's) gets the position back as its pointer at close, as before.
- The extent check stays, so a read past the end never reaches the filing system.

**Verification (Pi, MWC 0.46c).** `mwcruntest preadmix` (new) checks that the position other calls see doesn't change: read and lseek after preads, a dup's position, write after pwrite, end of file, and past the end with the gap of zeros. It then times 2,000 preads of 512 bytes on a worker.

| Build | `OS_Args` calls (MWCInfo) | Time |
|---|---|---|
| 5.0.3.14-rc1 | 6,000 | 670 µs a pread |
| This change | 2,001 | 629 µs a pread |

- The `OS_Args` waits fall from 0.94 s to 0.07 s.
- On a quiet machine `OS_GBPB` dominates. On a busy core 0, where OpenJDK's `OS_Args` waited 15–20 ms each, the saving is the waits.
- `preadtest` passes, and the full regression set is as for 5.0.3.14-rc1.

### P118. `UnixLib$MWCTrace` notes a core-0 thread asked for from an aux thread (`pthread/create.c`, `pthread/mwcrun.c`) - commit `5fe5b75`

**Problem (OpenJDK, 12 Dec).** A thread made by an aux thread is an aux thread, whatever its attribute says. OpenJDK's AWT Wimp thread was made from a Java thread on a worker with `pthread_attr_setmwc_np (&a, 0)`. So it ran on a worker, and its forwarded `Wimp_PollIdle` stalled the program (MWC 0.47b now refuses it). Nothing showed that the attribute had been overruled.

**Change.**
- `pthread_create` on an aux thread with an attribute asking for core 0 counts it, and remembers the start routine.
- The next `UnixLib$MWCTrace` line written from core 0 is preceded by `create: core 0 asked from an aux thread: aux (times, fn)`. The trace can't be written from aux threads, so `trace_line` was split out of `__ul_mwc_trace`.
- Behaviour is unchanged.

**Verification (Pi, MWC 0.47b).** `mwcruntest core0fromaux` (new): an aux thread makes a thread asking for core 0, and it is an aux thread (PASS). The trace reads `create: core 0 asked from an aux thread: aux (times, fn) 00000001 00010D28`, which is the test's `c0a_child`.

### P119. The main thread's stack isn't freed when its node is cleaned up (`pthread/context.c`) - commit `d11f6f1`

**Problem.** `mwcruntest exitmain` without MWC: the main thread calls `pthread_exit`, three threads finish, and the program's exit ends in "Internal error: abort on data transfer" in ARMEABISupport (+&1228), shown as "Application may have gone wrong". 5.0.3.14-rc1 does the same, so it is old.
- **Cause:** a double free. `__pthread_cleanup_idle` freed the main thread's ARMEABISupport stack, whose handle is in its node from `__get_main_stack`. SharedUnixLibrary then freed the same handle (`PROC_STACK`) at the exit.
- **Why MWC hid it:** with MWC, the program ends from the idle thread by another path.

**Change.** The stack whose handle is the process's main stack handle (`sulproc->stack_handle`) is left for the exit to free, as the main stack always was. Other threads' stacks are freed as before.

**Verification (Pi).**
- **Without MWC:** `exitmain` ended cleanly 3 times out of 3, with no error box.
- **With MWC 0.47b:** also 3 out of 3.
- **The rest of the set,** with and without MWC: the core-0 sets (LockKeys … ITimer), MWCModes, MWCStack, MWCAsk, UpCall6, ExitJoin, the fork, exit and Stage2 sets, and 19 mwcruntest modes behaved as before.
- **Not this change:** `Clock`'s "reads between OS_ReadMonotonicTime's" check fails with MWC 0.47b (27–38 of 100,000 reads late). The 5.0.3.14-rc2 `clocktest` fails the same way, and it passed with MWC 0.46/0.47a, so the cause is MWC 0.47b. Reported to Multicore.
- A test fix found on the way: `mwcruntest suspend` without MWC suspended a core-0 thread and never resumed it, so its join deadlocked.

### P120. Core 0's counter clock agrees with OS_ReadMonotonicTime near a centisecond (`time/clk_gettime.c`) - commit `c42fa78`

**Problem.** `clocktest` check 5 with MWC 0.47b: 27–38 of 100,000 `clock_gettime (CLOCK_MONOTONIC)` reads on core 0 were "late", a few microseconds into a centisecond that OS_ReadMonotonicTime, read just after, hadn't reached. The rc2 `clocktest` did the same, and it passed with MWC 0.46/0.47a, so the timing had changed, not UnixLib. 30 in 100,000 is a lead of about 3 us.
- **Cause:** since P72, core 0 reads MWC's counter (CNTVCT) directly, from an anchor taken once. The anchor's time is read just after its counter value, so it is a moment late. The OS's centisecond also goes up only when core 0 takes the tick interrupt, some microseconds after the timer reloads. ARMv7/v8 can take a pending interrupt lazily: an ISB, a SWI or another exception makes it happen (ROOL forum, "HAL timer issues", Jeffrey Lee, Dec 2026). ROOL's proposed nanosecond timer also says OS_ReadMonotonicTime64 and OS_ReadMonotonicTime aren't guaranteed to always agree. So a counter-only clock can't promise the OS's centisecond at a boundary.

**Change.**
- **Away from a centisecond:** if the counter's time is more than 250 us (`C0_BAND`) from one, it is used as before, with no SWI. That is about 95% of reads.
- **Near one:** the counter is read, then OS_ReadMonotonicTime (whose SWI takes any pending tick interrupt first), and the time is clamped into that centisecond. A time that only goes up, clamped into a centisecond that only goes up, still only goes up.
- **If they disagree by more than 2 ms (`C0_LIMIT`):** core 0 goes back to the HAL way (T8). The last time given is first raised to the counter's time, so the clock can't go back.
- **Unchanged:** aux threads, the anchor itself, and everything without MWC.

**Verification (Pi 4, MWC 0.47b).**
- **`clocktest`:** 6 runs, check 5 "0 early, 0 late" each time; reads still cost 0.15–0.20 us.
- **The rest of the set:** the core-0 set (LockKeys … ITimer), MWCRun, MWCModes, MWCStack, MWCAsk, UpCall6, ExitJoin, the fork and Stage2 sets, 19 mwcruntest modes, `core0fromaux` and `exitmain` ×3 behaved as in rc3.

### P121. A Thumb undefined instruction's pc, when RISC OS reports it as an error (`signal/post.c`) - commit `120f650`

**Problem.** Found while answering Strada's TaskWindow report. `__ul_exception_from_error`, the path for a hardware exception that RISC OS reports as an error (&80000000), took 4 off the dump's pc for an undefined instruction. That is right for ARM code. In Thumb state the CPU's return address for an undefined instruction is the instruction + 2, whether it is a 16-bit or a 32-bit instruction. So a handler's `arm_pc`, and the "Fatal signal" registers, would be 2 bytes before the instruction. The other path, the environment's undefined-instruction handler, already took 2 off in Thumb state (P87).

**Change.** Take 2 off when the dump's CPSR has the T bit, and 4 otherwise. Prefetch and data aborts (8) are the same in both states and are unchanged.

**Verification (Pi 4, MWC 0.47b).**
- **New test `illpctest`:** an ARM `udf`, a Thumb 16-bit `udf` and a Thumb 32-bit `udf.w`, each with a SA_SIGINFO handler that checks `arm_pc` and carries on after the instruction. All three gave the instruction's own address.
- **The fix itself isn't exercised:** on this Pi the signal came through the handler path. A build without P121 gave the same, right result, and the test can't make RISC OS take the error path. The handler path's Thumb rule, which P121 copies, is confirmed by the test.
- **The rest of the set:** faulttest, the core-0 set (Clock included), the fork, Stage2 and exitmain sets, 19 mwcruntest modes, `core0fromaux`, and the MWC set (whose `fault` mode raised its usual box) behaved as in rc4.
- **One unexplained hang:** the first version of the test (all cases in one run, no guard) froze the desktop once, and the owner restarted the Pi. Since then the test runs one case per argument, with unbuffered output, a guard against more than 10 signals, and nops before each Thumb `udf`. That version, and the full run, passed.

### P122. One SWI to core 0 for lseek + read on another core, not four (`unix/dev.c`) - commit `d6eb7ba`

**Problem.** Multicore, 15 Dec: on a thread on another core (MWC), each `lseek` + 4 KB `read` sent four SWIs to core 0. Every forwarded SWI is a round trip, however little work core 0 does for it. On the ARMX6, the OS_Args and ARMEABISupport_StackOp calls cost 4.1 s of filet2's 10 s.
- **`lseek` (SEEK_SET):** OS_Args GetExtent, to decide whether the position is past the end, then OS_Args SetFilePtr.
- **`read`:** ARMEABISupport_StackOp, from `touch_stack_pages` asking whether the buffer is in a stack, even for filet2's anonymous mmap; then OS_GBPB 4.

**Change.**
- **`lseek` on another core:** the position is only remembered, inside the file or past it, as a pread's already is (P117). It uses no SWI. On core 0 the pointer is set at once, as before. Everything already treats a remembered position as the descriptor's position: SEEK_CUR, read, write, pread, exec, and close (P117).
- **`read` at a remembered position, on any core:** OS_GBPB 3 reads at the position, one SWI. If no bytes were read, the position stays remembered; otherwise the pointer is after them, as OS_GBPB 3 leaves it.
  - **A handle open for writing:** the extent is read first, so a position past the end is never set as the pointer (which would extend the file). That's two SWIs.
  - **A read-only handle** (opened here with OPENIN, so it can't be extended): an error, such as a position past the end, falls back to the old way, which gives end of file.
  - **A handle from the OS** (a redirection's) always counts as writable.
- **`touch_stack_pages`:** no SWI for memory UnixLib knows isn't a stack: the program and its heap in application space, the heap's dynamic area, and UnixLib's own mmap area. Other buffers are asked about as before.

**Verification (Pi 4, MWC 0.47b level 15).**
- **New `mwcruntest lseekread` (on an aux thread),** checking:
  - read-only: lseek and SEEK_CUR, reads that continue, short reads at the end and end of file;
  - past the end: end of file, with the position kept;
  - pread after lseek, and a dup's shared position;
  - read/write: a read past the end doesn't extend the file, a write after lseek lands in place, and a write past the end fills the gap with zeros;
  - then 2 s each of lseek + read of 4 KB into an anonymous mmap and into a stack buffer, every 97th byte checked.
  - Result: PASS, 0 wrong.
- **`*MWCInfo` over one run:** 3,187 reads gave OS_GBPB +3,201, OS_Args +21 (set-up only) and StackOp +1,601 (the stack-buffer half only). rc5 gave 1 OS_GBPB, 2 OS_Args and 1 StackOp per read.
- **Speed on the Pi is unchanged** at about 800 reads a second: core 0's SD card read (about 530 us each) is most of it there. The waits saved are what dominated Multicore's ARMX6 figures.
- **The rest of the set** behaved as in rc5: the core-0 set (LSeek, Clock), the fork, Stage2 and exitmain sets, 19 mwcruntest modes (`preadmix` included), `core0fromaux`, faulttest, illpctest, and the MWC set (with its usual fault box).

### P123. fegetexceptflag and feupdateenv; /dev/dsp gives ENODEV for a read-only open and with no DigitalRenderer (`fenv/`, `include/fenv.h`, `sound/dsp.c`) - commit `d4a77cf`

From the GNU Octave port's gaps 28, 30 and 32 (`Octave/work/UNIXLIB-GAPS.md`, its riscos9 work: HDF5, libsndfile, PortAudio, curl).

**Gap 28.** `<fenv.h>` declared `fegetexceptflag` and `feupdateenv`, but `libunixlib.a` didn't have them, and both were declared returning `void` (C99: `int`). HDF5's `H5Tinit_float.c` uses `if (feupdateenv (&e) < 0)`.
- **Change:** both added (new code, `fenv/fegetexcptflg.c` and `fenv/feupdateenv.c`), and both now declared `int`.
  - `fegetexceptflag` stores the flags `fetestexcept` reads.
  - `feupdateenv` keeps the exceptions raised now, installs ENVP with `fesetenv`, then raises them again with `feraiseexcept`.
- **Compatibility:** the SCL already provided both as `int`. A caller that ignored a `void` result is unaffected.

**Gap 30.** `/dev/dsp` only plays (reads return nothing). An open for reading alone succeeded, so PortAudio's OSS host API listed an input device that never recorded.
- **Change:** an `O_RDONLY` open fails with ENODEV. Write and read/write opens are unchanged.

**Gap 32.** With no SharedSoundBuffer and no DigitalRenderer (RISC OS on Linux, ROL), the open failed with the RISC OS error "File 'System:Modules.DRenderer' not found".
- **Change:** when DigitalRenderer still can't be found after trying to load it, the error is ENODEV, so a port can say there is no sound device.

**Not changed:**
- **Gap 29 (`_POSIX_VERSION` 199009L):** raising it would tell configure scripts that UnixLib has all of POSIX.1-2008, which it doesn't. The four libraries test each feature themselves.
- **Gap 31 (`select` on `/dev/dsp` always ready):** blocking writes already pace playback correctly. Real readiness is a larger change, left for later.

**Verification.**
- **Host:** `make check` passes; the /dev/dsp host tests (180 checks) include the new read-only case.
- **New test `fenvtest`,** run on RISC OS on Linux (5.31-39, the machine TestAgent reaches as of 16 Dec):
  - 1/0 gives FE_DIVBYZERO, which `fegetexceptflag` returns;
  - `feholdexcept` clears it, and 1/3 then gives FE_INEXACT;
  - `feupdateenv` returns 0 and leaves both flags set;
  - rounding is unchanged;
  - `/dev/dsp` O_RDONLY gives ENODEV.
  - Result: PASSED.
- **On the same machine** (no sound modules), an `O_WRONLY` open of `/dev/dsp` now gives ENODEV.

### P124. getenv of a RISC OS variable keeps a buffer per thread (`unix/ul_getenv.c`) - commit `6cca29b`

**Problem.** `getenv` of a name with a `$` (a RISC OS variable) put the value in a malloc'd buffer kept in one static variable, and the next call freed it. With threads, two calls at once freed each other's buffer, or the same one twice, corrupting the heap. A thread switch on core 0 between the `free` and the store could do it too.
- **How it was found:** with the new `mwcruntest regcheck` on the ARMX6 (MWC), three threads on other cores reading `Wimp$ScrapDir`. The program died at `pthread_join`, with a data abort freeing a worker's malloc cache and the bytes "SCSI" (the start of the value) in a freed block's links.

**Change.**
- **Before any thread exists:** the one buffer is used as before.
- **Once threads exist:** each thread has its own buffer (thread-specific data from a key made once, freed when the thread ends), so a value stays valid until the same thread's next call. That is what a single-threaded program always had.
- **If the key can't be made:** values are not freed, a small leak rather than a race.

**Verification.**
- **ARMX6 (MWC 0.47 A9, level 15),** `regcheck 60`: 3 core-0 threads plus the main thread checking r0–r12 at every step (503M steps), and 3 worker threads doing getenv + lseek + read (about 40,000 rounds). 0 wrong, no crash. Before the fix, the 20 s run crashed.
- **RISC OS on Linux (5.31-39, one core),** `regcheck 10`: 6 threads switched by the ticker, 235,301 getenv rounds, 0 wrong.
- **The core-0 set on RISC OS on Linux:** LockKeys through ITimer, Fenv and FirstTouch all pass. Procs "fails" there only because it asks for 2, 3 and 64 cores on a 1-core machine.
- **Found on the way, not UnixLib:** `illpctest`'s 32-bit Thumb `udf.w` shuts RISC OS on Linux down; the ARM and 16-bit Thumb cases are fine. Reported to the ROL test bed.

**`regcheck`** was written for riscos-mesa's 0 A.D. M5b report (core 0's r2 took r10's value). It didn't reproduce that.

### P125. Core 0 takes over the big lock from a thread MWC no longer knows (`pthread/mwcrun.c`) - commit `e499d06`

**Problem.** At `Wimp_CloseDown` MWC ends a task's threads on other cores and frees their records. One that held UnixLib's big lock never let go, and core 0 waited for it for ever ("UnixLib: core 0 still waiting for the big lock", the desktop stopped).
- **Why the takeover failed:** core 0 already takes the lock over from a thread that faulted or was killed (`owner_dead`). But it took `MWC_ThreadInfo`'s error, which means MWC doesn't know the thread, as "alive". P115 had handled the same case for joins.
- **How it was found:** on the ARMX6, with `mwcruntest regcheckwimp`, a Wimp task closing down while its worker threads were in forwarded SWIs. The owner had to stop the task with Alt+Break.

**Change.** That error counts as dead too. The existing checks still apply first: the lock still has that owner, with the same handle, and the node is still a thread.

**Verification (ARMX6, MWC 0.47 A9 build).** `regcheckwimp 30` and `20` now end normally after `Wimp_CloseDown`.

### P126. UnixLib$CtxCheck: check a switched-out thread's saved registers (`pthread/context.c`, `incl-local/pthread.h`) - commit `b0c4d4d`

**Why.** For 0 A.D.'s M5b (riscos-mesa, Multicore, 0AD, 16 Dec): core 0's r2 took r10's value between two register-only instructions, with the task pool on other cores. Register tests (UnixLib's regcheck and regcheckwimp, Multicore's MWCTest33–35) found no restore path at fault. Multicore suggested checking whether a thread's saved context is written while it is switched out.

**Change.** With `UnixLib$CtxCheck` set (not 0; read once):
- **Switching out:** `__pthread_context_switch` copies the outgoing thread's saved r0–r15 and cpsr, with a checksum.
- **Switching in:** before the incoming thread runs, they are checked, before an asynchronous cancellation changes the pc.
- **On a difference:** a report goes to `<Wimp$ScrapDir>.ULCtxCheck`, written with SWIs (no stdio, no heap). For each changed word it gives the old and new value and whose saved value the new one is, then all 17 saved words. The thread is then sent to `__ul_ctx_check_stop`, which writes one line to stderr and aborts.
- **Nothing is printed on the screen.**
- **Unset (the default):** one test per switch, no other change.
- **Struct:** `struct __pthread_saved_context` (internal) gains its fields at the end, after everything the assembler uses. New threads start with no checksum.

**Verification (ARMX6, MWC).**
- **New `mwcruntest ctxcorrupt`:** the main thread copies a switched-out core-0 thread's saved r10 into its saved r2. The check caught it: "r2 (word 2 …): saved &020F18E1, now &0A0F18E1 (the saved r10's value)", then SIGABRT, rc 198.
- **No false alarms:** with the check on, `regcheck 20` and `regcheckwimp 20` pass, 0 wrong.
- **The core-0 set, native on the ARMX6:** LockKeys … ITimer, Fenv, IllPC (all three cases) and Fault behaved as before.

### P127. No UpCall 6 handler on RISC OS for Linux (`pthread/upcall6.c`) - commit `138f6ae`

**Problem.** Multicore, 16 Dec: on RISC OS on Linux (5.31-39, the Pi 4), a program making `OS_UpCall 6` with r2 = "V3DR" got "Illegal Instruction" in SVC mode, in the RMA. That is UnixLib's UpCall 6 handler (P21). It is copied into the RMA and uses `MRS`/`MSR` on the CPSR, which code loaded from disc can't use on RISC OS for Linux. That's why UnixLib's other mode changes go through its HAL there (`__ul_global.pvops`, O1).

**Change.** UpCallV isn't claimed when `__ul_global.pvops` is set. RISC OS for Linux has no V3DRender to make these UpCalls, so nothing is lost.

**Verification.**
- **RISC OS on Linux:** `up6test off` passes, and plain `up6test` runs with no Illegal Instruction. Its three "wrong" lines are only that nothing claims the UpCalls there now, as intended.
- **ARMX6 (native, MWC):** `up6test`, `up6test off` and `up6test fwd` all pass, as before.

### P128. UnixLib$CtxCheck also checks the callback register block and the restore (`signal/_signal.s`, `pthread/_context.s`, `pthread/context.c`) - commit `8193da4`

**Why.** 0AD's RunM9 (16 Dec): with P126's check on, 0 A.D. ran 3½ minutes into a fight and died (a SIGILL in libMesaGPU, lr = r7 = r9 = a data address). The switch-out check stayed quiet. 0AD asked for the two places it doesn't see (Multicore's step 3):
- the callback register block, between the kernel writing it and UnixLib using it;
- what the final `LDMIA r14, {r0-r14}^` loads.

**Change.** Still only with `UnixLib$CtxCheck` set, read at start-up now (`__ul_ctx_check_init`, from `__pthread_prog_init`):
- **`__h_cback` entry:** copies the 17 words of the callback register block as the kernel wrote them (`__ul_ctx_dbg[7..23]`).
- **`return_quickly`** (no switch) and **`__pthread_callback` entry** (before the copy to the save area): compare the block with that copy, and use the copy up. A yield writes the block itself and finds no copy. `__h_cback_common` drops it.
- **The end of the switch:** a copy of the incoming thread's save area is made (after an asynchronous cancellation changes its pc).
- **Just before the restore's `LDMIA`:** the save area is compared with that copy.
- **On a difference:** the check records which word, its old and new value, and where, then sets the pc being restored to `__ul_ctx_check_stop` (now built as ARM code: the T bit is cleared with it). The stop routine writes `<Wimp$ScrapDir>.ULCtxCheck` and a line on stderr, then aborts. Nothing is printed on the screen.

**Limits.**
- A write landing before `__h_cback` takes its copy can't be seen: the copy itself is then wrong.
- Nor can one in the few instructions after the last check.

**Verification (ARMX6, MWC 0.47 A9 build).**
- **New `mwcruntest cbcorrupt`:** a thread on another core keeps writing &DEADBEEF into the block's r2 while core-0 threads spin. The check caught it: "the callback register block changed between the kernel writing it and UnixLib using it … r2 (word 2): was &020BE83F, now &DEADBEEF", then a stop.
  - Before that, twice, a spinning thread got r2 = &DEADBEEF unseen: the limits above.
- **`ctxcorrupt`:** still caught by P126's check.
- **No false alarms:** with every check on, `regcheck 20` (24 + 68 loops) and `regcheckwimp 20` (605 polls) pass, 0 wrong.
- **Host:** `make check` passes.

### P129. The mmap cache's trim gives back one batch of pages at a time (`sys/mman-pmp.c`) - commit `1ff86c9`

**Problem.** Found while reading the mmap code for 0 A.D.'s M8 (a memset into an unmapped page on the ARMX6, 16 Dec). riscos-mesa later showed that M8 was a different fault: the condition flags changed between a `cmp` and a `bls`, and a clearing loop then ran through 114 MB of the heap. This one is separate and real, but rare.

When more pages are cached than the cache's limit, `pmp_trim` gives the highest cached pages back to RISC OS in runs, through `pmp_release`. A run could be longer than one batch (128 pages). Between batches, a thread on another core lets the big lock go for the SWIs (P77). Meanwhile another thread's `mmap` could take cached pages from a later batch of the same run: KEPT, then MAPPED, zeroed and in use. The trim's next batch then read them as mapped pages and gave them back. The new mapping was left with pages that had nothing behind them, so its next touch faulted.

**When it can happen.** Only when the trim runs in a call whose own hold is the thread's only hold, on another core. `mremap` shrinking a mapping is one such call. `munmap`'s `PTHREAD_UNSAFE` is a second hold, so `munmap` never lets the lock go. malloc's calls are under malloc's lock.

**Change.** `pmp_trim` passes at most 128 pages to each `pmp_release`. One batch's pages are read and marked BUSY with the lock held, and the scan goes on from what the pages are once the lock is back. The SWIs made are the same.

**Verification.**
- **ARMX6, MWC 0.47 build 88: new `mwcruntest trimrace 600`** (`UnixLib$MMapCache 4`). A thread on another core maps 6 MB and shrinks it to one page with `mremap`, while core 0 maps 4.7 MB and writes every page, and a SIGSEGV handler counts faults. It passes on rc12: 0 faults, every page zeroed.
  - The rc11 library passed too (600 rounds, and 1,500 with `munmap`). The window is a few hundred microseconds and was never hit. So the fix rests on the reading above, not on a reproduction.
- **On the same run:** `mapcache`, `pmprace`, `pmpmt` and the default `mwcruntest` set all pass.

### P130. A fatal SIGSEGV/SIGBUS report names the data address and what holds it (`signal/post.c`, `sys/mman-pmp.c`) - commit `21d36b1`

**Why.** M8's report gave the registers but not the faulting address, nor whose memory it was. Telling a heap use-after-free from a dynamic area with nothing behind it took a disassembly. Multicore asked for `*Where` after each crash for the same reason.

**Change.** After the registers, the report for SIGSEGV and SIGBUS adds a "Data address" line:
- **The address** comes from the exception path (P87). Otherwise it is decoded from the faulting ARM instruction.
- **If it is in one of UnixLib's mmap areas:** the area, its base and size, how many pages are cached, and the page's state (free, reserved, mapped, PROT_NONE, cached, stale, busy, kept) and protection. The new `__pmp_describe` reads these without the lock, since the program is ending.
- **Otherwise:** the dynamic area that holds it, by name, base, size and largest size, and whether the address is past its current size (found with `OS_DynamicArea` 3 and 2). If no area holds it: "the application space" or "no dynamic area found".

**Verification (ARMX6).** New `mwcruntest fatalmap` writes into a PROT_NONE page of its own mapping with no handler. The report says: "Data address &6203F00C: UnixLib's mmap area 1 (base &6203E000, 16384 pages, 125 cached), page 1: PROT_NONE (hidden), prot 0".

### P131. UnixLib$CtxCheck also checks the copy of the callback block into the save area (`pthread/_context.s`, `pthread/context.c`) - commit `e35a902`

**Why.** 0AD's run 4 of the 10-run series (16 Dec, UnixLib 5.0.3.13, MWC build 89) repeated M5b exactly: r2 took r10's value between two register-only instructions in `etna_draw_vbo`. 0AD noted that r10 is 8 words after r2, and asked whether any core-0 path copies registers in two halves of eight.

UnixLib's does. `__pthread_callback` copies the callback block into the thread's save area with two `LDMIA`/`STMIA` pairs of eight registers (a3, a4, v1–v6). Word 2 travels in v1 in the first pair, and word 10 in v1 in the second. Nothing checked that copy:
- P128 compares the block with `__h_cback`'s copy *before* it;
- P126's sum is taken from the save area *after* it.

A wrong copy would have passed both.

**Change.** With `UnixLib$CtxCheck` set:
- **At `__pthread_callback`'s entry:** when the block matches `__h_cback`'s copy, the check marks the copy as checked (`__ul_ctx_dbg[1]` = 2) instead of dropping it.
- **`skip_contextswitch`:** drops the mark, since it makes no copy.
- **`__pthread_context_switch`:** with the mark set, it compares the outgoing thread's save area (r0–r15 and the PSR) with that copy before taking P126's sum. On a difference, the thread's pc becomes `__ul_ctx_check_stop`. Its report says "the callback register block was copied into the thread's save area wrongly", with the word, both values and the block.
- **A callback taken during the switch** (the scheduler runs in USR mode) goes through `skip_contextswitch` and drops the mark. Its block copy can therefore never be compared with the first switch's save area: that switch goes unchecked rather than raising a false alarm.

**Coverage with `UnixLib$CtxCheck` now:** from `__h_cback`'s entry to the final `LDMIA`, every word of a switched thread's registers is compared at each step: the block, the copy into the save area, the time switched out, and the restore. Still not covered: a change before `__h_cback` takes its copy (the kernel's side), and the few instructions after the last check.

**Verification (ARMX6, MWC 0.47 build 89, check on).**
- **`regcheck 20` and `regcheckwimp 20`** (core-0 threads switched by the ticker while workers forward SWIs): 0 wrong, no false alarm.
- **`cbcorrupt`** (a worker keeps writing &DEADBEEF into the block's r2), run twice each with rc11 and with rc13:
  - rc11 caught nothing in either 10-second run (about 500 wrong values each). The P128 checks only see a write that lands between the copy and the compare, and that is a matter of timing.
  - rc13 missed once, and in its second run the new check caught it: "the callback register block was copied into the thread's save area wrongly … r2 (word 2): was &020BEC05, now &DEADBEEF".
- **`ctxcorrupt`:** still caught by P126's check ("r2 … (the saved r10's value)").
- The stderr line at a stop now reads "a thread's registers were changed outside it", for every kind; the file has the details.

### P132. UnixLib$TickerSolo: no thread ticker while one thread is on core 0 (`pthread/ticker.c`, `pthread/exit.c`) - commit `f4022e4`

**Why.** 0AD's r17 (16 Dec): rc13 with every `UnixLib$CtxCheck` check on, and M8 came back (the flags changed between `cmp` and `bls` in `u_vbuf_set_vertex_buffers`) with no check firing. UnixLib's switch is cleared step by step, but its callback handler still runs on core 0, 50 times a second, in the middle of 0 A.D.'s main thread.

With the pool, the helpers and Ion on the workers, the main thread is the only core-0 thread apart from MWC's idle thread. The ticker runs anyway, because it counts every thread, workers included. Each tick switches the main thread out to the idle thread and back. 0AD asked for a way to switch it off, so that a crash without it would rule UnixLib's handler out altogether.

**Change.** Opt-in, with `UnixLib$TickerSolo` set (not "0") and threads on other cores (MWC):
- **The ticker doesn't run** while at most one of the program's live core-0 threads, not counting the idle thread, remains. `__pthread_start_ticker` declines to start it.
- **The idle thread is made before MWC is on.** So the switcher's periodic recheck stops the ticker and removes the Wimp filters (the post-filter would start it again) the first time it finds this.
- **`pthread_exit` of a core-0 thread** stops the ticker again when one is left.
- **A new core-0 thread** starts the ticker as before.
- **Meanwhile,** core-0 threads change only when one blocks or yields. The idle thread's work (an aux thread's fault, signal or exit request) waits for the main thread to block or yield. A program whose only core-0 thread never blocks would see those late, which is why it is opt-in.
- **New `__pthread_ticker_state`** (ticks, running, held), for the test.

Without the variable, nothing changes.

**Verification (ARMX6, MWC 0.47 build 89).**
- **New `mwcruntest tickersolo`** (`TickerSolo` sets the variable), with two aux threads working:
  - main alone on core 0: the recheck stopped the ticker within the first 2 s (32 ticks), then 0 ticks in the next second (running 0, held 1);
  - a second core-0 thread: the ticker ran again (25 ticks in 0.5 s), and both threads made progress (160,378 and 132,140 loops);
  - after it ended: 0 ticks in 1 s, held again;
  - a condition wait on core 0 that an aux thread signals after 200 ms took 200 ms.
- **With the variable set,** the default `mwcruntest` set passes, and so does `regcheck 10` (3 core-0 threads + main: the ticker runs; 0 wrong).
- **Without it,** the default set passes as before.

### P134. Declarations that GCC 14 and later need (`pthread/sem.c`, `stdlib/msort.c`, `string/strndup.c`, `unix/stat.c`, `unix/lstat.c`) - commit `6af91d1`

**Problem.** From Strada (16 Dec): its private UnixLib (rc14 merged as web57) is built with crossdev's GCC 16 toolchain. Since GCC 14 an implicit function declaration is an error, and the build stopped in `pthread/sem.c`: `sem_wait_until` (rc4) calls `__ul_clock_os`, but `internal/os.h` was included only under `PTHREAD_DEBUG_SEMS`. Strada then hit `stdlib/msort.c` (`__mempcpy`).

A build of the whole library with GCC 14's default errors turned on in GCC 10 (`-Werror=implicit-function-declaration -Werror=implicit-int -Werror=int-conversion -Werror=incompatible-pointer-types`) found five in all:
- `pthread/sem.c`: `__ul_clock_os`;
- `stdlib/msort.c`: `__mempcpy`;
- `string/strndup.c`: `__strnlen`;
- `unix/stat.c` and `unix/lstat.c`: `__get_riscosify_control`.

**Change.**
- `sem.c` includes `internal/os.h` always.
- `msort.c` and `strndup.c` declare `__mempcpy` and `__strnlen` (defined in `string/`).
- `stat.c` and `lstat.c` include `unixlib/local.h`.

No public header changes.

**Verification.**
- **The library builds with those four as errors.**
- **No code change:** with the usual flags, all 958 objects disassemble the same as rc14's.
- `make check` passes.
- **Not yet tried under GCC 15 and later's default C23 mode** (no GCC 16 here). Some old glibc files still have K&R-style definitions, which C23 rejects. If Strada's GCC 16 build stops on one, `-std=gnu17` in CFLAGS gets past it.

### P135. Key destructors at thread exit as POSIX has them (`pthread/keydest.c`) - commit `17da5b4`

**Problem.** From riscos-mesa (17 Dec), found from OpenJDK's JOGL crash at exit:
- `__pthread_key_calldestructors` took the head node off the thread's key list and freed it, then called that node's destructor. Keys without a destructor went the same way.
- So a destructor saw every key that came before it on the list (the more recently set ones) as NULL.
- Mesa's glapi keeps its dispatch table in such a key, and libEGL's thread-exit destructor flushed GL. It read a NULL dispatch table, and the call went to pc 0. (libEGL no longer calls GL there, in 20.3.5-30test2.)

POSIX: before each destructor call only *that* key's value is set to NULL; other keys keep their values. Values a destructor sets are handled in further rounds, up to PTHREAD_DESTRUCTOR_ITERATIONS. A second bug came with the old loop: it counted destructor *calls* against PTHREAD_DESTRUCTOR_ITERATIONS (50), so a thread with more than 50 keys with values and destructors missed the rest.

**Change.**
- **In rounds:** each round calls, in key order, the destructor of each key that has one and a non-NULL value, setting the value to NULL first.
  - A key's value set again by a destructor (its own, or one already passed this round) waits for the next round.
  - At most PTHREAD_DESTRUCTOR_ITERATIONS rounds; a round with no calls ends it.
- **The nodes stay on the list until the rounds are over.** Then all are freed with switching held off (K13), with `key_cache` cleared first (P11).
- **Destructors are called with switching on, as before.** No structure changes.

**Verification.**
- **New host test `tests/host/keydest`** (16 checks, in `make check`):
  - a key set after one whose destructor reads it keeps its value;
  - a destructor reads its own key as NULL;
  - a value set again by a destructor runs in the next round (3 rounds of one key; another key set again by a later destructor);
  - 60 keys with destructors all run;
  - every node is freed, and all list changes are made with switching off.

  rc15's `keydest.c` fails 3 of them: the A-before-B case, the round case and the 60 keys.
- **ARMX6 (MWC with the allocated SWI chunk &5B140, build 101 or later):**
  - `keydtest` (extended): on a core-0 thread and on an MWC thread, "B's destructor saw A's value". Then 118 short-lived threads ran, with 944 values set, 944 destructors run and 0 damaged blocks. PASS.
  - The default `mwcruntest` set (keys, `__thread`/emulated TLS from aux threads) passes.

### P136. A read into the thread's own stack makes no StackOp call (`unix/dev.c`) - commit `9ca2bbf`

**Problem.** Before a SWI fills a buffer, `touch_stack_pages` touches the buffer's stack pages (ARMEABISupport maps them on first touch, which a SWI can't trigger). P122 left out heap and mmap buffers, but a buffer on a stack still cost two `ARMEABISupport_StackOp` calls (find the stack, then its bounds) on every read and write. On an MWC worker each is a round trip to core 0. Pi 4, 20 Dec: 2,000 reads into a stack buffer on a worker made 2,001 StackOp calls that waited 681 ms in all.

**Change.**
- A buffer in the calling thread's own mmap stack (P16, P100) returns at once: that stack was mapped whole when it was made.
- For an ARMEABISupport stack, the bounds are asked for once and kept in the thread's node (`stack_lo`, `stack_hi`, new internal fields at the end of `struct __pthread_thread`, cleared in `__pthread_new_node`). A buffer inside them is touched as before, with no SWI. If the bounds can't be had, 1, 1 is kept: it matches nothing and isn't asked for again.
- A buffer in another thread's stack, or only partly in this one, is asked about as before.

**Verification.** New `perftest read` (2,000 lseek + read into a stack buffer, then a 48 KB read into an untouched stack buffer, on core 0 and on an MWC-asked thread), Pi 4, MWC 1.16: data right on both. On the worker StackOp calls fell from 2,001 to 0, and the run from 1,172 to 1,084 ms; core 0's OS_GBPB is the rest (as rc6 found).

### P137. A core-0 thread's sleep is a timed wait (`signal/sleep.c`, `pthread/mwcrun.c`) - commit `e6c4652`

**Problem.** In a Wimp task (a TaskWindow, a desktop program) `sleep`, `usleep` and `nanosleep` on core 0 looped, reading the clock and yielding, and `nanosleep` did the same for its last 20 ms everywhere. The sleeping thread stayed runnable: it was switched to on every tick, and with MWC core 0's idle thread could never wait for an interrupt (P19, P20) while any core-0 thread slept. The loop also ended up to a centisecond early: `usleep (20000)` lasted 19.94 ms and `sleep (1)` 999 ms.

**Change.**
- `core0_sleep_until` puts the thread on a private condition that nothing signals, as `STATE_COND_TIMED_WAIT`, and blocks. The switcher times it out (and takes it off the list), as for `pthread_cond_timedwait`.
- With MWC the deadline is to the microsecond (`mwc_deadline`, from the new `__ul_mwc_ticks_after_ns`), and `condtimeout` is a backstop after it. Without MWC it is the last tick at or before the target, and each wait is at most 2 cs: when no other thread can run, the switcher waits in its own loop, where Escape and signals are held back, so the thread comes back regularly to take them (review). What is left (under a centisecond) is waited out as before.
- Not used before threads start, with switching held, on an aux thread (MWC_FutexWait there, P17), in a signal handler, or by a thread that isn't running (a handler taken just as the thread joined the list mustn't join it twice: review). Single-tasking sleeps of 20 ms or more still use the alarm, with EINTR and `rem` as before.

**Verification.** `perftest sleep` in a TaskWindow, a thread parked in `pthread_cond_wait`, from the main thread and from a second core-0 thread, Pi 4 with MWC 1.16: `usleep (1500)`, `usleep (20000)`, `nanosleep` of 15 and 35 ms and `sleep (1)` all last at least what was asked and at most 30 ms (60 ms for `sleep (1)`) more; 5.0.3.14 fails two (early wakes). **Still to check on the ARMX6:** whether a wait handed to `MWC_Core0Wait` can overrun when every core is in WFI.

### P138. `getenv` of a RISC OS variable with one OS_ReadVarVal (`unix/ul_getenv.c`) - commit `b9c22eb`

**Problem.** `__getenv_from_os` asked for a value's length, then read it: two SWIs, and on an MWC worker two round trips to core 0. The 19 Dec Pi regression run had 137,762 forwarded OS_ReadVarVal calls, waiting 11.5 s.

**Change.** A value (not an enumeration) is first read straight into a 256-byte buffer, with macros and numbers expanded as before (reason 3). If it fits, that buffer is returned (not trimmed with `realloc`, which made core 0 slower). Not found and other errors are handled as before (errno only for errors with r2 non-zero). A value that doesn't fit (error &1E4) takes the old two-call way.

**Verification.** `perftest getenv`: short, 254- and 255-byte, 300-byte, number, macro and missing variables, on core 0 and on an MWC-asked thread, give the same results as 5.0.3.14. 2,000 reads of a short value, Pi 4: core 0 3.1-3.2 ms before, 1.4 ms after; worker 16-26 ms before, 8.2-10.5 ms after; forwarded OS_ReadVarVal calls halved.

### P139. A recursive mutex is relocked and unlocked without the hold (`pthread/mutex.c`) - commit `503051a`

**Problem.** P74 took a free mutex, and gave one up held once, with an atomic and nothing held. Relocking a recursive mutex the thread already held, and unlocking it while held more than once, still went through `lock.c` with switching held off: with MWC that is the program-wide lock. GLib's `GRecMutex`, Mesa and C++'s `std::recursive_mutex` do this often.

**Change.** The owner of a `PTHREAD_MUTEX_RECURSIVE` mutex adds one to the count (below UINT_MAX), or takes one off (above 1), with nothing held. Only the owner changes the count, and nobody else changes the owner while it holds the mutex, so this is what `lock.c` does under the hold. At UINT_MAX, and for a count of 1, the old paths are used. The old unlock with a count above 1 yielded if threads were waiting, though they could not get the mutex yet; that yield has gone.

**Verification.** `perftest mutex`, Pi 4 with MWC 1.16: 1,000 deep, then another thread's trylock is EBUSY until the 1,000th unlock; another thread's unlock while held twice is EPERM; four threads (two MWC-asked) taking it 3 deep 20,000 times each count to 80,000. 100,000 relock-and-unlock pairs on core 0: 22.9 ms before, 2.9 ms after. The four threads: 504 ms before, 28 ms after.

**Review (P136-P139).** Two separate reviews (one of concurrency and the switcher, one of behaviour against the old code) found no bugs. Their points taken: P137's 2 cs slices without MWC, the signal-handler guard, and reading the taskhandle once; P136's 1, 1 for bounds that can't be had; P139's atomic read in the unlock.

### P140. dtoa and strtod are thread-safe (`gdtoa/misc.c`, `gdtoa/gdtoaimp.h`) - commit `a5d921e`

**Problem (performance audit, 20 Dec).** UnixLib built gdtoa without MULTIPLE_THREADS. Its Bigints came from a static free list and a 2304-byte static pool shared by every thread, with no lock, and each `__dtoa` call freed the previous call's result (one static `dtoa_result`). printf's conversions were covered by UnixLib's lock; `strtod`, `atof` and `strtold` took none. So two threads converting at once could be handed the same Bigint: on core 0 under preemption, or on two cores with MWC. On the Pi 4 the 5.0.3.14-rc1 build of `perftest numeric` (printf and strtod round trips on four threads, two of them on other cores) printed nothing at all.

**Change.**
- Balloc and Bfree are plain malloc and free; the threads' malloc caches keep this quick. Out of memory aborts, as the original did for big Bigints.
- Built as for threads (MULTIPLE_THREADS): no static `dtoa_result`. Every caller frees its own result (printf, `g__fmt`). `__freedtoa` is declared in `stdlib.h` beside `__dtoa`.
- The powers-of-5 table is built once under UnixLib's hold, published with a release store and read with an acquire load.

**Verification.** `perftest numeric`: 4 threads × 20,000 `%.17g`/strtod round trips, all exact (Pi 4: 390 ms). A host build under TSan and ASan (review) is clean.

### P141. `qsort_r` without memory falls back to a heap sort (`stdlib/msort.c`, `include/stdlib.h`) - commit `a5d921e`
- **Problem.** When malloc failed, `qsort_r` wrote through NULL, because glibc's `_quicksort` fallback was under `#if 0`. `n * s` wasn't checked for overflow. `qsort_r` was also declared nowhere.
- **Change.** An in-place heap sort when the temporary array can't be had or its size overflows. errno is kept across the malloc. `qsort_r` is declared under `_GNU_SOURCE`, as in glibc.

### P142. `aligned_alloc`, and `memalign` through the thread cache (`stdlib/alloc.c`, `include/stdlib.h`) - commits `a5d921e`, `a595a0c`
- **`aligned_alloc`.** It was declared only for the SharedCLibrary build and defined nowhere. It's now defined as a weak alias (review: a program with its own shim still links), with EINVAL for an alignment that isn't a power of 2.
- **`memalign`/`posix_memalign`.** An alignment malloc gives anyway (8 or less) goes through `__malloc`, so it uses the thread's cache instead of taking the lock every time.

### P143. `poll` as POSIX has it (`unix/poll.c`) - commit `a5d921e`
- **The faults it had:**
  - revents was left as it was when nothing was ready.
  - An fd ready to read and to write counted twice.
  - One bad fd made the whole call fail.
  - An fd of FD_SETSIZE or more wrote past the stack `fd_set`s.
  - A negative timeout other than −1 became a negative time.
- **Now:**
  - revents is set for every entry, with only the events that entry asked for (review: two entries may share an fd).
  - The count is by entry.
  - POLLNVAL is reported for a bad fd, and the call doesn't wait.
  - Any negative timeout waits for ever.
- **Not yet:** POLLHUP and POLLERR are still not reported.

### P144–P151. Fewer filing-system SWIs (`unix/dev.c`, `common/*.c`, `unix/dirent.c`, `unix/tty.c`, `unix/access.c`) - commits `a4b17b7`, `10de293`, `f8f2dd0`
- **P144.** The suffix directory is made only with O_CREAT. Opening a missing `foo.c` O_RDWR made an empty `c` directory and then failed with ENOENT.
- **P145.** `open` and `stat` use the symlink check's OS_File 23 result instead of a second OS_File 17.
  - The Pi 4 showed that OS_File 23's r2 isn't the load address of a typed file: &5D where OS_File 17 gives &FFFFFB5D. With `,xyz` types on, `stat ("r,ffb")` failed until this was handled.
  - The load address is now made from r6 and the low byte of r2.
  - The cached result is used only for typed files. For untyped files, directories and applications, the second call is made as before.
- **P146.** stat's second, suffix-swapped attempt is made only for a leaf with a dot. `access` skips the inode number (an internal `__fsstat_ino`; review: not a global flag).
- **P147.** MimeMap_Translate is called only where the type is used: `open` with O_CREAT, but not `__object_exists_ux`, `__object_set_attrs` or `__get_file_ino` (once per readdir entry).
- **P148.** The readdir buffer is 8 KB (was 1 KB): one OS_GBPB 10 per ~250 entries, not ~32.
- **P149.** OS_Args 7 writes straight into a 1 KB buffer first, accepted only with its terminator in it (review). That's one SWI instead of two for `fstat`, `opendir` and so on.
- **P150.** A run of ordinary characters to the console goes out with one OS_WriteN, not one OS_WriteC per character. The cursor column is still kept per character.
- **P151.** `pread` on a read-only handle is one OS_GBPB 3 (was GetExtent as well).
  - O_RDONLY|O_TRUNC opens with OPENOUT, so it isn't treated as read-only here or in `read` (P122). A read past its end there used to extend the file (review).
- **Verification.** New `rc2iotest` (from the review), run in a fresh directory on the Pi 4, all ok. It covers:
  - `poll` (counts, POLLNVAL, duplicate fds, timeouts);
  - opens with and without O_CREAT;
  - symlinks (stat, lstat, ELOOP, dangling links, EISDIR, EACCES, EEXIST);
  - stat with suffix swapping and `,xyz`; stat against lstat for typed and untyped files;
  - `access`;
  - `,xyz` and MimeMap types;
  - readdir of 700 entries with telldir/seekdir;
  - `fstat` inode against `stat`;
  - `pread` (EOF, 64-bit offsets, the remembered position, O_RDONLY|O_TRUNC).

### P152. Malloc's large blocks aren't zeroed (`sys/mman-pmp.c`, `stdlib/alloc.c`) - commit `a595a0c`
- **Problem.** A malloc of 64 KB or more comes from the own mmap area (P54). That area zeroed every page, even pages cached from this program's own freed blocks, while malloc's lock was held (with MWC, the program-wide lock). calloc then zeroed it all again. On the ARMX6 that's about 4 ms a megabyte.
- **Change.**
  - `pmp_commit` takes a `zero` flag. The new internal `__pmp_mmap_nozero` serves malloc (`ul_map_nozero`).
  - calloc zeroes what it returns, once (`MMAP_CLEARS` is 0).
  - mremap's move path zeroes only the tail it doesn't copy over.
  - Public `mmap`, `mprotect`, in-place `mremap`, file maps (P57) and P100 stacks still zero.
- **Verification.** `perftest alloc`, Pi 4:
  - 200 × malloc(1 MB)+free went from 67.0 to 2.4 ms;
  - 200 × calloc(1 MB)+check+free went from 91.1 to 61.8 ms, always zero;
  - realloc from 100 KB to 3 MB keeps the contents.

### P153. Semaphores: no lock to take one, no yield when nobody was woken (`pthread/sem.c`) - commit `e5b4764`
- **Change.** `sem_trywait` and `sem_timedwait`'s first try use the compare-and-swap alone, without UnixLib's hold. `sem_post` yields only when it woke a thread.
- **Pi 4.** 100,000 posts with nobody waiting went from 164.8 to 4.4 ms; ping-pongs are unchanged.

### P154. `__ieee754_sqrt`/`sqrtf` use VFP's `vsqrt` (`libm-dbl64/e_sqrt.c`, `libm-flt32/e_sqrtf.c`) - commit `e5b4764`
- **Why.** libm's own callers (`hypot`, `acosh`, `pow`, the Bessel functions) called the software routines. `vsqrt` is correctly rounded and follows the rounding mode.
- **How.** Inline assembler, not `__builtin_sqrt`, which may call `sqrt` for errno. Soft-float builds keep the C code.

### P155. LockStats shows spins, hold times and core 0's waits (`pthread/mwcrun.c`) - commit `e5b4764`
- **What it adds.** `UnixLib$LockStats` now reports:
  - for each caller and in total, the yields spun before taking the lock, and the time it was held (counter ticks to the release, or to a let-go for a SWI);
  - core 0's takings that had to wait.
- **Cost.** It reads the counter twice for each outermost taking on a worker. On the ARMX6 those reads are emulated, so hold times there are mostly measurement.
- **First use, Pi 4, `perftest numeric`:** one caller (printf's `PTHREAD_UNSAFE`) took the lock 39,985 times. It slept 29,974 times, spun 59 million yields and held it 172 ms in all. That is the next item: string printf without the lock (the audit's A4).

### P156. A thread on another core doesn't sleep owning the big lock (`pthread/mwcrun.c`) - commit `c3ba4c2`

**Problem.** GTK, 20 Dec, Pi 4, 5.0.3.14:
- L3afpad was started with `UnixLib$MWC 1`. A GLib thread on a worker sat in MWC's state 2 (futex wait) while owning UnixLib's big lock.
- Core 0's main thread spun for the lock in `bkl_lock_core0` for good, and the desktop stopped.

An audit of every hold found no leak in the source. On core 0 the same wait with the hold taken is the fatal "pthread_yield called with context switching disabled", but on a worker nothing checked. It found one real way in (P157), and an inner leak that core 0 would hide can't be ruled out.

**Change.**
- `__pthread_block` (condition, mutex, semaphore and join waits) and an aux thread's join of an aux thread let go of the lock whole while the thread sleeps. They take it back at the same depth afterwards.
  - The PTHREAD_UNSAFE return address, one global used only by the lock's owner, is kept as `__pthread_held_wait` keeps it (review).
- `__ul_mwc_sleep_ns` (usleep, nanosleep, select's sleep) lets go only at a depth of 1. A plain sleep ends by itself, and with a deeper hold another thread could run into a half-changed section (review).
- Each such sleep is counted, with its caller:
  - `UnixLib$LockStats` adds "slept holding it N (last from &pc)";
  - core 0's report of a long wait for the lock (`report_owner`) now also prints core 0's semaphore and that count.

**Verification.** New `perftest held` (Pi 4, MWC 1.16): a thread on a worker takes the hold, then usleeps or waits on a condition, while core 0 needs the lock.
- **5.0.3.15-rc2:** core 0 spun 64.5 million times waiting, and the condition wait timed out (core 0's signal couldn't get in).
- **rc3:** 65 spins, the signal arrives, and the depth is back to 1 afterwards. LockStats shows "slept holding it 2".
- **Regression:** RB (the MWC set) and RA give the same results as 5.0.3.14.

### P157. getenv's thread key made under the hold, not with `pthread_once` (`unix/ul_getenv.c`) - commit `daf932e`

**Problem.** Some callers run `getenv` with the hold already taken:
- `__pwddefault`, which `getpwuid` and `getpwnam` reach (GLib's user lookups);
- the own mmap area's set-up;
- mmap's logging;
- `riscosify`'s first call.

`getenv` of a `$` variable then made its thread-specific key with `pthread_once`, which can wait on a mutex or a condition. On a worker, that wait slept owning the big lock, so the thread making the key never finished. That is one way into GTK's hang (found by the review of every hold).

**Change.** The key is made under the hold (which nests), checked twice with acquire and release, and never waits. If making it called `getenv` again (malloc's logging), the inner call's key is kept and the outer one's is deleted.

### P158. `UnixLib$MallocZero 1` zeroes malloc's large blocks again (`stdlib/alloc.c`) - commit `3c551fd`

**Why.** Strada, 21 Dec: its network task crashed once, at start-up on the ARMX6, in fontconfig's `FcStrSetMember`, reading a pointer that held leftover data. Strada asked for a way to tell whether code that wrongly relied on P152's large blocks being zeroed was to blame.

**Change.** With `UnixLib$MallocZero` set to 1 when the program starts, blocks from the own mmap area are zeroed again, as before P152. The variable is read once, at the first such block. Without it nothing changes.

**Pi 4 (`perftest mzero`, `perftest alloc`):**

| | A reused 1 MB block | 200 × malloc(1 MB) + free | 200 × calloc(1 MB) + free |
|---|---|---|---|
| Variable unset | not zeroed | 2.4 ms | 55 ms |
| Variable set to 1 | zeroed | 67 ms | 92 ms (as rc1) |

### P159. `UnixLib$MallocCheck 1`: checked frees and filled blocks (`stdlib/alloc.c`) - commit `b3cc592`

**Why.** GTK, replying about Strada's fontconfig crash (21 Dec): the FcStrSet that was read had been made microseconds earlier, so the likeliest cause is heap corruption or a block given out twice. GTK asked for a heap check in UnixLib that would catch the overwrite nearer its cause.

**What it does.** With `UnixLib$MallocCheck` set to 1 when the program starts:
- The threads' malloc caches and dlmalloc's fastbins are off, so every free goes through the checks.
- Each free checks the block's header: aligned, with a sane size, marked in use by the next chunk, and not the heap's free top.
  - A bad pointer, a block freed twice, or a header written over is reported on stderr, with the block, its size word, the caller and the reason.
  - Then it aborts, so UnixLib's signal report gives the backtrace.
- New memory is filled with &AA and freed memory with &55. A read of memory never written, or after a free, then gives the same wrong values every time. calloc still zeroes.
- It is slow, and meant for testing only. It is read once, at the first malloc or free.

**Verification.** New `mchktest`, Pi 4, MWC 1.16:
- `ok`: 4 threads (two on other cores) × 20,000 malloc/realloc/free with the check on. PASS, with no false report. New blocks read &AA; calloc's read &00.
- `double` and `double2`: reported as "freed already (it is the heap's free top now), or its header written over", then abort (rc 198).
  - The first version missed these, because a block in a fastbin still looks in use. That's why fastbins are off with the check.
- `wild` (a pointer 16 bytes into a block): reported as "size isn't sane", then abort.
- `perftest alloc` and `numeric` with the check on: PASS.
- RA and RB: the same as 5.0.3.14.

### P160. Malloc's large blocks are zeroed again by default (`stdlib/alloc.c`) - commit `e5e857d`

**Why.** P152 stopped zeroing malloc's blocks of 64 KB and over. That's allowed by C, but ported software often relies on new memory being zero without asking for it, and Strada's crashes this week made that a live question. The owner decided zeroed is the safer default.

**Change.**
- Blocks from the own mmap area are zeroed again, as before P152.
- `*Set UnixLib$MallocZero 0` before the program starts gives P152's unzeroed blocks. P158's `UnixLib$MallocZero 1` now just says the default.
- The rest of P152 stays:
  - mmap's pages are zeroed in one place;
  - mremap's move path zeroes only the tail it doesn't copy over;
  - calloc zeroes what it returns.

**Cost.** Large mallocs are as fast as before P152, not as fast as with it. On the Pi 4, 200 × malloc(1 MB)+free takes 65.3 ms (rc5: 2.4 ms). calloc zeroes twice again: 200 × calloc(1 MB) takes 93.8 ms (rc5: 61.8 ms).

**Verification.** Pi 4, MWC 1.16:
- `perftest mzero` with the variable unset: a reused 1 MB block came back zeroed. With `UnixLib$MallocZero 0`: not zeroed.
- `perftest alloc` and `mchktest ok`: PASS.
- RA: the same as before.
- RB: the same as before apart from TickerSolo.
  - TickerSolo failed once in RB, and in 2 or 3 runs out of 10 when repeated, both with P160 and with `UnixLib$MallocZero 0` (rc5's behaviour).
  - It is a timing flake in the P132 test, not caused by this change.

### P161. A tick skipped while the hold is taken switches threads when it's let go of (`pthread/ticker.c`, `pthread/_ints.s`, `pthread/mwcrun.c`, `pthread/context.c`) - commit `35160b6`

**Seen.** `mwcruntest tickersolo` (P132) failed in 2 or 3 runs out of 10 on the Pi 4, with and without `UnixLib$TickerSolo`. A second core-0 thread got no turn for most of a second, or main got none back.

**Cause.**
- The ticker handler doesn't ask for a callback while the work semaphore is set (the hold). Nothing asked for one again when the hold was let go of.
- So a core-0 thread that spends most of its time in held code was switched out only by the ticks that happened to land outside the hold.
  - Core 0's `clock_gettime` (CLOCK_MONOTONIC) is one: its HAL path takes the hold around two SWIs. The same goes for heavy malloc or stdio users.
- New `mwcruntest cbgap` measured it: a thread reading CLOCK_MONOTONIC in a loop got 20 to 50 callbacks for 200 ticks, with stretches of up to 1.4 s with none.
  - With no clock call in the loop, it got 200 for 200.
  - The counter read alone, or OS_ReadMonotonicTime alone, also got 200.
- This is old behaviour (GCCSDK's switcher did the same), not something MWC brought.

**Change.**
- The context switcher notes the ticker's `ticks` count as it switches (`__ul_hold_ticks`).
- When the outermost hold is let go of on core 0, the release compares `ticks` with that note:
  - in `__pthread_enable_ints`'s fast path (a few instructions) and in `__pthread_unprotect_unsafe`, when no callback was missed;
  - and in the MWC slow paths (`__ul_bkl_enable_slow`, `__ul_bkl_unprotect_slow`).
- If it has moved, `__ul_hold_released` calls `pthread_yield`, as the tick would have switched. It only switches when all of these hold:
  - in user mode with IRQs on;
  - the ticker is running;
  - the program isn't in `Wimp_Poll`;
  - not inside a switch.
- The cost is at most one early switch for each tick.
- The ticker routines, and so the PThreadTicker module, are unchanged.
- **First tried and dropped:** `OS_SetCallBack` from the release. On the ARMX6 that callback came at a later SWI's return, often inside the next hold, and was skipped again: TickerSolo then failed 5 times in 12 there.
- **For tests:** `__pthread_ticker_debug` gives the ticker's counters: switches, callbacks entered, returned from at once and skipped, and the release switches. `__h_cback` and the switcher's skip count into it.

**Verification.**
- **`cbgap`, Pi 4 and ARMX6** (MWC 1.16 and 1.17), with 0 or 2 aux threads: 200 ticks with a CLOCK_MONOTONIC loop now give a switch at every one, never 2 or more ticks without one. Before, stretches of up to 1.4 s had none.
- **`tickersolo`:** before, 2–3 failures in 10 on the Pi. Now 33 of 33 on the Pi (32 on their own and one in RB) and 12 of 12 on the ARMX6.
- **TickerTest on its own, 10 s, against rc6, two pairs:**

  | | Polls | Threads counted |
  |---|---|---|
  | rc6 | 546k, 539k | ~0.75 G each |
  | P161 | 534k, 548k | ~0.77 G each |

  So there's no throughput cost.
- **RA and RB:** the same as before.

### P162. Thread priorities on the worker cores, single-core safe (`pthread/schedparam.c`, `sched/sched_prio.c`, `pthread/mwcrun.c`, `pthread/create.c`) - commit `6f6934f`

**Why.** MWC 1.17 (interface level 16, 21 Dec) adds `MWC_SetPriority`:
- priorities run -16..15, with 0 normal;
- a worker core runs the highest-priority ready thread, and one passed over 16 times runs once, so none starves;
- there's no inheritance.

Multicore asked UnixLib to map POSIX's calls onto it. The owner's condition: it must be single-core safe.

**Change.** Only when the program uses MWC (its first thread on a worker core has been made), MWC is level 16 or later and it has a worker core:
- `sched_get_priority_min/max (SCHED_OTHER)` give -16 and 15.
- **`pthread_setschedparam`:**
  - **A thread on a worker core:** set in MWC (`MWC_SetPriority` with its handle; r0 = 0 only for a thread setting itself). The value is also recorded. ESRCH if MWC no longer has the thread.
  - **A thread on core 0:** recorded, with **no effect**. UnixLib's switcher stays round robin, so a busy high-priority thread can't stop the Wimp_Poll loop on a single core.
- **`pthread_getschedparam`:** a worker thread's priority is read from MWC (r1 = &80000000), so a change made in !Cores shows.
- **`pthread_create`:**
  - A non-zero priority in the attribute is used, and set in MWC straight after `MWC_ThreadCreate`, with the handle (the thread may already have ended).
  - Otherwise the creator's recorded priority is inherited.
  - `pthread_attr_t` has no room for the inherit-scheduling choice (its layout is public), so a non-zero priority counts as `PTHREAD_EXPLICIT_SCHED`.
- **Otherwise everything is as before:** no MWC, no worker core, an older MWC, or a program that runs on one core. The range is 0..0, only 0 is accepted, and nothing here makes an MWC call or looks for MWC (mwctest's "looked for only when asked").
- **No priority inheritance in MWC:** a high worker thread waiting on a mutex that a low one holds waits for the low one's turns, at worst about one in 17 while higher ones are busy. It's a slowdown, not a hang, because mutexes sleep.
- `nice` and `setpriority` are unchanged.

**Verification.** New `mwcruntest prio`, run twice on each machine, with MWC 1.17 (level 16):
- before the first worker thread: range 0..0, and 1 refused;
- after it: range -16..15;
- core 0 accepts 5 and reads it back; 16 and -17 refused;
- a worker thread set to -3 reads back -3 through MWC; an attribute of 4 gives 4; an inherited 2 gives 2;
- **core 0 stays round robin:** main at 15 against a core-0 thread at -16 got 95M/133M and 141M/89M loops in 1 s (Pi), and 110M/75M and 72M/113M (ARMX6). Roughly equal, as before.
- **4 busy worker threads at 0 and 4 at -1 on 3 workers:** 83–85% / 15–17% on the Pi and 83% / 17% on the ARMX6 (Multicore's own figure is 86/14).

**First version (not released):**
- It looked for MWC when asked for the range, and at every `pthread_create`.
- mwctest ("MWC looked for only when asked") and `schedtest` (range 0..0 for a program on one core) failed in RB and RA.
- It now only counts once the program uses MWC, which is also the single-core-safe answer.

**Regression:** RA and RB on the Pi are the same as before.

### P163. SCHED_FIFO/SCHED_RR and nice fold into MWC's priority bands (`pthread/schedparam.c`, `sched/sched_prio.c`, `resource/setprior.c`) - commit `7ca6ad8`

**Why.** Multicore's 21 Dec handoff to Strada (copied to UnixLib) maps WebKit's thread priorities onto MWC 1.17's levels in wide bands, because MWC's priority is strict. It asked UnixLib for the generic part, so that every Linux port gets it.

**Change.** Only with MWC priorities in use (P162's conditions: the program has a worker-core thread and MWC is level 16):
- **`SCHED_FIFO` / `SCHED_RR`:**
  - `sched_get_priority_min/max` give 1..99.
  - `pthread_setschedparam` accepts 1..99 instead of ENOTSUP: 1..49 becomes MWC +4, 50..99 becomes +8. The thread stays an ordinary MWC thread.
  - `pthread_getschedparam` gives back the policy and value asked for.
  - On core 0 the request is recorded, with no effect. 0 or 100 gives EINVAL.
- **An attribute priority above 15** (it can only be a real-time value, since the attribute has no room for the policy) folds the same way. So does a thread inheriting from a real-time creator.
- **`setpriority (PRIO_PROCESS, 0, n)` and `nice` on a worker-core thread** also set that thread's MWC level from the nice value, as Linux applies them per thread:

  | Nice value | MWC level |
  |---|---|
  | -20 | +8 |
  | -19..-10 | +4 |
  | -9..-1 | +2 |
  | 0 | 0 |
  | 1..10 | -4 |
  | 11..19 | -8 |

  The process value is kept as before. A negative value is still refused (EACCES) as before, so in practice only the lower bands are reachable.
- **Otherwise nothing changes:** SCHED_FIFO/RR give ENOTSUP with the range 0..0, and nice makes no SWI.

**Verification.** `mwcruntest prio`, twice on the Pi 4 and twice on the ARMX6 (MWC 1.17):
- before a worker thread: SCHED_FIFO gives ENOTSUP and the range is 0..0;
- after: the range is 1..99;
- a worker thread at FIFO 60 reads back FIFO 60 with MWC level 8; at RR 20 it's level 4; 0 and 100 are refused;
- core 0 at FIFO 10 is recorded;
- an attribute of 60 gives level 8;
- nice on a worker: 5 gives -4, 15 gives -8, -10 is refused, 0 gives 0;
- the split test: Pi 80/20, ARMX6 86/14.

**Regression:** RA and RB on the Pi are the same as before. Schedtest (one core) still sees ENOTSUP for SCHED_RR.

### P164. `lrint (0.5)` gave 2 (`libm-dbl64/s_lrint.c`, `s_llrint.c`, `libm-flt32/s_lrintf.c`, `s_llrintf.c`) - commit `178de93`

**Problem.** From Strada (22 Dec): `lrint`, `llrint` and their float versions gave 2 or -2 for 0.5 and -0.5 (and, in rounding modes other than to nearest, for anything from 0.5 to 1 that rounds to 0). The value is rounded, then its exponent is read again: 0's exponent makes the shift 1043 (150 for floats), which C leaves undefined and ARM takes modulo 256. JavaScript's `Uint8ClampedArray` stored 0.5 as 2.

**Change.** A negative exponent after rounding gives 0, as in glibc.

### P165. `vasprintf` crashed on a 64-bit argument before a `%s` (`stdio/vasprintf.c`) - commit `07d9d3d`

**Problem.** From riscos-mesa (22 Dec; MesaPanTest-5 on an RK3399). `vasprintf` (so `asprintf`) was libiberty's: it walked the format itself to guess the length, taking every integer as an int. After `%lld` or `%llx` the next `%s` was read from the wrong word, and `strlen` crashed. The conversions it didn't know (`%a`, `%F`, `%zu`, `%jd`, `%td`) put it out of step too.

**Change.** `vsnprintf` gives the length, into a 256-byte buffer that is copied if the string fits (one formatting), otherwise again into the block. On failure `*result` is NULL. The block is now exactly the string's size; it used to be larger.

### P166. `rint` and `nearbyint` wrong in one binade (`libm-dbl64/s_rint.c`, `s_nearbyint.c`, `libm-flt32/s_rintf.c`, `s_nearbyintf.c`) - commit `b4ced1b`

**Problem.** Found by P164's test on the ARMX6: `rint (262144.75)` gave 262144. fdlibm folds a value's low bits into one before adding 2^52, against double rounding in wider registers. For |x| from 2^18 to 2^19 (floats: 2^21 to 2^22) that bit was shifted out, so a fraction of .75 became .5 and could round the wrong way.

**Change.** The value is added as it is. VFP has no wider registers, so the sum is rounded once and is right in every rounding mode. glibc dropped the folding too. The code is shorter.

**Verification of P164-P166.** New `cvttest`: 200,000 pseudo-random values, halves and powers of two against rounding done with integers, and 21 `asprintf` formats against `snprintf`.
- Host (`tests/host/cvt`, in `make check`): the old `lrint` family and `vasprintf` fail or crash; the new code passes.
- Pi 4 and ARMX6 (MWC 1.18): 201,233 checks, 0 wrong. Before P166 the ARMX6 had 738 wrong.
- `mwcruntest prio` passes with MWC 1.18 on both. RA and RB on the Pi: the same as before.

### P167. The shared library exports `__dtoa_result_D2A` again (`gdtoa/dmisc.c`, `vscript`, `Makefile.am`) - commit `9c12ee8`

**Problem.** The first shared build since 5.0.3.14 failed `tools/check-shared-abi.sh`: P140 (rc2) had removed `__dtoa_result_D2A`, which GCCSDK's `libunixlib.so.5` exports. A program linked with that library could name it.

**Change.** The variable is back in the shared library only (`PIC`); nothing uses it. This cycle's internal symbols (`__ul_hold_*`, `__ul_sched_*` and four others) are hidden in `vscript`. libtool `-version-info` is 23:0:18, for `aligned_alloc`; the library is still `libunixlib.so.5`.

**Verification.** The ABI check passes (1933 of GCCSDK's symbols, 169 more), with no text relocations. The static library's code and data are identical to rc10's. The shared library hasn't been run on RISC OS.

### P168. Resuming after a fault handler could lose the thread's registers (`signal/post.c`, `signal/_signal.s`, `pthread/ticker.c`, `sys/_jmp.s`) - commit `b32e7af`

**Problem.** From OpenJDK (22 Dec): with 5.0.3.15, Java's repeated null checks and stack overflows crashed at a pc of 0x30 or 0x26. When a handler moves the pc, `post_signal` let go of the switcher's hold and then loaded the registers from its context. That context is on the signal handler stack, which the thread switcher uses from the top. P161 (5.0.3.15-rc7) switches threads at a release if a tick has passed, so any handler that lasted over a tick lost its context. Before P161 only a callback in those few instructions could do it.

**Change.** `__signal_resume` (`_signal.s`) lets go of the hold and loads the registers in SVC mode with IRQs off, as the normal return from a fault does. A release never switches while a signal handler is running. `siglongjmp` out of a handler, with MWC in use, leaves the signal handler stack before it lets go of the hold.

### P169. A thread that names itself at its start is named in MWC too (`pthread/mwcrun.c`) - commit `cd90835`

From Strada and Octave (gap 33). A thread on another core can call `pthread_setname_np` before its creator has stored its MWC handle, and the name was then not passed on. It now uses handle 0, the calling thread.

### P170. Two threads' faults could be mixed up (`signal/_signal.s`, `signal/post.c`, `pthread/ticker.c`) - commit `b32e7af`

**Problem.** Found with P168's test; 5.0.3.14 has it too. RISC OS runs a waiting callback as it enters the error handler, before UnixLib can hold thread switching off. A tick during RISC OS's abort handling always waits until then. If the next thread faulted too, it replaced RISC OS's one register dump, and the first thread carried on with the other's registers, on its stack.

**Change.**
- `__h_cback` doesn't switch threads in the error handler's first instructions. `__signal_resume` makes the switch as the thread carries on, so a thread that faults all the time still lets others run.
- P161 marked a tick as answered even when it refused to switch. It now does so only when it switches.
- For faults that come through UnixLib's own abort handlers, `post_signal` reads the registers from the handler's stack copy. A callback could write the shared block again first.

### P171. Two smaller gaps of the same kind (`signal/post.c`, `pthread/lock.c`) - commits `b32e7af`, `a9d5f53`

From a review of every release of the hold; 5.0.3.14 has both.
- A worker thread's fault was noted in shared variables before the hold was taken.
- `__pthread_lock_unlock` read the lock after letting go of it, when another thread could already have freed it.

**Verification of P168-P171.** New `mwcruntest faultone`, `faultthreads` and `faultthreadsmwc` (`FaultThr`).

| ARMX6, MWC 1.18 | 5.0.3.14 | 5.0.3.15 | This version |
|---|---|---|---|
| `faultone`: one thread faults, another runs | pass | crash | pass |
| `faultthreads`: two threads fault | crash | crash | pass |
| `faultthreadsmwc`: and one on another core | not run | not run | pass |

`faultresume`, `faultnest`, `workerfault`, `tickersolo` and `regcheck` pass too.

### P172. Each program has its own exception register block (`sys/_syslib.s`) - commit `d85bfc5`

**Problem.** From Strada (22 Dec, riscos-unixlib-web W70); every earlier version has it. UnixLib left environment handler 13 at 0, so RISC OS wrote a fault's registers to its own block, which every task shares. If another task faulted before `__ul_exception_from_error` read the block, the program got that task's registers. A program that carries on after faults then crashed or ran at the wrong address, and a crash report could show another program's registers.

**Change.** Strada's: the `handlers` table names a 17-word block in the program's data. `__env_riscos` puts the caller's back at exit, as for the other handlers.

**Verification (Pi 4, MWC 1.18).** Two programs at once in task windows, three fault tests each:

| Version | Passed |
|---|---|
| 5.0.3.16 | 2 of 6 (crashes, or the other program's addresses) |
| This version | 6 of 6 |

New test `FaultPair`.

### P173. RISC OS on Linux: IRQs off while the signal handler stack is set up (`signal/_signal.s`) - commit `0632f9a`

**Problem.** From Strada's report of a rare fault inside ShareFS on RISC OS on Linux, with the SVC sp in the program's memory. There, `pv_setup_stack` uses the signal handler stack in SVC mode for a moment, and IRQs were on when `__h_error` and `__raise` called it. Module code run by an interrupt would then use that stack, and ShareFS finds its workspace from the SVC sp.

**Change.** IRQs are off from there until USR mode, on RISC OS on Linux only.

**Not confirmed:** the fault is too rare to show that this cures it, and at least one other stray fault is still seen there under emulation, in 5.0.3.16 as well.

### P174. Core 0 could wait for the big lock for ever (`pthread/mwcrun.c`) - commits `d3d5682`, `4f14b29`, `6d2b27f`

**Problem.** From Multicore (23 Dec). A thread on another core that calls `pread` again and again kept core 0 from UnixLib's big lock for as long as it read: 157 s on a Pi 4, with the desktop stopped. There were two causes:
- **The worker always won.** It asks for each SWI with the lock held, and core 0 runs that SWI in a callback from its own wait. By the time core 0 was back, the worker had let go of the lock and taken it again.
- **Core 0 waited through MWC's pauses.** MWC serves SWIs for about 4 ms in each 10 and then pauses, to leave core 0 to the program. The lock's owner could be waiting in such a pause.

**Change.**
- Core 0 notes that it wants the lock when its first try fails. A worker about to take the lock afresh leaves it free until core 0 has had it, for 2 ms at most, and then not again until core 0 asks again. So a program that was paged out while it waited can't hold its workers up.
- With MWC 1.19 or later, core 0 calls `MWC_Core0Wait` while it waits, with a word that never matches, so it returns at once. It tells MWC not to pause. MWC 1.18 ends a pause only at the next tick, and core 0 then waited longer (32 ms a call on the Pi 4, against 15), so it isn't used there. Multicore ran rc2 with a 1.19 test build on the Pi 4 and the ARMX6: `lockfair` passes (longest 36 ms and 18 ms), and `pread` is faster than with 5.0.3.16.

New test: `mwcruntest lockfair`. (`LockFair`).

**Verification (Pi 4, MWC 1.18).** Multicore's `iofair.c`: a worker calls `pread` while core 0 polls, 2.5 s a line. P175 is in the second column too.

| Read size | Core 0's longest wait, 5.0.3.17-rc1 | This version |
|---|---|---|
| 4 KB | 2,870 ms | 37 ms |
| 16 KB | 1,815 ms | 45 ms |
| 64 KB | up to 1,696 ms (Multicore's runs) | 27 ms |

`lockfair`: core 0's average wait for a call fell from 158-323 ms to about 15 ms, and its longest from 1,389 ms to 49 ms. The worker reads more slowly in `iofair` (single runs, rc1 to rc2): 4 KB 4.75 to 4.73 MB/s, 16 KB 10.45 to 7.59, 64 KB 17.52 to 12.51. RB gives the same results as before. On the ARMX6, which never showed the stall, `lockfair`, `regcheck`, `mutexes` and `mallocs0` pass.

**Not changed:** `pread` and `pwrite` still hold the big lock during the SWI, so other workers' `malloc` calls can wait for a read.

### P175. One slow moment turned core 0's fast clock off for good (`time/clk_gettime.c`) - commit `96f77b3`

**Problem.** Found with P174. Since P120 (5.0.3.14), a core-0 read near a centisecond compares MWC's counter with OS_ReadMonotonicTime, and stops using the counter for good if they differ by more than 2 ms. The two are read one after the other. If a callback ran a worker's file read in between, or another task ran, the difference was only the time that passed. After that, every clock read on core 0 took the big lock and two or three SWIs.

**Change.** When the OS's time is ahead, the counter is read again. The clocks disagree only if the time that passed can't explain the difference.

### P176. A mutex or rwlock of all zeros works (`pthread/mutex.c`, `pthread/rwlock.c`, `pthread/lock.c`) - commit `d777006`
From riscos-mesa. A `pthread_mutex_t` or `pthread_rwlock_t` in calloced or static memory that nobody initialised gave `EINVAL`, which hardly any program looks at, so it ran with no lock. POSIX doesn't allow such a lock, but with glibc it works, so programs have them without knowing. Mesa's v3d driver was one: 0 A.D. crashed with two threads on two cores.

- An all-zero lock is now made what `PTHREAD_MUTEX_INITIALIZER` or `PTHREAD_RWLOCK_INITIALIZER` gives, with the hold taken, on its first lock, trylock or destroy. This is only looked at when the type is wrong, so good locks pay nothing.
- A destroyed lock is still `EINVAL` (destroy sets `attr.type`, so it's never all zeros), and so is any other content.
- An all-zero `pthread_cond_t` already worked: it's the same as the initialiser.

New test: `mwcruntest zerolock` (`ZeroLock`), and checks in `locktest` and the host mutex test.

**Verification.** Pi 4 and ARMX6 (MWC 1.18): four cores take each of 20,000 mutexes and 20,000 rwlocks for the first time at once. rc2: 20,000 of 20,000 wrong. Now: 0, twice on each. `locktest`, `rwtest` and `oncetest` pass.

### P177. Unlocking a mutex in a signal handler could end the program (`pthread/lock.c`) - commit `4ca4a52`
From the OpenJDK port (one Java run in nine that overflowed 20 stacks at once). Signal handlers run with thread switching held off. `pthread_mutex_unlock` yields for fairness if a thread is still on the mutex's list, and in a handler that was the fatal "pthread_yield called with context switching disabled". The same went for any other caller that holds switching off. In every version so far.

- The yield is now left out while switching is held off.
- A handler that has to *wait* for a mutex another core-0 thread holds still ends the program: that thread can't run until the handler returns. The message now says so.

New test: `mwcruntest handlerlock` (`HandlerLock`); `handlerblock` shows the message.

**Verification.** Pi 4 and ARMX6: the version before ends with that message in `handlerlock`; this one passes twice on each (about 750 unlocks in the handler with a thread queued). `handlerblock` ends the program with the new message. An uncontended lock and unlock costs the same as before. `faultone`, `faultthreads`, `faultthreadsmwc` pass, and RB gives the same results as before on both. OpenJDK's own test hasn't been run with it yet.

### P178. `pthread_join` could wait for ever (`pthread/exit.c`, `pthread/join.c`) - commits `09d02fe` (David Sharp, pull request #7), `c660465`
**Found, explained and first fixed by David Sharp** (openQ4 stopped in about one level load in six; his test hung in 9 runs of 22 on a Pi 4).

`pthread_exit` looked for a joiner, let go of the hold for `__pthread_exit`, and only then marked the thread `STATE_IDLE`. A `pthread_join` in between set `joined` and blocked, and nothing woke it. It isn't only with MWC: since P161 (5.0.3.15), letting go of the hold there can itself switch threads.

- David's fix looks for a joiner again where `STATE_IDLE` is set. On top of it, the early look is gone: there is one, in the held section that ends the thread, so there's no gap. A joiner also no longer runs before the thread has finished.
- **The main thread,** when it calls `pthread_exit` with threads on other cores, waits for them and never becomes `STATE_IDLE`, so any later join of it waited for ever (Multicore asked about the join in the gap). It is now marked as ended, and `pthread_join` returns its value.
- A join of a thread that is `STATE_IDLE` now marks it detached, so its node is freed. Without that it would be lost; no loss was seen in 2,000 joins, so it is rare at most.

New tests: David's `jointest` (`JoinEnd`), and `mwcruntest joingap` and `mainjoin` (`JoinGap`), which make the join land in the gap every time. `semtest` skips its last step where there are no timers (a desktop program): it waited for ever.

**A trap for tests:** a thread on another core mustn't call `OS_Exit`: it ends whichever program core 0 is running. The first versions of these tests did, and very likely crashed RDPServer on the ARMX6. They use `_exit` now.

**Verification.** Pi 4 and ARMX6, MWC 1.18. rc3: `joingap` hangs at the first join, `mainjoin` always. Now: 200 joins in the gap and 2,000 at other moments, and all three `mainjoin` cases, pass on both; `jointest 60 4` passes twice on each, and `jointest 30 4 0` (all on core 0). `mutexes`, `faultthreads` and RB as before. Not run with MWC 1.19.

### P179. `poll` and `select` on a worker core keep time, and wake at once (`unix/ul_select.c`, `pthread/mwcrun.c`, `unix/eventfd.c`, `unix/dev.c`) - commit `3a8a10b`
**Found and first fixed by Strada** (its web73). On a thread on another core, the end of a wait was rounded up to a centisecond and then had to be passed, so 10 ms took 20 to 30. A write to an eventfd or a pipe was seen up to 10 ms late, as the thread slept 1 to 10 ms between looks. Strada's compositor drew 34 frames a second there, asking for 60.

- **Time** comes from MWC's counter on those threads. `select` also gives back the time left exactly.
- **A write to an eventfd or a pipe** is counted, and ends the sleep. Either the writer sees the sleeper or the sleeper sees the new count, so no write is missed.
- **Changed from Strada's version:** such a wake looks only at eventfds and pipes. Sockets are still asked at the old rate (1 ms, doubling to 10), as each look is a SWI on core 0 (P44). A thread that waits for no eventfd or pipe isn't woken. A worker no longer calls the task window's sleep (`OS_UpCall` 6).
- **A cost:** each write also wakes a waiting worker. A program that does nothing but write to an eventfd ran at about a quarter of its speed on the Pi 4 while a worker waited.

New test: `polltime` (`PollWait`).

**Verification (MWC 1.18).** Averages, on a worker core:

| | Pi 4, rc4 | Pi 4, now | ARMX6, rc4 | ARMX6, now |
|---|---|---|---|---|
| `poll` for 1 ms | 21.3 ms | 1.2 | 20.4 | 1.1 to 1.7 |
| `poll` for 11 ms | 30.0 | 11.9 | 30.0 | 11.1 |
| an eventfd's write seen after | 8.9 | 0.00 | 6.6 | 0.01 |
| a pipe's write seen after | 9.6 | 0.47 | 7.1 | 0.16 |

Strada drew 59 frames a second on the Pi 4 with its own version; it hasn't been run with this one.

**Not changed:** core 0 has the same rounding (1 ms takes about 20).

### P180. `sigsuspend` could miss its signal (`signal/sigsuspend.c`, `signal/post.c`) - commit `bd458a9`
From Multicore. If the signal was already pending when `sigsuspend` let it in, its handler ran before the wait was marked as begun, and the wait never ended. In every version so far. `usleep` uses it outside the desktop.

- Signals given to a handler are now counted. The wait ends when the count has changed since before the mask did.

New test: `sigsustest` (`SigSusp`).

**Tests only:** `jointest` copies `MWC$Level` before it uses it (from Multicore: it could run without MWC and still print PASS). `joingap` no longer takes a time when the desktop gave it no turn for a hang. It failed once on the Pi 4 for a reason that wasn't found, and then passed over 100 runs.

### P181. Which lock a signal handler waited for (`pthread/error.c`, `pthread/lock.c`) - commit `983ef91`
Asked for by the OpenJDK port. A signal handler that waits for a lock another core-0 thread holds ends the program (P177). The message now gives the lock's address, the threads that hold and want it, the caller, and what look like return addresses on the handler's stack. Nothing changes until the program ends.

OpenJDK's case was HotSpot's event log. It is now off by default in the port, and its test passes 50 runs of 50.

### P182. A fault on another core could go unreported (`pthread/mwcrun.c`) - commit `314595a`
**Found by riscos-ffmpeg** (Reel, Pi 4, once): a thread on another core faulted as it started, nothing was said, and the main thread waited for it for ever with the desktop stopped.

MWC tells a program of a fault by writing the thread's handle to a word. Core 0 cleared the word and then looked for the thread. It could look too early, and then never looked again:
- **MWC writes the word first,** and only later makes the thread's state 5 ("faulted"). In between, the thread looked healthy.
- **`mwc_handle` is stored after `MWC_ThreadCreate` returns,** so a thread that faulted at once had none yet, and was skipped.

**Change.** If the word names a thread that hasn't been marked yet, or no thread that is known while one is being made, the word is put back and core 0 looks again. If the thread has gone, it isn't.

An asynchronous external abort (FSR status 10110) is also said to come from an earlier access, perhaps another program's. That is what Reel's was.

New test: `mwcruntest startfault` (`StartFlt`).

**Verification (MWC 1.20).** Threads that fault on their first instruction, never reported:

| | 5.0.3.17 | Now |
|---|---|---|
| Pi 4 | 1 of 4,600 | 0 of 11,200 |
| ARMX6 | 3 of 4,600 | 0 of 11,200 |

RB, `workerfault`, `handlerlock`, `faultthreadsmwc`, `mutexes` and `jointest` pass on both.

**Tests only:** `joingap`'s "the joiner was never woken" (the failure under P180) was a fault in the test. Its watchdog compared times unsigned, so a start time newer than its own reading looked like a long wait. The states it printed show that nothing was waiting. With that put right, 60 runs of 60 pass on each machine.

### P183. A callback while the program isn't mapped in stopped the desktop (`pthread/_context.s`, `pthread/pthinit.c`, `sys/_syslib.s`) - commit `8519e86`
**Found by Strada** (ARMX6, twice, 25 Dec 2026). As Strada started its other tasks with `Wimp_StartTask`, RISC OS called `__h_cback` with Strada's slot not mapped in. The handler read the program's data and aborted. The handlers were still Strada's, so every later callback did the same, and the machine had to be switched off.

Strada's code is in a dynamic area, so its handler was at least there. A program in its slot would have lost the handler as well.

**Change.** RISC OS now calls a short guard, copied into the program's RMA block, which is always mapped. It asks `OS_ValidateAddress` whether the word `__ul_global.pthread_callevery_rma` is there, and checks that it holds this block's address. If so it goes on to `__h_cback` as before. If not, it goes straight on with the registers RISC OS saved: a thread switch comes at the next tick, and a signal's flag waits in the block for the next callback.

- **Which handlers are installed isn't enough to tell** (the ticker's test, and Strada's suggestion): here they were the program's own.
- The RMA block grows from 640 to 800 bytes, at its end. UnixLib claims and frees it itself; SharedUnixLibrary is unchanged, and the PThreadTicker module doesn't look at the new part.
- **Not covered:** the error, escape, event and exit handlers. None has been seen to need it.

New test: `mwcruntest cbguard` (`CBGuard`), which plays "not there" by giving the guard another word to look at; and `tests/emu/ticker_test.py` runs the guard's machine code, for RISC OS on Linux too.

**Verification.** Pi 4 and ARMX6 (MWC 1.21): `cbguard`: 50 callbacks a second turned away, the running thread's registers unharmed, and switching goes on after. RA, RB, the thread, fault, lock and join tests pass on both. **It didn't cure Strada's case,** which it was written for: the program's memory had gone for good (P184).

### P184. An error left its handler as RISC OS's currently active object (`signal/_signal.s`) - commit `7a82c2b`
**Found by Strada** (ARMX6, 25 Dec 2026); **cause found by Multicore**. A child of `Wimp_StartTask` repaired a fault and then called `Wimp_Initialise`, which came back without an error and without the child's slot. The next store aborted and the desktop died.

A fault that reaches the program as a RISC OS error (a data abort, not an undefined instruction, which has a handler of its own) makes the error handler's address the currently active object (`OS_ChangeEnvironment` 15). A program that carried on afterwards never put it back. If that address is outside the slot, as with Strada's code in a dynamic area, `Wimp_Initialise` takes application space for unused.

**Change.** `__h_error` puts back the active object the program was started with (`__calling_environment`), as soon as it is in SVC mode with thread switching off. That covers a repaired fault, a handler that moves the pc or leaves by `siglongjmp`, and any other error. One SWI for each error. EABI only, not in the SharedCLibrary build.

New test: `starttest`. `starttest safe` needs no desktop: 5.0.3.18 leaves the active object at the error handler after a repaired LDRD or PROT_NONE load; now it is &8000 again.

**Verification.** Pi 4 and ARMX6 (MWC 1.21): `starttest` cases 0 to 6 keep their slot. 5.0.3.18 with case 6 stopped the Pi 4 altogether. RA, RB, the thread, fault, lock and join tests pass on both, but for one clock check on the ARMX6 that 5.0.3.18 fails the same way there; `faultone` 20 times on the ARMX6. Strada, with the order that crashed, then started twice of twice on the ARMX6 with 5.0.3.19-rc2 (26 Dec).

### P185. A join waited for ever for a thread on another core that ended without `pthread_exit` (`pthread/mwcrun.c`) - commit `9a03e89`
**Found by Multicore** (26 Dec 2026, 5 of 120 runs of its `exitw`). A core-0 thread that joins one on another core sleeps until that thread's `pthread_exit` wakes it. A thread that ended another way, by a bare `OS_Exit` (MWC makes it the end of the thread) or by `MWC_Kill`, woke nobody: the join never came back, and the desktop stopped. Such threads also stayed in the count of running threads, so a program whose main thread called `pthread_exit` never ended.

**Change.** While a core-0 thread waits in a join, or the main thread after its `pthread_exit`, the idle thread asks `MWC_ThreadInfo` about the threads they wait for (`find_ended_early`). One that has ended without `pthread_exit`, or that MWC no longer knows, is counted out and its joiner woken (`aux_ended_early`): a killed thread gives `PTHREAD_CANCELED`, a bare `OS_Exit` NULL. MWC is asked rather than its state word read, as that is freed memory after `Wimp_CloseDown`. Nothing is asked when nobody waits. Faults are handled as before.

New test: `mwcruntest endearly` (`EndEarly`).

### P186. `getenv` keeps a thread's last 8 values (`unix/ul_getenv.c`) - commit `03dcf1c`
**Asked for by Strada** (26 Dec 2026). For a RISC OS variable (a name with `$`) each `getenv` freed the thread's previous value (P124). C allows that, but a ported program that reads two variables and then uses the first read freed memory; Strada had three such places.

**Change.** Each thread keeps its last 8 values in a ring, freed when it ends; before threads, there is one ring for the program, whose values are then left alone, as another thread may be using them. A variable that isn't set takes no place.

New tests: `tests/host/getenv` (AddressSanitizer: the old code used freed memory) and `getenvtest` (`GetEnv`).

### P187. `pthread_mwc_workers_np` (`pthread/mwc.c`, `pthread/mwcrun.c`, `<pthread.h>`) - commit `70178ac`
**Asked for by the QEMU port** (26 Dec 2026). `sysconf (_SC_NPROCESSORS_ONLN)` counts MWC's worker cores only if every new thread asks for one (`UnixLib$MWC` or `pthread_mwc_default_np (1)`): a program that starts "processors - 1" threads without asking would put them all on core 0. So a program that asks thread by thread, with `pthread_attr_setmwc_np`, was told 1 and couldn't find out more. QEMU thought it was on one core, and so did Folio.

**Change.** `int pthread_mwc_workers_np (void)` gives the number of worker cores, 0 without MWC, and changes nothing. `sysconf` is as it was, and `<pthread.h>` now says so. New public symbol: libtool `-version-info` 24:0:19 (still `libunixlib.so.5`). Test: `getenvtest`.

### P188. RISC OS on Linux: core 0 could miss the big lock (`internal/unix.h`, `pthread/mwcrun.c`, `pthread/ticker.c`, `pthread/_yield.s`) - commit `9581106`
**Found by the QEMU port** from Chris Gransden's log (Windows Dev Kit 2023, 27 Dec 2026); the fix for the first two places is QEMU's. Core 0 takes the big lock only in USR mode with IRQs on, which it read with an `MRS`. On RISC OS on Linux everything runs in the processor's own user mode, where those bits are UNKNOWN: a Cortex-A72 gives USR, a newer core may not. Core 0 then took the semaphore but not the lock, and a thread on another core could be in a `PTHREAD_UNSAFE` function at the same time. Both keep their return address in one word, so one returned to the other's caller.

**Change.** `__ul_in_usr_mode` asks the port's HAL (`PV_GETCPSR`) when there is one; also in `__ul_hold_released`. `pthread_yield` had the same mistake: the PSR it saved for the thread to go on with had those bits as they were read. On RISC OS on Linux they are now set to USR with IRQs on. Nothing changes on native RISC OS.

New test: `tests/emu/rolpsr_test.py` gives `MRS` other values, as an emulator otherwise can't show it: 5.0.3.19 fails, this passes. **Not run on RISC OS on Linux.**

### P189. `readdir` listed nothing on Fat32FS (`unix/dirent.c`, `incl-local/dirent.h`) - commit `dc6705e`
**Reported by André Timmermans** (fheroes2, and !DOSBox, on a FAT32 drive); **cause found by the fheroes2 port** (26 Dec 2026). `readdir` stopped, and threw away what it had read, when `OS_GBPB` 10's next offset wasn't the last one plus the number of entries. The PRMs promise only that 0 starts and -1 ends.

**Change.** The offsets are followed whatever they are. `telldir` gives a count of entries. `seekdir` starts at that offset if the offsets are known to count entries (FileCore, as before), else starts again and passes over that many. The limit of 65,535 entries is as it was. An offset that comes back unchanged with entries ends the list.

New tests: `tests/emu/dirent_test.py` (six ways of counting, suffix directories too: 5.0.3.19 fails all but FileCore's) and `dirtest` (`DirList`), to run on a FAT32 drive. **Not run on Fat32FS yet.**

### P190. `UnixLib$CtxCheck`: a PSR no program has (`pthread/context.c`) - commit `1b0379c`
**Asked for by Multicore** (26 Dec 2026), for a crash seen once: a core-0 thread went on in SYS mode, in Thumb state with the J bit set. With `UnixLib$CtxCheck` set, a thread switched out with a PSR that isn't USR mode with IRQs on, or has J set, is stopped with a report. Native RISC OS only.

Also: `PThreadTicker`'s zip has folders that Linux and macOS can open (from riscos-crossdev).

### P191. The stack of a thread on another core comes from UnixLib's own mmap area (`pthread/mwc.c`, `pthread/np.c`, `sys/mman-pmp.c`) - commits `fe9b2d0`, `b6803f3`
**By David Sharp** (pull request 8, 26 Dec 2026), with one change of ours.

**What he found.** These stacks came from `ARMEABISupport_MMapOp`, which makes a 100 MB "mmap#0" area for the first one. On his machine the empty area stayed after the last thread had ended, one more for each set of threads, until programs couldn't get the address space they needed.

**Change.** `__ul_mwc_new_stack` takes the stack from UnixLib's own mmap area, which is removed when the program exits, and keeps the pages of a stack that has gone for the next one. ARMEABISupport still makes it if ours can't. Ours: `__ul_own_stack_free` makes the guard page read/write again before the stack is freed, so that page is kept too, instead of being given back to RISC OS and claimed for the next thread.

**Measured** (28 Dec 2026; Pi 4 and ARMX6, both RISC OS 5.31, ARMEABISupport 1.08, MWC 1.27). Making and joining a thread on another core, in microseconds:

| | 5.0.3.20 | pull request 8 | with the guard kept |
|---|---|---|---|
| Pi 4, one at a time | 1487-1489 | 33-34 | 27-30 |
| Pi 4, eight at a time | 1479 | 31 | 25 |
| ARMX6, one at a time | 14498-14532 | 127-128 | 113 |
| ARMX6, eight at a time | 14522-14552 | 121 | 107-118 |

The leak did **not** happen on these two machines: with 5.0.3.20 ARMEABISupport removed its area after the last join on both, and on the ARMX6 also after an exit, an abort or a crash with the threads running. So the cause on David Sharp's machine isn't known.

**Cost.** Pages of finished stacks stay claimed until the program exits, up to the mmap area's page cache limit (32 MB by default): about 9.5 MB after eight threads with the default 1 MB stacks.

**Test.** `StackArea` (`mwcstktest`, David Sharp's). Strada 0.0.0.455 (28 Dec 2026, both machines) uses no more free memory than with 5.0.3.20-rc1 and gives it back at exit.

### P192. `select` and `poll` with a descriptor of 32 or more (`unix/ul_select.c`) - commit `6f79534`
**Found and first fixed by Strada** (29 Dec 2026). In GCCSDK too.

**Problem.** `__return_fd_set` goes through the fd_sets a word (32 descriptors) at a time and looked at `nfds % 32` bits of every word, which is right for the last word only. The sockets it left out kept the bit the caller had set, so whenever `select` returned with something ready (or timed out) they were given as ready too. `poll` is built on `select`. Strada's network task never rested once it had 33 descriptors, and pages stopped part way. A program with blocking sockets could block in `read`. `__convert_fd_set` had the same fault; it had been put right for EABI only.

**Change.** Both go through the bits set below `nfds`, in every word. Bits a caller leaves at `nfds` or above in the last word are no longer looked at either.

### P193. `select` on a duplicated socket, and after a `vfork` child's `close` (`unix/ul_select.c`, `unix/ul_close.c`, `netlib/socket.c`, `netlib/accept.c`, `internal/dev.h`) - commit `6f79534`
**Problem.** Found while checking P192, by reading. Which descriptors are sockets was kept in a set of its own, `__socket_fd_set`:
- `dup`, `dup2` and `fcntl (F_DUPFD)` didn't add to it. After the program's first `select`, a duplicated socket was never asked about: a wait for it alone never ended, and beside other sockets it was given as ready.
- A `vfork` child shares the variable with its parent. Each socket the child closed (as most do before `exec`) was taken out of the parent's set too, with the same results.

**Change.** The set has gone. The two functions read each descriptor's type instead, which `select` already did for every descriptor in its main loop.

**Verification (both).** `tests/host/selectset` (in `tests/check.sh`): 0 to 256 descriptors against the plain way of doing it, 10,280 cases, 0 wrong; 5.0.3.21's code gets 167,848 bits wrong. On RISC OS, `Select` (`selecttest`): on the Pi 4 and the ARMX6 (29 Dec 2026, RISC OS 5.31), linked with 5.0.3.21 it gets 136 of 465 right on the main thread and on another core, and the duplicated socket and the parent after the `vfork` wrong; with this change it passes.

### P194. The exit's stack was written over by a thread switch (`unix/unix.c`) - commit `c34d7fe`
**Found and first fixed by the Multicore project** (29 Dec 2026), looking into Chris Gransden's report of Aladin on OpenJDK (RISC OS on Linux): quitting took other programs down.

**Problem.** P106 moves an exit on a stack in UnixLib's own mmap area to the signal handler stack, as the area is removed on the way. When a thread on another core calls `exit`, core 0's idle thread does it, and with `__unixlib_mmap_stacks` its stack is one of those. The thread switcher starts at the top of the same signal handler stack, and was held off only after `MWC_TaskExit`. A tick before then wrote over the exit's frames, and core 0 went on at any address.

**Change.** Thread switching is held off at the start of `__exit_status`, for every exit, before the move (not in a fork or vfork child, and not the second time round). The exit starts 16 KB below the top, for a callback that delivers a signal. The hold is also the big lock, so no thread on another core is ended inside `malloc` or anything else that keeps it. Core 0 takes the lock over from a thread that has died (P94, P125).

### P195. An exit waited for ever for a page being given back (`sys/mman-pmp.c`) - commit `c34d7fe`
**Found and first fixed by the Multicore project.**

**Problem.** A thread on another core marks pages BUSY and lets the big lock go for its SWIs (P78). `MWC_TaskExit` can end it there. The exit's removal of the area then waited for those pages with no limit, and the desktop froze.

**Change.** Once those threads have been ended (or the area is being removed), `pmp_settle` takes a BUSY page as MAPPED, so it is mapped out and given back. That does nothing to a page that isn't there.

### P196. A shared file mapping half made at exit (`sys/mman-armeabi.c`) - commit `c34d7fe`
**From Multicore's review; by reading.** `own_file_map` marked its slot taken (address 1) and left the length and descriptor of the slot's last use. A thread on another core ended before it had filled them in made the exit write from address 1 to whatever file had that descriptor. The length is now 0 until the rest is in place, and nothing is written for a length of 0.

### P197. `exec` from a stack in the own mmap area (`sys/exec.c`) - commit `c34d7fe`
**From Multicore's review; by reading.** P106's fault, for `execve`: the area was removed under the thread's own stack. The end of `execve` is now a function of its own, called on the signal handler stack when needed. Switching is held off with the big lock before the other threads are ended, as in P194: the heap is trimmed afterwards, and one of them could have been changing it. A fork or vfork child is as before.

**Not taken from the review:** touching the exit's new stack page at start-up, in case there is no memory left by then. It would cost every program a page.

**Verification (P194 to P197).** Multicore, in QEMU with RISC OS on Linux: 5.0.3.22-rc1 froze within 4 quits in 7 boots of 8, or broke at the first or second; with their patch 36 and 22 quits were clean. `ExitMWC` (`exitmwctest`, after their MWCL10) with this version, on the Pi 4 and the ARMX6: 60 quits each, all clean, and `exec` worked each time. On RISC OS on Linux in QEMU: 116 quits, all clean, where 5.0.3.22-rc1 froze at the third.

### P198. Writable memory from `mmap` and `malloc` can be executed (`sys/mman-pmp.c`, `sys/mman-armeabi.c`, `pthread/mwc.c`) - commit `67066ed`
**Problem.** GitHub issue 9 (David Sharp): ioquake3's ARM JIT puts its code in a `malloc` block. Once the heap is full, `malloc` takes a block of 64 KB or more from UnixLib's own mmap pages (P54). Those were read/write without execute access, where the heap itself (dynamic areas) and the program's slot can be executed. So the same code ran or not according to how full the heap was. Where it didn't run there was no SIGSEGV either: the program hung.

**Cause of the hang** (found with `exectest`, Pi 4). A jump to a page that can be **written but not executed** never reaches the program's abort handler: RISC OS tries the instruction again for ever. The pc stays at the page, the handler is called 0 times, and the jump goes through once another core gives the page execute access. UnixLib isn't called, so it can't raise a signal. A jump to a read-only or a `PROT_NONE` page calls the handler at once, and gives SIGSEGV. P112's hang (11 December) was the same.

**Change.** Memory asked for with `PROT_WRITE` gets execute access too, so such a page is never made:
- in UnixLib's own area (`pmp_access`), for `malloc`, `mmap`, `mprotect` and thread stacks. If a machine had no access with both, it would be as asked, as before;
- in mappings left to ARMEABISupport (`map_prot`). Its `MAP` gave execute access with `PROT_WRITE` already; its `PROTECT` didn't, so `mprotect` back to read/write hung the same way;
- for a stack from ARMEABISupport (`mwc.c`).

Memory without `PROT_WRITE` is as before. POSIX allows more access than asked for, except writing, and any with `PROT_NONE`.

**Looked at and not done** (two reviewers):
- *Only `malloc`'s blocks executable.* Every other read/write map could still hang, and the page cache would need two kinds of page, or a SWI for each block.
- *No change, and advice to call `mprotect`.* Older programs rely on executable `malloc` memory, and a hang says nothing about why.
- *Keeping pages of read/write/execute maps in the cache on `munmap`* (they go back to RISC OS, 2 SWIs a batch). Possible now; separate work.

**Performance.** No more SWIs for anything, and one fewer for each batch of cached pages that becomes a read/write/execute map. `mapahead`'s counts are unchanged (60 and 4).

**Verification.** `tests/riscos/exectest.c` (`ExecMem`), 34 checks: code in `malloc`, `calloc` and `realloc` blocks of 1 KB to 8 MB, from the heap and the mmap pages, new and reused; in maps and after `mprotect`; in static data and on the main, a thread's and a worker's stack; and jumps to pages that can't be executed. All pass on the Pi 4. On the ARMX6 the 29 that don't jump to memory that can't be executed pass; the others weren't run there. Built with 5.0.3.22, every block from the mmap pages hangs on the Pi 4.

### P199. A fatal jump's report names the address jumped to (`signal/post.c`) - commit `67066ed`
P130's line took the address 4 after the one jumped to and decoded what was there as if it were a load: it could name the wrong page, or any address. It now says "Code address", with the address itself.

### P200. Going back to interrupted code clears the exclusive monitor (`signal/_signal.s`, `pthread/_context.s`, `internal/asm_dec.s`) - commit `2a288bc`
**Problem.** From Strada (1 January 2027), by reading `_context.s`. An atomic operation is an `LDREX`, a change and an `STREX`, which must fail if the word changed in between. A thread switch or a signal can come between the two. If the code that ran meanwhile changed the word, and ended with an `LDREX` and no `STREX` (every compare-and-swap that fails does), the processor's monitor was left set, and the first `STREX` succeeded: the other change was lost. ARMv8 processors (Pi 3, Pi 4) clear the monitor at every return from an exception; ARMv7 ones (the ARMX6) don't.

**Change.** `CLREX` before every return to interrupted code: the thread switch (Strada's change), and also, which the report didn't have, the returns from a signal handler (`__h_cback_common`, `__signal_resume`, and `__raise`, which the interval timers use; the last found by a reviewer) and the quick ways out. One instruction each. It's in builds for ARMv6K and later, where `CLREX` exists; ours are ARMv7. On other cores MWC does the same itself. An interrupt that leads to no callback needs nothing: RISC OS's kernel does a `CLREX` itself as it goes back (Multicore read this in the kernel's source and in the ARMX6's ROM).

**Verification.** `tests/riscos/exmontest.c` (`ExMon`). On the ARMX6, 5.0.3.23-rc1 lost the change in **1,000 of 1,000** rounds with a SIGSEGV handler; now 0. With a thread switch or SIGALRM nothing was lost with rc1 either. Multicore found why: the kernel also does a `CLREX` after the transient callbacks, just before it calls the callback handler that switches threads. So the thread switch wasn't at fault in practice; the `CLREX` there covers an `LDREX` in UnixLib's own switching code, which runs after the kernel's. On the Pi 4 both versions pass.

### P201. `UnixLib$Profile`: a file that can't be written (`pthread/context.c`) - commit `2a288bc`
**Problem.** From Strada: one of three tasks never made its file, with errno 13. The profile was dropped at the first failed `fopen`, with nothing said, and a second call of `__pthread_prof_write` did nothing. Why that `fopen` failed isn't known: two live tasks can't have the same pid (it is the address of the task's own block), and EACCES there means that a file of that name exists without write permission.

**Change.** If the file can't be opened, "<prefix><pid>-2" is tried. If that fails too, a line on stderr says why, and the profile is kept for another call. And the sampler reads the table's address once, as a thread on another core may be writing the file.

### P202. An `fopen` that failed left its stream behind (`stdio/ul_fopen.c`) - commit `2a288bc`
**Problem.** Found by a reviewer of P201; it is in GCCSDK's original. `__newstream` marks a stream as in use, and `fopen` returned without unmarking it when the file couldn't be opened, though its comment says the stream will be used again. So each failed `fopen` lost a stream (96 bytes), each later `fopen` and `fflush (NULL)` went past them all, and closing all the streams closed descriptor 0 once for each. Programs that look for a file in many places do this a lot.

**Change.** The stream is given back.

**Verification.** `tests/riscos/fopentest.c` (`FOpenFail`), 9,000 `fopen`s of a file that isn't there, in three lots, ARMX6: 1,100, 1,570 and 2,150 ms and 861 KB lost before; 840, 830 and 840 ms and nothing lost now.

### Copyright lines
The files changed or added in this fork have "Copyright (c) 2026 Andrew Youll." after the copyright lines they had. Comments only: all 958 objects are identical without debug information.

### C1. The DDEUtils prefix is measured correctly (`common/prefix.c`) - commit `b36e287`

**Problem.** Found by Rob Heaton (riscos-gcc16, his report 20, 2026-10); confirmed in our tree. With a DDEUtils prefix set for the task (`*Prefix <dir>`), `__get_dde_prefix ()` never returned: the program hung at start-up. StrongED, DDE make and UnixLib's own `chdir ()` set the prefix. The function is called at start-up (`__unixinit`), in vfork, `getcwd ()` and `chdir ()`.

**Cause.** The loop that measures the control-character-terminated string tested `*prefix`, the first character, which never changes, instead of `*end_prefix`. The same line is in GCCSDK.

**Change.** Test `*end_prefix` (Rob Heaton's one-word fix).

**Performance and behaviour.** No cost. Without a prefix nothing changes; with one, the program now starts.

**Verification.** `tests/host/prefix` (4 checks):
- a control-character-terminated prefix;
- an empty one;
- none;
- the `Prefix$Dir` fallback.

The old code hangs the test (or, as built with optimisation, crashes it). Not yet run on RISC OS with `*Prefix` set.

**History (5.0.3.11-rc1).** First taken in 5.0.3.4-rc1 (582889d) and withdrawn with it on 2026-10-11, before it ran on RISC OS (section 7). The same code has run since 2026-11-06 in riscos-unixlib-web, the web browser's copy of this library, on the owner's Pi 4. Taken again in 5.0.3.11-rc1, peer-reviewed a third time against everything added since October.

### I1. The program's `.fini_array` runs at exit (`stdlib/atexit.c`, `sys/_syslib.s`, `vscript`) - commit `e7e7f6c`

**Problem.** Found and fixed by Rob Heaton (riscos-gcc16, his report 22). Confirmed in our tree, where `_syslib.s` said "FIXME: what about FINI_ARRAY?". crt0 passes the bounds of the program's `.fini_array` (`CRT1_FINI_ARRAY_START`/`_END`), but nothing called its functions. So:
- C functions marked `__attribute__ ((destructor))` never ran;
- libgcov's exit hook never ran, so a program built with `--coverage` or `-fprofile-generate` never wrote its `.gcda` file;
- crtstuff's `__do_global_dtors_aux` never ran.

C++ static destructors were unaffected: on EABI they are registered with `__cxa_atexit` as the constructors run.

**Change** (Rob Heaton's patch):
- `__main` registers `__run_fini_array` with `atexit ()` before the program's `_init` and `.init_array` run.
- At exit it calls the array last entry first, skipping NULL and -1 entries.
- So it runs after the atexit () functions and the static destructors the constructors registered, as glibc's `__libc_csu_fini` does.
- `__register_fini_array` is internal (`vscript` local).

**Behaviour.** This is the one deliberate behaviour change in this batch: destructor functions in a program and the libraries linked into it now run at exit, as on every other platform. A library destructor that misbehaves would now show at exit. The ports should be checked once by quitting them normally.

**Dynamically and mixed-linked programs (checked in 5.0.3.11).** ld-riscos (`boot1.c`) runs the init and fini arrays of shared libraries only and leaves the executable's to crt0, so nothing runs twice. Shared libraries' finalisers are registered earlier, so they run after the executable's array, the right order.

**Also from the third review.** A vfork child that calls `exit ()` (rather than `_exit ()`) after a failed exec now runs the parent's destructor functions too, as it already ran its C++ static destructors; that is the child's bug, as on Linux. `_fini` runs before the array rather than after; crti/crtn's `_fini` is empty.

**Performance.** None outside exit.

**Verification.** New Pi test `FiniArray` (`tests/riscos/finitest.cc`, C++). The exit order must be atexit, the static destructor, then two destructor functions (the default and priority 101), with a C++ exception thrown and caught before. It prints `ASFL` and PASS; `main` prints a line first, so a missing "exit order" line is a FAIL. The built test's `.fini_array` was checked: [priority 101, `__do_global_dtors_aux`, default], run last first. Pi test to run (5.0.3.11-rc1).

**History (5.0.3.11-rc1).** First taken in 5.0.3.4-rc1 (d31a6ea, f478d18) and withdrawn with it on 2026-10-11, before it ran on RISC OS (section 7). The same code has run since 2026-11-06 in riscos-unixlib-web, the web browser's copy of this library, on the owner's Pi 4. Taken again in 5.0.3.11-rc1, peer-reviewed a third time against everything added since October.

### P3. `pthread_once` without one global hold (`pthread/once.c`) - commit `e7c4b40`

**Problem.** Found by Rob Heaton (riscos-gcc16, his report 10): `std::async` deadlocked. Confirmed in our tree. One mutex, shared by every `pthread_once_t`, was held for the whole of the init routine. An init routine that waits for another thread which itself calls `pthread_once`, even on a different object, deadlocked. libstdc++'s `future::get` does that (`call_once (thread::join)` while the other thread runs `call_once (set result)`).

**Change.** Rob Heaton's design:
- Each `pthread_once_t` has a state: 0 = not run, 1 = done (as before), 2 = running.
- The mutex only guards the state, and is not held while the init routine runs.
- Callers that find the routine running wait on a condition variable.
- A cancelled init routine (`pthread_exit`, or cancellation) resets the state and wakes the waiters, so the next call runs it again, as POSIX requires.

Two differences from his patch:
- **A fast path:** an object already done returns at once without taking the mutex. That is cheaper than before.
- **No `-fexceptions`:** his version also undoes the state when a C++ exception leaves the init routine. That needs this file compiled with `-fexceptions`, which would pull the C++ unwinder into every C program that uses `pthread_once`. So exceptions are handled as before, i.e. not.

**Performance and behaviour.** Faster for the common already-done case; otherwise the same work. `pthread_once_t` is unchanged (an `int`, 0 to start, 1 when done). While the routine runs it holds 2, where it used to stay 0; only code that reads the object directly would see that.

**Verification.** New Pi test `Once` (`tests/riscos/oncetest.c`) covers:
- an init routine that starts and joins a thread which calls `pthread_once` (the old library stops with "Deadlocked");
- three callers of one slow init routine: one run, and all return after it;
- a cancelled init routine, which runs again.

Third review (5.0.3.11): an init routine that calls `pthread_once` on its own object (undefined in POSIX) used to run again recursively; now it waits for itself, which stops with "Deadlocked" when other threads exist and never returns in a single-threaded program.

Pi test to run (5.0.3.11-rc1).

**History (5.0.3.11-rc1).** First taken in 5.0.3.4-rc1 (0f0d7b9) and withdrawn with it on 2026-10-11, before it ran on RISC OS (section 7). The same code has run since 2026-11-06 in riscos-unixlib-web, the web browser's copy of this library, on the owner's Pi 4. Taken again in 5.0.3.11-rc1, peer-reviewed a third time against everything added since October.

### P4. `pthread_cond_timedwait`: exact deadlines, wrap-safe, no lost signal (`pthread/cond.c`, `pthread/context.c`) - commit `30af876`

**Problem.** Found by Rob Heaton (riscos-gcc16, his report 11); confirmed in our tree.
- **CLOCK_REALTIME:** the deadline was `abstime − time ()` with `time ()` in whole seconds, so every wait overran by up to a second.
- **CLOCK_MONOTONIC:** the absolute `abstime` was added to `clock ()` as if it were a duration.

Two more problems found in reviewing his patch:
- **Signed comparison:** the scheduler (`context.c`) and `pthread_cond_timedwait` compared `clock () > condtimeout` as signed numbers. They were wrong across the wrap of the centisecond clock, and his capped deadline (`clock ()` + up to 10⁹ cs) would have timed out at once after about 132 days of uptime.
- **Lost signal:** a thread signalled just before its deadline but scheduled after it returned `ETIMEDOUT` (the code compared the clock again), so the signal was lost.

**Change.**
- **Deadline:** Rob Heaton's `cond_deadline`:
  - the remaining time is taken on the condition variable's own clock (`clock_gettime`) and rounded up to whole centiseconds;
  - an invalid `abstime` fails with nothing changed; a passed one gives `ETIMEDOUT` after letting go of the mutex for a moment and taking it again, as the old code and glibc do (third review: a caller polling with a deadline of "now", such as `SDL_CondWaitTimeout (c, m, 0)`, would otherwise never let the thread that changes its condition have the mutex; 5.0.3.4-rc1 returned with it still held);
  - waits are capped at 10⁷ s.
- **Comparison:** the scheduler compares `(int) ((unsigned long) clock () − (unsigned long) condtimeout) > 0`, so the subtraction itself can't overflow.
- **Timed out or signalled:** when the scheduler ends a wait for its deadline it clears the thread's `cond`, and `pthread_cond_timedwait` reports `ETIMEDOUT` only then. A signal leaves `cond` set.

**Peer review additions.**
- **No other thread yet:** with no thread started, nothing can signal and the scheduler doesn't run, so `pthread_cond_wait`/`timedwait` return at once (a spurious wakeup, which POSIX allows). Before, the thread was put on the wait list and left there, and the next wait linked it to itself. Nothing in the library waits on a condition variable before threads exist except `sigwait`, which already looped.
- (5.0.3.4-rc1 also changed `pthread_cancel` to wake a thread in a condition wait, for its semaphores (P5). Not taken: 5.0.3.6's semaphores (P7) wait in slices and see a cancellation themselves.)

**Performance and behaviour.** Timed waits end when asked. No extra cost per switch (one subtraction instead of a comparison).
- An `abstime` with `tv_nsec` outside 0 to 999,999,999 now gives `EINVAL`, as POSIX says; before it was used as given.
- A wait longer than 10⁷ s (about 115.7 days) returns `ETIMEDOUT` after 10⁷ s.

**With 5.0.3.6's semaphores (P7).** They use the same `STATE_COND_TIMED_WAIT`, `condtimeout` and `cond` fields; the signed comparison gives them the same answers (and makes their waits wrap-safe), and they take themselves off their queue whether or not the scheduler cleared `cond`.

**Verification.** Pi test `TimedWait` (`tests/riscos/twtest.c`; its semaphore checks now exercise P7):
- a 300 ms wait on each clock must time out after 29–40 cs;
- a passed deadline gives `ETIMEDOUT` at once;
- a signal after 100 ms with a 2 s deadline returns 0.

It starts a dummy thread first, so that these waits go through the scheduler. Pi test to run (5.0.3.11-rc1).

**History (5.0.3.11-rc1).** First taken in 5.0.3.4-rc1 (8a95094, ec05e2d) and withdrawn with it on 2026-10-11, before it ran on RISC OS (section 7). The same code has run since 2026-11-06 in riscos-unixlib-web, the web browser's copy of this library, on the owner's Pi 4. Taken again in 5.0.3.11-rc1, peer-reviewed a third time against everything added since October.

### C2. `sysconf`: the `_SC_` names after `_SC_PAGE_SIZE` get values of their own; one processor (`include/unistd.h`, `unix/sysconf.c`) - commit `a37d09b`

**Problem.** Found and fixed by Rob Heaton (riscos-gcc16, his report 13); confirmed in our tree.
- In `<unistd.h>`, `_SC_PAGE_SIZE = _SC_PAGESIZE` restarted the enum numbering, so the names after it shared values with earlier ones:
  - `_SC_PHYS_PAGES` = `_SC_BC_BASE_MAX`;
  - `_SC_NPROCESSORS_ONLN` = `_SC_BC_DIM_MAX`.
- So `sysconf (_SC_NPROCESSORS_ONLN)` returned 2048. A program or library that sizes its thread pool by it would start far too many threads on a one-core system.
- `sysconf.c` tested `#ifdef _SC_NPROCESSORS_ONLN`, which is always false for an enum constant, so its "return 1" case was never compiled.

**Change.** Rob Heaton's patch:
- `_SC_PAGE_SIZE` moves to the end, so the names before it get new, unique values, with `#define`s so `#ifdef` works.
- Added: `_SC_NPROCESSORS_CONF`.
- `sysconf` returns 1 for both processor counts.
- `_SC_PHYS_PAGES` now has its own value instead of `_SC_BC_BASE_MAX`'s answer. Peer review: it is implemented (OS_ReadMemMapInfo's page count), so a program that sizes caches by it gets a real number rather than an error. Third review (5.0.3.11): capped so that `sysconf (_SC_PHYS_PAGES) * sysconf (_SC_PAGESIZE)` fits in a 32-bit `long` (2 GB at most; a 4 GB Pi gave 0 there).
- The new values are `_SC_PHYS_PAGES` 27, `_SC_NPROCESSORS_ONLN` 28 and `_SC_NPROCESSORS_CONF` 29.

**Compatibility.** Programs and libraries built with the old header keep the old numbers and the old answers (2048) until rebuilt. That includes any library built against an older UnixLib, such as the toolchain's libstdc++. No other name changes value.

**Performance.** For a rebuilt program, it can only help: thread pools sized by the processor count are sized for one processor.

**Verification.** `tests/abi/check.sh` step 8 (`tests/abi/sysconf.c`, static assertions) checks that:
- the names are macros;
- `_SC_PAGE_SIZE == _SC_PAGESIZE`;
- the processor and physical-page names don't reuse earlier values, and have the values above.

The old header fails it.

**History (5.0.3.11-rc1).** First taken in 5.0.3.4-rc1 (955ef40, 8dbc42e) and withdrawn with it on 2026-10-11, before it ran on RISC OS (section 7). The same code has run since 2026-11-06 in riscos-unixlib-web, the web browser's copy of this library, on the owner's Pi 4. Taken again in 5.0.3.11-rc1, peer-reviewed a third time against everything added since October.

### C3. `scanf` length modifiers `ll`, `hh`, `j`, `q`, `z`, `t` and `%Lf` (`stdio/scanf.c`) - commit `190a1b8`

**Problem.** Found and fixed by Rob Heaton (riscos-gcc16, his report 21). He saw it as the native GCC's LTO linker failing; confirmed in our tree. `scanf` knew only `l`, `L` and `h`:
- `%lld` and `%llx` stored a `long`, the low 32 bits of the caller's `long long`, leaving the high word unchanged;
- `%hhd` wrote a `short`, two bytes, into a `char`;
- `%jd`, `%zu`, `%td` and `%qd` weren't understood;
- `%Lf` stored a `float`.

**Change.** Rob Heaton's patch:
- `ll`, `j` and `q` mean `long long`, converted with `strtoll`/`strtoull`;
- `hh` means `char`;
- `z` and `t` follow the sizes of `size_t` and `ptrdiff_t` (an `int` here);
- `%Lf` stores a `long double`;
- `%n` follows the same sizes.

Peer review: his patch stored `%llp` as an 8-byte value, over the word after the pointer; `%p` now always stores a pointer. `L` on an integer conversion (`%Ld`) still stores an `int`, as before (glibc reads it as `long long`; we leave it, so no existing caller changes).

**Performance and behaviour.** Formats that worked before give the same results. The function is 196 bytes larger (3949 to 4145), with no measurable cost per call. A static program that uses `scanf` now also links `strtoll`, `strtoull`, `strtold` and libgcc's 64-bit division: about 2.8 KB more in a test image.

**Verification.**
- `tests/host/scanf` (12 checks) builds the real `vfscanf` for the PC: each modifier; `%hhd` leaving the next byte alone; `%*lld` with `%n`, and `%lln`; `%Ld` storing an `int`; the unchanged `%d %ld %hd`. The old code fails 5. (On the PC a `long` is 64 bits, so this checks the conversions and sizes stored, not the 32-bit truncation.)
- `tests/emu/scanf_test.py` (14 checks; the peer reviewer's idea) links the real library and runs `sscanf` in an ARM emulator, into fields filled with 0x5A, so a store of the wrong size shows on the real 32-bit target. It adds `%llp` and `%Ld`. The old code fails 8.

**History (5.0.3.11-rc1).** First taken in 5.0.3.4-rc1 (03ee865, fb9a088) and withdrawn with it on 2026-10-11, before it ran on RISC OS (section 7). The same code has run since 2026-11-06 in riscos-unixlib-web, the web browser's copy of this library, on the owner's Pi 4. Taken again in 5.0.3.11-rc1, peer-reviewed a third time against everything added since October.

### C4. `fread`/`fwrite` after a short transfer (`stdio/fread.c`, `stdio/fwrite.c`) - commit `fa3472e`

**Problem.** Found and fixed by Rob Heaton (riscos-gcc16, his report 09); confirmed in our tree. He reports it as latent: not seen on RISC OS, where file transfers are rarely short, but possible on sockets, pipes and devices. In the loops that call `read ()` or `write ()` directly (large blocks, unbuffered streams), the data pointer was never advanced:
- after a short read, the rest was read over the bytes already stored, so the count was right and the data wrong;
- after a short write, the same bytes were written again.

**Change.** Rob Heaton's patch: advance the pointer by the bytes transferred, in `fread` and in both `fwrite` loops.

**Not changed.** A `write ()` that returns 0 still makes `fwrite` try again, as before. Stopping there was tried and dropped in peer review: a device that is briefly full would then give an error where it now succeeds. `__flsbuf`'s own write of the buffer has the same short-write question; both are left for a later look (section 8).

**Performance and behaviour.** One addition per transfer. Full transfers, the normal case, are unchanged.

**Verification.** `tests/host/stdio` (7 checks) builds the real `fread.c` and `fwrite.c` for the PC with a shim of UnixLib's `FILE`, against a device that moves 30 bytes per call. It covers an unbuffered read and write of 100 bytes and a buffered stream's direct write. The old code fails 3.

**History (5.0.3.11-rc1).** First taken in 5.0.3.4-rc1 (4d33218, 801d238) and withdrawn with it on 2026-10-11, before it ran on RISC OS (section 7). The same code has run since 2026-11-06 in riscos-unixlib-web, the web browser's copy of this library, on the owner's Pi 4. Taken again in 5.0.3.11-rc1, peer-reviewed a third time against everything added since October.

### C5. String compares and searches a word at a time (`string/strcmp.c`, `strncmp.c`, `memcmp.c`, `strchr.c`, `memchr.c`, `stricmp.c`, `strnicmp.c`, `strcasecmp_l.c`, new `incl-local/internal/wordstr.h`) - commits `e5b068a`, `fa09bf6`

**Problem.** `strcmp`, `strncmp`, `memcmp`, `strchr` and `memchr` were C loops a byte at a time (GCCSDK's), and `strcasecmp`/`strncasecmp` converted the case of every byte, equal or not. These are among the most called functions in C programs (hash tables, parsers, GLib, SQLite, WebKit's CSS code). Instructions in the emulator for 64 equal bytes: `strcmp` 393, `strncmp` 523, `memcmp` 303, `strcasecmp` 724; `strchr`/`memchr` over 32 bytes 164/124. (`memcpy`, `memset`, `strlen` and `strcpy` were already assembly and are unchanged.)

**Change.**
- When both arguments have the same alignment (`strchr` and `memchr`: always, once aligned), whole aligned 32-bit words are compared or searched, with the exact "has a zero byte" test (`(v - 0x01010101) & ~v & 0x80808080`); the word where something happens is finished a byte at a time, so the result is always the old one.
- Only aligned words are read: never an unaligned load (RISC OS may fault them), and never past the word holding a string's terminator, a block's last byte, or `memchr`'s match. `strchr` and `memchr` read their second word of a pair only after the first has neither (review: `memchr`'s first version loaded both, which with an `N` larger than the object, as POSIX allows, could read the next page).
- `memcmp` and `strncmp` never read a word past `N`.
- `strcasecmp`, `strncasecmp` and `strcasecmp_l` skip equal bytes, and equal words when both strings have the same alignment, without converting case. Converting only bytes that differ gives the same result in any locale (the conversion is a function of the byte).
- Results are exactly the old ones, not just the same sign: the difference of the first differing bytes as unsigned chars (`strcasecmp`: of their lower-case forms).

**Performance.** Emulator, 64 equal bytes: `strcmp` 163 (was 393), `strncmp` 284 (523), `memcmp` 108 (303), `strcasecmp` 164 (724); `strchr` 106 (164), `memchr` 109 (124). Short strings and differently aligned arguments cost about what they did.

**Verification.** Peer-reviewed (the review found the `memchr` read). Host test `tests/host/strings`: the new functions against the old ones (from git) for every alignment of both arguments (0-7), lengths 0-40, every position of a difference or terminator, bytes above 127 and case differences, with `-funsigned-char` as on ARM (18.4 million checks); and strings and blocks ending at a page boundary before an inaccessible page, including a `memchr` match in the page's last word with `N` = 1 MB and `SIZE_MAX` (the first version faults there). Pi test `Strings` (`tests/riscos/strtest.c`): the same comparison against the old functions on the real processor, and old and new timed. `strcasecmp_l` has no test of its own (it is `strcasecmp`'s code with `tolower_l`).

### C6. `strtol` and friends: base 10 without a division (`stdlib/strtol.c`, `strtoul.c`, `strtoll.c`, `strtoull.c`) - commit `ce90039`

**Problem.** The overflow limits (`cutoff`, `cutlim`) were worked out by dividing by the base, a library call for a variable divisor (64-bit for `strtoll`/`strtoull`): about half the time of a short conversion. `strtol ("123456")` and `atoi` took 373 instructions.

**Change.** For base 10, by far the most used (also base 0 that turns out decimal), the limits are constants worked out by the compiler. Other bases are as before.

**Verification.** Peer-reviewed. Host test `tests/host/strto`: new against old (from git) for bases 0 and 2-36, strings at and around every limit, signs, prefixes and 20000 random strings per base, comparing values, end pointers and `errno` (2.9 million checks). Emulator: `strtol`/`atoi` of "123456" 196 instructions (was 373).

### C7. `UnixLib$Processors` overrides the processor count (`unix/sysconf.c`) - commits `de6f87d`, `078dab1`

**Problem.** Since C2, `sysconf (_SC_NPROCESSORS_ONLN)` and `(_SC_NPROCESSORS_CONF)` give 1: a program's threads all run on one processor. A program that starts "processors - 1" worker threads then starts none; most fall back to doing the work on the main thread, but one that doesn't would stall or fail. Answering 2 for every program would make others believe in a second processor and spin in their locks waiting for it.

**Change.** The answer is still 1, unless the system variable `UnixLib$Processors` holds a whole number from 1 to 64 when the program asks (anything else is ignored). A port that needs it sets it in its `!Run`, e.g. `Set UnixLib$Processors 2`. Reading it leaves `errno` alone; it isn't cached by UnixLib, but `<unistd.h>` declares `sysconf` "const", so it should be set before the program starts.

**Verification.** Peer-reviewed (the review asked for the whole value to be the number, and for the test's `errno` check to call through a pointer). Pi test `Procs`: unset 1, 3, 64 and 2 set as a number are given; 0, 65, "abc" and "3abc" give 1; `errno` unchanged.

### C8. Faster string searches (`string/strstr.c`, `strrchr.c`, `strspn.c`, `strcspn.c`, `strpbrk.c`, `memmem.c`, new `incl-local/internal/byteset.h`) - commit `430c319`

**Problem.** After C5, the searches were the slowest string functions left, and parsers, HTTP and CSS code, path handling and configuration readers call them constantly.
- `strstr` measured the whole haystack with `strlen`, then called `strncmp` at every byte.
- `strrchr` went a byte at a time.
- `strspn`, `strcspn` and `strpbrk` scanned the whole set again for every byte of the string.
- `memmem` compared the first byte itself at every position.

Instructions in the emulator on a 120-byte line of text:

| Call | Instructions |
|---|---|
| `strstr` found | 1833 |
| `strstr` not found | 2679 |
| `strrchr` | 851 |
| `strcspn`, 5-byte set | 1482 |
| `strpbrk`, 4-byte set | 1786 |
| `memmem` not found | 892 |

**Change.**
- **`strstr`:**
  - It jumps to each copy of the needle's first byte with `strchr` (word at a time, C5), then compares the rest a byte at a time.
  - It doesn't measure the haystack first.
  - It returns NULL as soon as the haystack ends inside a partial match: every later start has even less haystack left.
  - A one-byte needle is `strchr`.
  - (The old code also worked out `s1 + l1 - l2` before `s1` when the needle was the longer, which is undefined behaviour; that has gone.)
- **`strrchr`:**
  - It works a word at a time with C5's exact zero-byte test.
  - A word with neither the terminator nor the byte is skipped.
  - A word with the byte records its last copy.
  - Only aligned words are read, never past the word that holds the terminator.
- **`strspn`, `strcspn`, `strpbrk`:**
  - The first 8 bytes are scanned the old way, because short spans are the common case and making the map costs about 90 instructions.
  - After that, each byte is one lookup in a 256-bit map of the set, made on the stack.
  - An empty set and a one-byte set are special-cased: `strcspn` with one byte is `__strchrnul`, called by its internal name because a program may define its own `strchrnul`; `strpbrk` with one byte is `strchr`.
- **`memmem`:** it jumps to each copy of the first byte with `memchr`, then compares the rest with `memcmp`.
- **Results are exactly the old ones** for every input, including high bytes and `strrchr` arguments outside 0-255.

**Performance.** Emulator instructions on the same line (old -> new):

| Call | Old | New |
|---|---|---|
| `strstr` found | 1833 | 302 |
| `strstr` not found | 2679 | 423 |
| `strstr` found early | 347 | 86 |
| `strrchr` | 851 | 404 |
| `strcspn`, 5-byte set | 1482 | 713 |
| `strcspn`, 1-byte set | 1098 | 267 |
| `strpbrk` | 1786 | 842 |
| `memmem` not found | 892 | 404 |
| `strspn`, span of 1 | 59 | 69 |

A span of 1 costs 10 instructions more, because of the checks for the special cases.

Pi 4, native RISC OS 5.31 (ns, old -> new):

| Call | Old | New |
|---|---|---|
| `strstr` found | 799 | 97 |
| `strstr` not found | 1163 | 117 |
| `strrchr` | 298 | 105 |
| `strcspn` | 447 | 206 |
| `strpbrk` | 510 | 227 |
| `memmem` | 190 | 117 |
| `strspn`, short | 17 | 19 |

**Verification.**
- **Peer-reviewed:** no defects found. The review's own harness made about 67 million checks: every short case, guard pages on both sides, and out-of-range `strrchr` arguments.
- **Host test `tests/host/search`** (10.4 million checks):
  - It compares the new functions against the old ones from git, linked with UnixLib's own `strchr`, `memchr` and `memcmp`.
  - Haystacks are random, up to 200 bytes, from small alphabets (so there are many near matches), at every alignment.
  - Needles and sets are up to 47 bytes, often taken from the haystack.
  - Each haystack is also tried ending at an inaccessible page.
  - `strrchr` is called with 0, high bytes, 0x161, -1 and INT_MAX.
- **Pi test `Search`** (`tests/riscos/srchtest.c`) runs the same comparison on the real processor (988,000 checks), and times old against new. It passed on the owner's Pi 4, natively, as did `Strings`.

### C9. `strncpy` a word at a time (`string/strncpy.c`) - commit `8101e73`

**Problem.** `strncpy` copied, and then padded with zeros, a byte at a time. It took 467 instructions for 64 bytes in the emulator, against 126 for `strcpy`.

**Change.**
- **Copying:** while source and destination have the same alignment, whole aligned words with no terminator are copied at once, using C5's exact zero-byte test. The rest is copied a byte at a time.
- **Padding:** the padding after the terminator is one `memset`.
- **Reads:** a source word is read only when at least 4 of the `N` bytes are left and it is aligned. So nothing is read outside the `N` bytes, nor past the aligned word that holds the terminator.
- **Results:** exactly the old ones, including the padding. Nothing is written past `N`.

**Performance.** Emulator instructions:

| Case | Old | New |
|---|---|---|
| 64 bytes | 467 | 211 |
| a short string padded to 64 | 95 | 100 |
| 8 bytes, unaligned | 75 | 83 |

**Verification.**
- **Peer-reviewed.**
- **Host test `tests/host/search`** compares it with the old one: every pair of alignments, strings of 0-40 bytes, `N` of 0-48, and the whole destination including bytes past `N`. It also tries an unterminated source whose `N` bytes end at an inaccessible page. 10.8 million checks in all, together with C8's.

### C10. Copies of up to 32 bytes in a few instructions (`string/_memcpymove-v7l.s`) - commit `84ab22a`

**Problem.** `memcpy` and `memmove` of a few bytes went through the general code. It saves registers (a PUSH and a VPUSH), works out alignments and preloads before copying anything. Emulator instructions: 74 for a 16-byte `memcpy`, 66 for 4 bytes, 52 for a 16-byte `memmove`. Small copies are most copies: struct assignments, GLib, the string and buffer code of every port.

**Change.** A new `copy_small`, used by `memcpy` and `memmove` for N <= 32 (and so by `bcopy` and `mempcpy`):
- **16-32 bytes:** the first and last 16 bytes with two `VLD1.8`s, then two `VST1.8`s. They overlap when N < 32.
- **8-15 bytes:** the same with 8-byte ones.
- **0-7 bytes:** a byte at a time, forwards or backwards, whichever is safe.
- **Overlap (`memmove`):** every byte is loaded before any is stored, so the blocks may overlap.
- **Alignment:** `VLD1.8`/`VST1.8` work at any address, with alignment exceptions on or off.
- **First touch (M3):** both blocks' first and last bytes are loaded from ARM code first. rc2's first build left this out. On the Pi, `FirstTouch` died in SVC mode on a 16-byte copy to offset 0xFFD of a page, the store running into a stack page ARMEABISupport hadn't mapped yet.
- **Registers:** d0-d3, ip and a2-a4, all free for a called function; `a1` is returned unchanged.
- **Every processor RISC OS 5 runs EABI programs on has NEON**, as the existing copy loops already assume.

**Performance.** Emulator instructions:

| Case | Old | New |
|---|---|---|
| `memcpy` 16 bytes | 74 | 30 |
| `memcpy` 4 bytes | 66 | 35 |
| `memmove` 16 bytes | 52 | 30 |

On the Pi 4 (Pi test `Scan`), a 16-byte `memcpy` takes 7 ns, against 39 ns with 5.0.3.13-rc1.

**Verification.**
- **Peer-reviewed twice** (the second time the first-touch fix).
- **Emulator `tests/emu/memtouch_test.py`:** 14116 checks, 0 failed.
- **Pi test `Scan` (new):** copies of 0-40 bytes at every alignment of both blocks and every overlap, compared with a byte loop.
- **Pi test `FirstTouch`:** new cases of 8, 20 and 32 bytes, into a fresh page and running into one from the page before.

### C11. `memchr` and `memcmp` on long blocks with NEON, when there is NEON (`string/memchr.c`, `memcmp.c`, new `string/_neonscan-v7l.s`, `string/neon.c`, `incl-local/internal/neon.h`) - commit `3a9c8b4`

**Problem.** `memchr` and `memcmp` went a word at a time (C3, C5). On long blocks NEON can do 16 or 32 bytes per step.

**Change.**
- **Checking for NEON:** `VFPSupport_Features` at the first long call. The result is kept in `__ul_neon_state`, so the SWI runs once. With no NEON, or no VFPSupport, the word code is used as before.
- **`memchr` (N >= 96):** bytes up to a 32-byte boundary, then 32-byte aligned blocks with `VCEQ`; the block that holds the byte is then searched a byte at a time.
  - It reads nothing from a page past the one holding the match. An aligned block never crosses a page, and it goes a page at a time.
  - So `memchr` may still be given an N larger than the object.
- **`memcmp` (N >= 64):** 16-byte chunks of both blocks at any alignment, with `VEOR`. The chunk that differs, and the tail, are done by the old code, so the sign of the result is unchanged.
- **First touch (M3):** before the NEON loop reads a stretch, a byte of each page in it is loaded from ARM code. For `memchr` a stretch is a page. For `memcmp` it runs to the nearer page boundary of the two blocks, rounded up to whole chunks, so no page is touched more than 15 bytes past what has been compared. rc2's first build had no touches. The review of the fix asked for the shorter `memcmp` stretches: the first version touched up to 4 KB ahead.
- **Short calls cost no more:** the NEON parts are separate functions, reached by a tail call, so a short `memchr` or `memcmp` sets up no larger stack frame than before (the review of the fix found a 6-register push and a stack probe on every call).
- **Unchanged:** short blocks; programs built for SCL; the results.

**Performance.** Pi 4, Pi test `Scan`, against 5.0.3.13-rc1:

| Case | rc1 | rc2 |
|---|---|---|
| `memchr`, 1000 bytes | 497 ns | 217 ns |
| `memcmp`, 1000 bytes, different alignments | 1139 ns | 282 ns |

Short calls are unchanged or a little faster (`Strings`: a short `memchr` 40 ns).

**Verification.**
- **Peer-reviewed twice.** The first review found the SCL build would have referred to the EABI-only code; it is now guarded. The second reviewed the first-touch fix.
- **Emulator `tests/emu/neonscan_test.py` (new):** `memchr` and `memcmp` of 0-600 bytes at every alignment, with the byte or the difference at each place, with NEON and with `__ul_neon_state = -1`. 3108 checks, 0 failed.
- **Pi test `Scan`:** the same cases on the Pi, with and without NEON.
- **Pi test `FirstTouch`:** `memchr` and `memcmp` of 96 bytes to 9000 reading fresh pages, from a page's start and running into one, and a block of fresh pages compared with itself so the NEON loop reads every page.

### Q1. ARMEABISupport's fds with 1.05 and 1.07+: shared memory, shared files (`sys/mman-armeabi.c`, `unix/ul_close.c`, `ul_read.c`, `ul_write.c`, `ul_lseek.c`, `ul_isatty.c`, `ul_open.c`, `fstat.c`, `sync.c`, `truncate.c`, `fcntl.c`, `dup2.c`, `incl-local/internal/fd.h`, `swiparams.h`, `include/fcntl.h`, `swis.h`, `unixlib/buildoptions.h`, `signal/post.c`)

**Problem.** ARMEABISupport 1.07 and 1.08 (Lee Noar; 1.05 is in GCCSDK)
changed how it gives out fds:
- In 1.05, a `shm_open` fd is a pointer. UnixLib recognises it by its
  value (`IS_SHM_FD`) and closes and dups it with ShmOp reasons 2 and 3.
- In 1.07 and later, all its fds are numbered from 1000 (shared memory,
  and "shared files" opened with a new `O_SHAREDFILE` flag) and are worked
  on with a new SWI, `ARMEABISupport_FdOp`. ShmOp reason 2 became DUP and
  CLOSE went.
- So with 1.08 loaded, our UnixLib (like GCCSDK's) took a shared memory fd
  for a closed UnixLib fd: `close`, `dup` and `ftruncate` failed with
  EBADF (the fd was never released), and `mmap` treated it as a file and
  failed.

Lee's GCCSDK UnixLib change of 2026-11-01 (github.com/leno278/gccsdk,
branch `armeabisupport-unixlib-update`, `3a88286f`) moves UnixLib to the
new interface, but needs 1.07 or later: with 1.05 every bad-fd error
becomes "SWI not known" and shared memory stops working.

**Change.** Lee's change reimplemented so that both versions work.
- `__armeabi_have_fdop()` asks once, with FdOp VALIDATE of fd -1: FdOp's
  own answers (EBADF, or "process not known" before the program has
  registered) mean 1.07 or later; anything else ("SWI not known") means
  1.05, or no ARMEABISupport.
- Wherever a function finds an fd that isn't UnixLib's (`BADF`), it calls a
  helper in `sys/mman-armeabi.c`. With 1.07 and later the helper uses FdOp;
  with 1.05 it does exactly what UnixLib did before (ShmOp 2 and 3 for
  pointer fds, `ftruncate` a no-op, `fcntl` as before, otherwise EBADF).
  UnixLib's own fds (0 to 255) never reach ARMEABISupport.
  - `close`, `read`, `write`, `lseek`, `lseek64` (32-bit positions, else
    EOVERFLOW), `fstat` (GETINFO), `fsync`/`fdatasync`, `ftruncate`.
  - `fcntl`: `F_DUPFD` (the lowest free number from its argument, with DUP
    or DUP2), `F_GETFD`/`F_SETFD` (close-on-exec, with UnixLib's 0/1
    values), `F_GETLK`, `F_SETLK`; `F_SETLKW` doesn't wait (it is
    `F_SETLK`); the others validate the fd and do nothing.
  - `dup2` to another number from 1000 (FdOp DUP2); to a UnixLib number,
    EINVAL before anything is closed.
  - `mmap`: shared memory is mapped by ARMEABISupport; a shared file is
    read in through `read`, as a UnixLib file is. `munmap` leaves the
    write-back of a shared file to ARMEABISupport. `msync` of a shared file
    is MMapOp MSYNC; of shared memory, 0 (1.08's msync only takes files).
  - `open` with `O_SHAREDFILE` (new in `<fcntl.h>`, 0x40000): FileOp OPEN
    on 1.07 and later; an ordinary open with 1.05.
  - New SWI names in `<swis.h>`; new constants; `abort_ERROR_UNHANDLED`'s
    message; `buildoptions.h`'s `___ARM_EABI__` typo fixed. As in Lee's
    change.
- Fixed against Lee's version:
  - `msync` called FdOp with an MMapOp reason (7, which is FdOp GETLOCK);
  - `mmap` ignored a VALIDATE error and tested an uninitialised type;
  - `munmap` used GET_INFO's outputs after an error;
  - `F_GETFD` ignored errors;
  - `F_GETLK` had the SWI write ints into `struct flock`'s `short` fields.

**Two behaviour changes for every ARMEABISupport version.**
- `isatty()` of a bad fd returns 0 with errno EBADF, as POSIX says. It
  returned -1, which callers took as "a terminal".
- `mmap` with `MAP_ANON` ignores `fd`. It used to read data from it if it
  was an open UnixLib fd, and failed if it was a closed one.

**Verification.** Peer-reviewed in two rounds. New emulator test
`tests/emu/fdop_test.py` (72 checks): the real library functions run in
Unicorn with ARMEABISupport faked as 1.05 and as 1.08, including an
unregistered program, a UnixLib fd that must stay local, `struct flock`
guard words, file positions around `mmap`, `dup2`/`F_DUPFD`, and EBADF for
unknown fds with both versions. Only the objects of the changed files
differ from 5.0.3.6. New Pi test `Shm`: passes on RISC OS on Linux
(5.31-18, ARMEABISupport 1.08) in the shared build (5.0.3.7-rc2,
ROL-Testbed, 2026-11-06). Not run on native RISC OS 5. Credit:
Lee Noar, whose change and ARMEABISupport 1.08 this follows (UnixLib's
licence).

### Q2. fstat and fsync of ARMEABISupport 1.08 shared memory; an FdOp trace build (`sys/mman-armeabi.c`, `incl-local/internal/fd.h`) - commit `a317b09`

**The problem.** In ARMEABISupport 1.07/1.08, FdOp GETINFO, FSYNC, SEEK,
READ, WRITE and the lock reasons are for files only: for shared memory and
IPC channels they give EINVAL (`fdtable.c`). Q1 passed `fstat` and `fsync`
straight to FdOp, so `fstat` of a `shm_open` fd failed with EINVAL. Found
by ROL-Testbed with Iris 1.039 (Pi test `Shm`). Q1's emulator fake
answered GETINFO for shared memory, so it didn't show.

**The fix (1.07 and later only; 1.05 is unchanged).**
- `fstat` asks FdOp VALIDATE for the type. A shared file still uses
  GETINFO. Shared memory is described by UnixLib: a regular file, owner
  read and write (`S_IFREG | 0600`, as Linux gives), `st_size` the length
  this program last gave `ftruncate` for that fd (or the fd it was
  duplicated from), otherwise 0. An IPC channel is a FIFO
  (`S_IFIFO | 0600`, size 0). `st_ino` is the fd, `st_dev` DEV_CUSTOM.
- ARMEABISupport keeps no size for shared memory (its `ftruncate` of shared
  memory does nothing; `mmap` sets the size), so the lengths are kept in a
  16-slot table in the library: set by `ftruncate`, copied by `dup`,
  `F_DUPFD` and `dup2`, cleared by `close` and by a `shm_open` that returns
  the number. A free slot is used first, then the oldest. Another program
  that opens the same object sees size 0.
- `fsync` of shared memory returns 0 (as on Linux); of an IPC channel,
  EINVAL (as for a pipe).
- `ftruncate` to a negative length is EINVAL for these fds.

**A diagnostic build.** With `-D__UNIXLIB_FDOP_TRACE=1` in CFLAGS (never a
release), each FdOp call on these fds that fails writes one line to
stderr: the helper, the fd, the error number and message, and the address
`close`, `read`, `fstat`, `mmap`, `msync` etc. were called from (kept in
`__armeabi_fd_caller`, set by macros in `internal/fd.h`; one variable, not
per thread). A VALIDATE failure is reported only for fds from 1000.
Without the option the code is the same as before.

**Verification.** Peer-reviewed; its findings taken (1.05 left as it was,
free slots first, negative lengths, trace noise). The emulator fake now
rejects the file-only reasons for shared memory and IPC as 1.08 does; 84
checks (new: `fstat` size and mode for shared memory and IPC, a dup's
size, EBADF after close, a size kept past 20 short-lived objects, `fsync`,
negative `ftruncate`, 1.05 unchanged). The trace build was run through the
same test and its lines checked. Pi test `Shm` checks `fstat` (a regular
file of 8192 bytes) and `fsync` with 1.07 and later: both pass on RISC OS
on Linux with ARMEABISupport 1.08 (5.0.3.7-rc2, ROL-Testbed, 2026-11-06);
the trace build logged no failing FdOp call while Iris 1.039 ran.

### J1. Mixed linking: a dynamically linked program with the static library (`sys/_syslib.s`, `signal/_signal.s`, `signal/post.c`, `sys/exec.c`, `incl-local/internal/unix.h`) - commit `5d3e3ac`

**What it's for.** riscos-crossdev's "mixed" programs: UnixLib (and
libstdc++/libgcc) linked into the program from the static libraries, the
other libraries as shared objects loaded by SOManager. The program is
linked dynamically (interpreter `ld-riscos/so/2`), so its start comes from
the dynamic loader, which passes crt0 (unchanged) the start of free memory
and the shared libraries' initialisation and finalisation functions.
GCCSDK's shared (PIC) UnixLib used them; the static library didn't, so its
heap overlaid the libraries' data, their constructors didn't run and SUL
never deregistered the SOManager client. Prototyped by riscos-crossdev
(`claude/crossdev-mixed-linking-prototype.md`; MixTest, 10 tests passed
on RISC OS on Linux); reimplemented here.

**How a dynamic link is recognised.** The linker defines `_DYNAMIC` only
in a dynamically linked executable. The static library refers to it
weakly (`.weak _DYNAMIC`; in C `__ul_dynamic()`, `internal/unix.h`, under
a C alias because `<sys/elf.h>` declares `_DYNAMIC` with another type). In
an ordinary static program it is 0 and every new path is skipped, so such
programs behave exactly as before (crt0's values are register garbage
there and are never read). The PIC library is unchanged.

**What changes when `_DYNAMIC` is set (non-PIC library only).**
- `__main`: `rwlomem` (and so `rwbreak` and `stack_limit`) is raised to
  crt0's free-memory value; `CRT1_LIB_INIT` is called after `__unixinit`
  and `CRT1_LIB_FINI` registered with `atexit`, as the PIC code does; the
  SUL process status gets `IS_DYNAMIC`, so SUL deregisters the SOManager
  client at exit (`module/sul.s` unchanged).
- `__exit_with_error_num` and `execve` (child of no UnixLib parent) call
  `SOM_DeregisterClient`, as in the PIC library.
- `__h_cback`: the check that skips callbacks whose PC is above the
  application limit is skipped, as in the PIC library (shared libraries'
  code is in SOManager's area). Without this, signals and thread
  switching would stall while the program runs library code.
- `sigsetup`: a handler is accepted if `__valid_address` passes; the
  program-code range check applies only to static programs.
- The EABI backtrace names the library and offset (`SOM_Location`).
- `__funcall` (PARANOID builds only) allows addresses above application
  space.

**Not here.** C++ exceptions thrown across the program/library boundary
need a `__gnu_Unwind_Find_exidx` in the program that knows the libraries'
exception tables. libgcc refers to it weakly, so a definition in
`libunixlib.a` would never be linked; it stays with the link recipe
(riscos-crossdev's `mixed_exidx.c`).

**Verification.** Peer-reviewed (its finding, the `__h_cback` check, is
fixed). Only `_syslib.o`, `_signal.o`, `post.o` and `exec.o` differ in
code from 5.0.3.7-rc3. A static program's `_DYNAMIC` words are 0; a mixed
test link (static `libunixlib.a`, a shared library) with the
shared-capable toolchain resolves them, needs no `libunixlib.so`, and
exports what the library uses. Emulator tests (fdop 84, swi 22, heap 42,
itimer, ticker 211) and `make check` pass; the shared library still
passes the ABI check.

**Run on RISC OS (5.0.3.7-rc4, RISC OS on Linux, 2026-11-08 to 11-10).**
riscos-crossdev's MixTest relinked with rc4: all 12 tests pass (static
control; C library constructor, calls both ways, 16 MB heap beside the
library's data, threads; C++ objects, `std::string`, exceptions both
ways; a SIGALRM and a thread switch while the program runs library code)
in the QEMU kit (5.31-18, NativeSupport 0.33, ARMEABISupport 1.05) and on
the owner's machine (ARMEABISupport 1.08). Test 12 hangs with the
prototype's library and passes with rc4 (the `__h_cback` change).
riscos-gtk's Geany, mixed-linked against 26 shared libraries with
riscos-crossdev 1.11-test2, runs ("it all works perfectly"). On native
RISC OS 5, MixTest passes and riscos-gtk's mixed-linked L3afpad runs,
both while Iris was running (the owner, 2026-11-10). Not exercised:
Escape inside a library, the `SOM_Location` backtrace, the `exec` and
start-up-error deregistration.

### Q3. mmap fills a mapping while it is writable (`sys/mman-armeabi.c`) - commit `895cf89`

**The problem.** Found by the Web Browser project (Strada 0.0.0.14, JIT
on, Pi 4, native RISC OS 5.31, ARMEABISupport 1.08): "abort on data
transfer" in `memset` called from `__mmap_offset32`. JavaScriptCore maps
guard pages `PROT_NONE` with `MAP_ANON` (often `MAP_FIXED` over its
reservation); UnixLib passed `PROT_NONE` to MMapOp MAP and then zeroed the
pages from USR mode, which 1.08 on hardware doesn't allow. Reading a file
into a `PROT_READ` mapping would fail the same way. Under RISC OS on Linux
the writes succeeded, so it only showed natively.

**The change.** When UnixLib fills the mapping itself (`MAP_ANON` zeroing,
or reading in a UnixLib file or an ARMEABISupport shared file), MAP is
asked for the protection plus `PROT_READ | PROT_WRITE`; after filling,
the protection asked for is set with MMapOp MAP at the mapping's own
address. Not PROTECT: ARMEABISupport records a block's protection only
through MAP (1.08's `armeabi_mmap_non_null_addr`), and munmap, msync and
mremap act on the recorded one, so with PROTECT a read-only file mapping
would have been written back at munmap (the review's finding). The
protection is also set back before the munmap on a read error. Shared
memory (not filled) is mapped as before. Also: `mprotect` of a bad
address returns -1 with errno EINVAL (it returned EINVAL). Follows the
Web Browser fork's W26.

**Verification.** Peer-reviewed (its findings, PROTECT not recording the
protection and the read-error path, are fixed). Emulator test: MAP with
read/write then MAP at the address with `PROT_NONE`; no second call for a
read/write mapping; `mprotect`'s error (90 checks). Pi test `Shm` adds a
`PROT_NONE` anonymous mapping and a `PROT_READ` file mapping (no abort,
contents, no write-back): passes on a Pi 4 with native RISC OS 5.31 and
ARMEABISupport 1.07 or later (2026-11-11).

### Q4. EBADF without a SWI for fds below 1000 (`sys/mman-armeabi.c`) - commit `70d8871`

**Problem.** Reported by ROL (2026-11-14, owner's Pi 4, RISC OS on Linux):
TORCS stalled while loading a track. A sampler showed ARMEABISupport
returning EBADF (&81DC2C) about 13,500 times a second: an fd call on a
descriptor that isn't UnixLib's, which Q1 passes to ARMEABISupport's
FdOp. Under RISC OS on Linux each module SWI is a trap, so a program
that keeps trying a bad fd pays for one every time; before Q1 such a
call returned EBADF at once.

**Change.** ARMEABISupport 1.07 and later number all their fds from 1000
(its `FDTABLE_BASE_FD`; files, shared memory, IPC channels, dups and fds
carried across exec alike), and FdOp itself refuses any lower number. So
when FdOp is in use, the helpers (`close`, `read`, `write`, `lseek`,
`fstat`, `fsync`, `ftruncate`, `fcntl`, `isatty`, and `dup2`'s check)
return EBADF for an fd below 1000 (negative, or a UnixLib number that
isn't open) without a SWI. The FdOp detection still happens on the first
call.

**Compatibility.** The same results as before: -1 with EBADF (`isatty` 0
with EBADF), and EINVAL still comes first for a negative `ftruncate`
length, an unknown `fcntl` command and `F_DUPFD`'s negative lowest. The
only difference is that `_kernel_last_oserror` isn't set to the module's
EBADF error for these calls, as before Q1. 1.05 is unchanged. Fds from
1000 still go to ARMEABISupport: if TORCS's bad fd is one of those (a
closed shared-memory or shared file fd), Q4 doesn't make it cheaper, and
the trace build will tell.

**Verification.** Peer-reviewed against ARMEABISupport 1.08's source (the
review kept the EINVAL order for `ftruncate` and `fcntl`). Emulator test
`fdop_test`, 220 checks (new: fds 5, 999 and -1 through all nine calls
fail with EBADF and make no SWI; fd 1000 still asks ARMEABISupport; a
first call on a bad fd still detects FdOp; `ftruncate (5, -1)` stays
EINVAL). The trace build (`TRACE=yes`) still reports these calls, with
"not an fd (below 1000, no SWI)". On the owner's Pi 4 under RISC OS on
Linux, TORCS relinked with 5.0.3.10-rc1 loads its tracks without the
stall (2026-11-14).

### Z1. `__pthread_vfp_reclaim`: VFP after Wimp_Poll in Thumb programs (`pthread/pthinit.c`, `include/unixlib/local.h`) - commit `08022c3`

**The problem.** Found by the Web Browser project: on a Pi 4 (native
RISC OS 5.31) Strada, built as Thumb-2 code, stopped with "Illegal
Instruction" at the first VFP instruction after Wimp_Poll returned. New
Pi test VFPPoll (`4591707`) settled the cause. It starts 50 short-lived
UnixLib tasks and polls 250 times, reading `VFPSupport_ActiveContext`
after every return:
- ARM build, with and without a second thread: its own context every
  time (300/300), no other and never none. So the Wimp does switch
  UnixLib's contexts with the task (as the PRM says, whatever the
  application-space flag, which only says where the buffer is), and
  `sul_exit` turning VFP off doesn't reach other tasks.
- Thumb build: also its own context every time, but after 295 of the 300
  returns the 16-bit store just before the first VFP instruction was
  executed a second time (it wrote the "own" count into the "another"
  count). The Wimp gives the context back lazily; the first VFP
  instruction traps to VFPSupport, which restarts it at lr - 4: right for
  ARM, but for Thumb lr is the instruction + 2, so it restarts 2 bytes
  early. Landing in the middle of a 32-bit instruction gives Strada's
  Illegal Instruction. A VFPSupport bug (ROOL); ARM code isn't affected.

**The change.** A new function, `__pthread_vfp_reclaim (void)` (declared
in `<unixlib/local.h>`; the name the Web Browser's fork already uses,
W25): `VFPSupport_ChangeContext` with the running thread's context (the
main context before any thread exists), not lazily. It is ARM code. A
program built as Thumb calls it straight after Wimp_Poll, Wimp_PollIdle
or Wimp_StartTask returns, before any floating point; then no lazy trap
happens. Nothing calls it automatically (UnixLib doesn't wrap Wimp_Poll);
ARM programs don't need it. No other code changes. libtool 9:0:4.

**Verification.** By reading and disassembly (ARM, no VFP, one SWI).
New Pi tests VFPPollTR and VFPPollTRThr (the Thumb build calling it) pass
on a Pi 4 with native RISC OS 5.31 (5.0.3.8-rc1, 2026-11-11): own context
300 of 300, another 0, none 0.

### Z2. The main thread's VFP context before the heap goes (`unix/unix.c`, `sys/exec.c`, `pthread/pthinit.c`, `internal/unix.h`, `vscript`) - commit `65537e1`

Other threads' VFP contexts are in the heap, and VFPSupport may save into
an active context's memory at any time, so at exit and exec the running
context could be written after the heap's dynamic area had gone.
`__exit_status` and `execve` now make the main thread's context (on its
stack) the active one before `__dynamic_area_exit`; SharedUnixLibrary's
`sul_exit` still switches VFP off at the very end. Not "none", because the
C code still to run is built for VFP. From riscos-unixlib-web (the web browser's private copy of this library), where it has run in the WebKit port on the owner's Pi 4 since W18. A vfork child that exits
switches to the parent's main context, which SharedUnixLibrary saves and
the parent takes back (`sys/_vfork.s`). **Verification.** Peer-reviewed;
in every UnixLib program the browser starts.

### R1. Inline SWI wrappers: every register and memory the SWI changes - commit `c98c781`

**Problem.** UnixLib calls many SWIs through small inline functions that put
arguments in registers with `register ... __asm ("rN")` variables. GCC
assumes that any register not listed as an output or clobber keeps its
value across the SWI, and that memory isn't read or written unless it is
told so. Several wrappers left out registers the SWI changes:

- `Territory_ConvertDateAndTime` (`time/stdtime.c`) returns R2 = bytes left
  in the buffer, but R2 (the buffer) was an input only.

**Evidence.** Warzone 2100 2.3.9-10 aborted at start-up on one Pi 4 in
`strlen` at &27, called with the result of `ctime()`. In the linked
program, `__standard_time` loaded the buffer into R2, called the SWI, and
returned R2. The static buffer is 64 bytes and the date string with its
terminator is 25, so R2 came back as 39 = &27. With a caller's 26-byte
buffer (`ctime_r`, `asctime_r`) it returned 1. Whether reading near address
0 aborts depends on the machine, which is why it crashed on one Pi and not
another.

**Change.** 69 inline SWI wrappers were checked against the PRM (not the
18 in `sound/DRender.h`; see the follow-up below):
- `Territory_ConvertDateAndTime`: R2 is an output ("+r"). R3 and R4 are
  treated the same way rather than assumed preserved.
- `OS_GBPB` 2 and 4 (`internal/os.h`): R2 returns the address after the
  last byte transferred, so it is an output. The write also reads memory.
- `OS_GetEnv` (`stdio/err.c`, SharedCLibrary build): R1 and R2 are outputs.
- SharedCLibrary `gethostbyname`: R0 (status) and R1 (the hostent) are
  outputs. As far as the compiler knew they were never set. It now
  returns NULL on failure, as POSIX says; before, it returned whatever was
  in R1.
- Wrappers that pass pointers to SWIs that read or write memory list
  `"memory"`: file names and buffers in `internal/os.h`, all the Socket
  SWIs, `iconv`, `OS_ReadVarVal` and `OS_SetVarVal`. Otherwise GCC may
  move a store to a buffer after the SWI that reads it, or keep a value in
  a register that the SWI has overwritten in memory.
- Both wrapper headers now state the rule in a comment.
- Follow-up (5.0.3.1-rc2, after the review): wrappers that gave R0 as an
  input only, although an X SWI returns its error pointer in R0, now give
  it as input and output (`"+r"`): `OS_ReadVarVal`/`OS_SetVarVal` in
  `common/env.c`, the eleven Socket wrappers in `incl-local/sys/socket.h`
  with no other R0 output, and SharedCLibrary `getservbyname`/
  `getservbyport`. The four `sound/DRender.h` calls that pass a sample
  buffer list `"memory"`. The registers the other DigitalRenderer SWIs
  return have not been checked against its documentation.

**Why this way.** The wrappers stay as they are, with only their register
and clobber lists corrected. Rewriting them with `_swix` would change far
more code.

**Effect.**
- `ctime`, `ctime_r`, `asctime` and `asctime_r` return their buffer.
- The OS_GBPB and OS_GetEnv mistakes were latent: nothing in the 5.0.2
  build used the stale registers.
- No interface changes: the library exports exactly the same 2160
  symbols as 5.0.2, and `tests/abi/check.sh` passes.
- Machine code changed only in `stdtime.o` and `dev.o`, plus register
  allocation in `rename.o`, `tty.o`, `vfork.o` and `symlink.o` (a value
  reloaded from memory after a SWI instead of kept in a register).

**Verification.** `tests/emu/swi_test.py` links the library and runs
`__standard_time` in the Unicorn emulator, with a fake
Territory_ConvertDateAndTime that returns R2 = bytes left and changes R3
and R4. It checks the returned pointer and the text, for both a caller's
buffer and the static buffer. Against the unfixed library it fails, with
`ctime` returning &27, as in Warzone's crash. The SharedCLibrary files were
compiled by hand with `-mlibscl`. Not yet run on RISC OS.

**Upstream status.** Not reported. The same wrappers are in GCCSDK.

### R2. `read()` into a stack buffer maps the pages first (`unix/dev.c`) - commit `6b1c53a`

**Problem.** For EABI programs, ARMEABISupport gives each stack a dynamic
area whose pages are mapped in by its abort handler when first touched. A
SWI that writes into a stack page nobody has touched yet aborts in SVC
mode, and the program dies.

**Evidence.**
- Warzone 2100 2.3.9-7 died on one Pi 4 with "Fatal signal received: EMT
  trap", just after fontconfig wrote its cache. fontconfig `read()`s into
  stack buffers (`char buf[BUFSIZ]` in `fcxml.c`, an `FcCache` in
  `fccache.c`). It depends on how deep the stack had been used before, so
  it happened on one machine and not another.
- GCCSDK's own fontconfig port works around the same thing with a
  `memset` before the `read()`: "the read below causes a stack page fault
  from SVC mode when a SWI (probably OS_GBPB) is used to read a file to the
  stack" (`autobuilder/libraries/fontconfig/src.fcxml.c.p`, 2021).
- ARMEABISupport's source (GCCSDK `gcc4/riscos/armeabisupport`): the stack
  abort handler maps whatever page the fault address is in, whether the
  access was a read or a write.

**Change.** `__fsread` (which serves `read`, `readv`, and `fread` through
`read`) calls a new `touch_stack_pages` before OS_GBPB:
1. `ARMEABISupport_StackOp` 2 says whether the buffer is in a stack, and 3
   gives the stack's bounds. (Until 5.0.3.1-rc1 a buffer below the current
   frame was skipped without asking; that missed a buffer in another
   thread's stack lying below this one, so every buffer is asked about
   now.)
2. One byte of each page of the part of the buffer that lies between the
   stack's base (above its guard pages) and top is read, from USR mode, so
   the abort handler maps it.

EABI builds only.

**Why this way.**
- *Only reading, not writing (GCCSDK's `memset`):* the abort handler maps
  the page either way, and reading can't change the caller's data or race
  with another thread.
- *Only stack pages:* a caller may pass a buffer larger than the memory
  behind it and rely on the file being short. Touching every page of such
  a buffer could fault where the SWI wouldn't have written. Every page
  between a stack's base and top belongs to that stack, so touching those
  is always safe.
- *In the library rather than in each program:* every program gets it,
  and fontconfig, PhysFS, expat and SDL all `read()` into buffers.

**Effect.** For a heap buffer, one extra SWI (StackOp 2, which fails) per
`read()` on a RISC OS file. For a stack buffer, two SWIs and one load per
page. A zero-length read costs nothing extra.

**Verification.** `tests/emu/swi_test.py` makes the fake OS_GBPB fail if it
writes into a page of a fake stack that no USR-mode access has touched,
and checks:
- a 3-page buffer spanning 4 pages is fully touched before the SWI, and
  only those pages;
- the guard page isn't touched;
- a heap buffer isn't touched, and only StackOp 2 is called for it;
- a buffer in a stack below the current stack pointer (another thread's)
  is touched too;
- a zero-length read calls no StackOp;
- the data arrives.

Against the unfixed library, no page is touched and the checks fail. Not
yet run on RISC OS: Chris Gransden's machine is where the crash was seen.

**Not covered.** Other SWIs that write into caller buffers can hit the
same problem if the buffer is on the stack: Socket_Recv and the other
Socket reads, OS_File loads, OS_Args/OS_FSControl results, and `readlink`.
See section 8.

---

### R3. Start-up: an error from ARMEABISupport_StackOp is no stack (`sys/_syslib.s`) - commit `2b5f555`

Start-up read the new stack's address from R2 without looking at the V
flag, so an error left R2's input value as the "stack". Now an error is
ERR_NO_STACK, as a zero address was. From riscos-unixlib-web (the web browser's private copy of this library), where it has run in the WebKit port on the owner's Pi 4 since W19. **Verification.**
Peer-reviewed.

### G1. Group and password lookups: `*result` and return values (`grp/getgrgid_r.c`, `grp/getgrnam_r.c`, `pwd/getpwuid_r.c`, `pwd/getpwnam_r.c`, `pwd/getlogin.c`, `termios/cuserid.c`)

**Problem.** Reported by the GTK port (2026-10-18): Gnumeric's File >
Properties showed rubbish for the group on the Pi.
- On failure, or when there was no such entry, the four functions
  returned -1 and left `*result` unset. POSIX says `*result` is then NULL
  and the return value is 0 ("not found") or an error number.
- GLib (`gio/glocalfileinfo.c`), like most callers, checks `*result`, so
  it read an uninitialised pointer. RISC OS has no `/etc/group`, so every
  group lookup did this.
- Found while fixing it: when `/etc/passwd` exists, `getpwnam_r` copied
  `pw_passwd` to the start of the caller's buffer. That's where the entry's
  `pw_name` is, so it overwrote the name it had just found, and the
  padding cleared the other fields.

**Change.**
- `*result` is set to NULL on entry, and points at the caller's struct
  only when an entry is returned.
- The return value is 0 (found, or no such entry), or an error number:
  - `EINVAL`: a NULL struct or buffer. `getpwuid_r` now checks the buffer
    too.
  - `ERANGE`: a line filled the buffer, so a caller can try a bigger one.
  - `EIO`: a read error, or a line the reader can't take (a NUL in it).
    That isn't `ERANGE`, which a caller retrying with ever bigger buffers
    would never get past.
  - fopen's error, other than `ENOENT`, for the group file.
- With no `/etc/group`: no entries (0 and NULL). With no `/etc/passwd`:
  the default entry, as before. `getpwuid_r` now points `*result` at the
  caller's struct (it pointed at the static default), and gives `ERANGE`
  if the buffer is too small for it.
- `getpwnam_r` no longer makes the copy. The default entry's strings are
  static, so nothing needed it.
- `getlogin` and `cuserid`, the only callers in the library, also treat 0
  with a NULL result as "no such user".

**Compatibility.** "Not found" now returns 0 instead of -1. Code that
looks only at the return value and then reads its own struct would read
an unset struct. Such code is already broken on Linux, where this is how
glibc behaves, and ported code (GLib, libgfortran) checks `*result`.

**Verification.** `tests/host/getpwgr` (18 checks) builds the real files
for the PC, with `/etc/group` and `/etc/passwd` redirected to files the
test writes. It covers found, not found, no file, a buffer too small, a
NUL in a line and NULL arguments, and that `getpwnam_r` keeps the name.
The old code fails 12 of the first 16. Peer-reviewed; the review's one
finding (the NUL case gave `ERANGE`) is fixed. Not yet run on RISC OS.

### U1. A run of leading slashes is one `/` (`common/riscosify.c`)

**Problem.** Reported by the GTK port (2026-10-17, from a Claws Mail
report). Claws Mail took only `file:` off a `file:///` URI, leaving
`///RAM::RamDisc0.$/Textfile.txt`. On Unix, any run of leading slashes
means `/`. `__riscosify` skipped one slash, so the rest of the name went
down the plain Unix path branch and became `$.RAM__RamDisc0/_.Textfile/txt`,
which doesn't exist.

**Change.** In `__riscosify`'s branch for names starting with `/`, the
whole run of slashes is skipped, not just the first. POSIX lets exactly
two leading slashes mean something implementation-defined, but they mean
nothing else here.

**Compatibility.** Plain Unix paths are unchanged: that branch already
canonicalised the whole name. Only names whose first part after the
slashes is a filing system (`RAM::`), path variable (`gcc:`), system
variable (`<GCC$Dir>`) or special field (`#`) change, and their old
results were mangled names that couldn't have worked. `__riscosify_std`
and the SharedCLibrary and loader builds all go through `__riscosify`, so
they get the fix too. (The review noted that `unix/dev.c` still matches
`/dev/` on the raw name, so `//dev/null` opens RISC OS `null:` rather than
UnixLib's own null device. That's unchanged.)

**Verification.** `tests/host/riscosify` (18 vectors) builds the real
`riscosify.c` for the PC, with every SWI failing (no special directories,
no MimeMap, no files). The examples in `riscosify.c`'s own comments give
the same results as before. Of the 9 leading-slash cases, the old code
fails 6. Peer-reviewed: no findings. Not yet run on RISC OS.

## 3. Sound (`/dev/dsp`, `/dev/midi`)


### U2. The command line is copied at start-up (`sys/_syslib.s`, `vscript`) - commit `5203bbd`

**Problem.** Reported by Multicore. Twice in about 40 runs, FFmpeg stopped at start-up with "Cannot open @ for I/O redirection". It was run from an Obey file in a TaskWindow, with `2>file` on the command line, and once without MWC.

**Cause.** `__main` kept the pointer `OS_GetEnv` returns, and `__unixinit` read the string through it much later: after creating the heap's dynamic area, reading system variables and other SWIs. The string is the OS's, not the program's. Another task's command can replace it in between, for example while this one is in a TaskWindow.

**Change.** `__main` copies the string into `__ul_cli_copy` (1 KB, in the library's own zero-initialised memory) straight after `OS_GetEnv`, up to the first control character, and uses the copy everywhere. The DDEUtils extension is read as before.

**Verification.** Every Pi test since runs with `>>file 2>&1` on its command line: they all start and redirect correctly. The race itself is rare and wasn't reproduced.
### S1. Exiting stopped other programs' sound (`sound/dsp.c`) - commit `59fa9a5`

**Problem.** `_exit()` calls `__dsp_exit()` in every UnixLib program, and it
deactivated DigitalRenderer whether or not the program had played anything.
Opening `/dev/dsp`, or any ioctl on it, also deactivated and reconfigured
DigitalRenderer, even when another program owned it.

**Evidence.** Quitting any UnixLib program cut off the sound of another
program playing through `/dev/dsp`.

**Change.**
- `dsp.c` remembers whether this program activated DigitalRenderer. Exit and
  close only deactivate it then.
- Open and ioctls only record the settings.
- The buffer settings are applied when the program first writes. Only then is
  another program's session taken over (DigitalRenderer has one user at a
  time, as before).

**Verification.** Host test (`tests/host/dsp`, fake DigitalRenderer). Pi test
`ExitBug` (not yet run).

### S2. Default format (`sound/dsp.c`) - commit `4b1ab8f`

**Problem.** `__dspopen` set the format to 2, which is `AFMT_A_LAW`, not
`AFMT_S16_LE`. UnixLib's comment says the default is 16-bit.

**Evidence.** A program that wrote 16-bit samples without setting the format
had them played as 8-bit noise. Programs that set the format (SDL does) were
unaffected.

**Change.** The default is `AFMT_S16_LE`.

### S3. Output through SharedSoundBuffer / StreamManager (`sound/dsp.c`) - commit `e275d88`

**Problem.** DigitalRenderer serves one program at a time, at the rates the
hardware offers.

**Change.** When SharedSoundBuffer and StreamManager (John Duffell) are
loaded, `/dev/dsp` plays through them. These are the same SWIs RDPClient and
SDL2's RISC OS audio driver use. SharedSound mixes the stream with every
other program's sound and resamples any rate to the hardware rate.

- **Formats.** Everything written is converted to S16LE stereo: S16 LE/BE, U8,
  S8 and µ-law, mono or stereo, 4000-96000 Hz. Incomplete frames are kept
  for the next write.
- **Opening.** The stream opens on the first write (named after the program),
  and is paused until a fragment is queued.
- **Buffering.** The default is 8 fragments of 1024 frames (about 190 ms).
  `SETFRAGMENT` is honoured, from 20 ms to 2 s.
- **Writes.** Blocking writes wait for room. `O_NONBLOCK` writes take what
  fits, otherwise `EAGAIN`. A stream that stops playing for 2 s makes the
  write return short (or `EIO`) instead of hanging.
- **ioctls:** `SPEED`, `SETFMT`, `STEREO`, `CHANNELS`, `GETFMTS`, `GETBLKSIZE`,
  `SETFRAGMENT`, `GETOSPACE`, `GETODELAY`, `GETOPTR`, `SYNC`, `POST`,
  `RESET`/`HALT`, `GETCAPS`, `GET`/`SETTRIGGER`. Values are written back as
  OSS expects.
- **Closing.** `close()` lets queued sound finish (except with `O_NONBLOCK`).
  `_exit()` closes the stream at once.
- **Choosing the output.** `UnixLib$DSP=DigitalRenderer` forces the old path.
  `UnixLib$DSP=SharedSound` refuses to fall back: open fails with `ENODEV`.

**Why this way.** StreamManager copies each block into its own memory, so no
code runs from the program's memory under interrupts. Without the modules
nothing changes: DigitalRenderer is used, with S1.

**Getting the modules.** SharedSound is part of RISC OS. SharedSoundBuffer
and StreamManager come from `ssb.zip` on Andrew Sellors' RDPClient page,
https://orac.co.uk/software/rdpclient/rdpclient.html (merge its `!System`).
John Duffell's own site, now on the Internet Archive, has more details:
https://web.archive.org/web/20110920080106/http://www.duffell.riscos.me.uk/

**Verification.**
- `tests/host/dsp`: 124 checks against fake SharedSoundBuffer, StreamManager
  and DigitalRenderer modules.
- **Not yet run on RISC OS:** the Pi tests `Tone*`, `Mix` and `ExitBugSSB`.

### S4. Empty block when less than a frame is free (`sound/dsp.c`) - commit `9f04ddc`

A one-line fix to S3: a write never queues an empty block when less than a
frame of space is free.

### S5. `/dev/midi` (new `sound/midi.c`; `unix/dev.c`, `incl-local/internal/dev.h`, `common/__stat.c`, `unix/unix.c`, `vscript`) - commit `2d01327`

**Change.** A new device, `DEV_MIDI`, also available as `/dev/midi0` and
`/dev/midi00`. Programs write raw MIDI bytes and they play at once.

- **Where the bytes go.** To the MIDISynth module (`MIDISynth_Open`, `Write`,
  `Reset`, `Close`: a shared General MIDI software synth, proposed in
  `docs/MIDISYNTH-MODULE.md`). Otherwise to the RISC OS MIDI module
  (`MIDI_TxByte`, external or USB MIDI).
- **SWIs.** They are looked up by name, so no numbers are built in.
- **Choosing the output.** `UnixLib$MIDI=MIDISynth` or `UnixLib$MIDI=MIDI`
  allows only that one. With neither available, open fails with `ENODEV`.
- **Connections.** One connection per program, shared by its descriptors.
  The last close, or `_exit()` if the program never closed it, disconnects.
- **Stopping notes.** On disconnect, the synth module turns off that
  client's notes. On MIDI hardware, "all notes off" and "reset controllers"
  are sent on all 16 channels. `SNDCTL_SEQ_RESET` and `SNDCTL_SEQ_PANIC` do
  the same.
- **No MIDI input.**
- `stat` reports the device as a character device.

**Verification.**
- `tests/host/midi`: 20 checks.
- On a Pi without either module, the `MIDI` test gives `ENODEV`, as
  expected.
- Not yet played through a MIDI module on RISC OS.

### S6. A fork/vfork child's exit left the parent without sound (`sound/dsp.c`, `sound/midi.c`) - commit `401f52a`

**Problem.** `_exit()` calls `__dsp_exit` and `__midi_exit` in every
process. A fork()/vfork() child has a copy of, or shares, the parent's
variables, so its exit closed the parent's SharedSoundBuffer stream and
MIDISynth connection and stopped its DigitalRenderer session.

**Change.** Each records the process that opened the stream or connection
or activated DigitalRenderer (`getpid()`). In any other process the exit
functions do nothing. If a vfork child was the first to play on the
parent's descriptor, its exit closes its stream, but it leaves the
parent's open count alone. A child's descriptor closes never reach the device:
SUL increments the refcounts at fork.

### S7. A second open of `/dev/dsp` (`sound/dsp.c`) - commit `401f52a`

**Problem.** The device state is per program. A second `open` closed the
first descriptor's stream and reset its settings, and closing the second
set the back end to "none", so the first descriptor's next write went to
DigitalRenderer. SDL's device probing opens and closes the device like this.

**Change.** Further opens share the first one's stream and settings; only
the last close drains and closes the stream. A real OSS device would keep
separate settings per open, or return `EBUSY`. Sharing is the change least
likely to break a program that probes while it plays.

### S8. `SOUND_PCM_READ_*` (`sound/dsp.c`) - commit `401f52a`

**Problem.** Requests are matched on their low 16 bits, and
`SOUND_PCM_READ_RATE`, `READ_CHANNELS` and `READ_BITS` have the same low bits
as `SNDCTL_DSP_SPEED`, `CHANNELS` and `SETFMT`. `READ_RATE` with 0 set the
rate to 4000 Hz. On the old DigitalRenderer path a rate of 0 was ignored,
so this was a regression from S3.

**Change.** They are answered from the full request on both paths, without
changing anything. `<sys/soundcard.h>` encodes requests in one of two ways:
its own `_SIOR`, or `<sys/ioctl.h>`'s `_IOR` if that header was included
first. Both are accepted, here and for `SNDCTL_DSP_GETTRIGGER`.

A first version of this fix also special-cased `SNDCTL_DSP_PROFILE`. In the
second encoding, though, `GETODELAY` has the same value as `PROFILE`, so
that broke `GETODELAY` for such programs. The second review of the fixes
caught it, and the special case was removed.

### S9. DigitalRenderer taken over by another program (`sound/dsp.c`) - commit `401f52a`

**Problem.** S1's "only the program that started it stops it" didn't cover
a takeover. When program B took DigitalRenderer over from A, A still
believed it owned it: A's exit stopped B's sound, and A's next write pushed
samples into B's session.

**Change.** DigitalRenderer doesn't say who is using it, so a program that
activates it puts its pid in the system variable `UnixLib$DSPOwner`. It
only deactivates if the variable still holds its pid. The variable is
removed when the owner deactivates.

A program whose session was taken over, and which writes again while the
new owner is playing, streams into that session, as before. A first
version took the session back on every write, so two programs would fight
over it; the second review caught that. Once the other program has
stopped, the next write starts and claims a new session.

A program that doesn't set the variable can't be detected: one built with
an older UnixLib, or one not using UnixLib. After it takes over, the
variable still holds the first program's pid, and the first program stops
DigitalRenderer when it closes or exits, as it always did.

**Verification of S6-S9.** Host tests, with fakes for `getpid` and system
variables:
- dsp: 156 checks;
- midi: 24 checks.

They now use UnixLib's own `<sys/soundcard.h>`, so the RISC OS request
numbers are tested. Before, they picked up the PC's header.

Against the previous `dsp.c`:
- the second-open test hangs (the first descriptor ends up waiting on
  DigitalRenderer);
- 9 of the other new checks fail: `READ_RATE` gives 4000, the child's exit
  closes the stream, and the takeover cases.

Against the previous `midi.c`, the child's exit closes the parent's
connection. Not yet run on RISC OS.

---

### S10. `/dev/dsp` fragments, `GETOPTR` after `RESET`, the conversion buffer (`sound/dsp.c`) - commit `53e4add`

**Problem.** Found by the review.
- `SNDCTL_DSP_SETFRAGMENT` shifted 1 by the requested exponent before
  limiting it (undefined above 31), and a fragment could be bigger than
  the 2 s queue limit, so `GETOSPACE` reported 0 fragments for ever.
- After `SNDCTL_DSP_RESET`, `GETOPTR` worked from the closed stream's
  counters and returned a huge block count.
- The 8 KB conversion buffer was static, so every program had it.

**Change.** The exponent is limited to 7-16 before the shift; a fragment
is at most half the queue limit. Closing the stream resets the `GETOPTR`
counters. The buffer is allocated on the first SharedSoundBuffer write
(`ENOMEM` if that fails).

**Verification.** `tests/host/dsp`: 2 x 64 KB fragments at 8 kHz mono, an
exponent of 40, and `GETOPTR` after `RESET`; they fail on the old code.

**Not changed (documented in SOUND.md):** less than a fragment written
waits for more, `POST`, `SYNC` or `close()` before playing; the module
versions aren't checked.

### S12. DigitalRenderer path: fragment limits and `GETBLKSIZE` (`sound/dsp.c`)

**Problem.** Found by the 2026-10-04 audit.
- **S10 only covered the SharedSoundBuffer path.** On the DigitalRenderer path, `SNDCTL_DSP_SETFRAGMENT` still shifted by an unchecked exponent and took any fragment count. The common `0x7fff000a` ("no limit" × 1 KB) asked DigitalRenderer for 32,767 buffers, about 6 minutes of sound.
- **`GETBLKSIZE` was wrong twice over** (inherited from GCCSDK):
  - it doubled the block size for mu-law instead of for 16-bit samples;
  - it ignored the fragment size, so after `SETFRAGMENT` it disagreed with `GETOSPACE`'s `fragsize`.

**Change.**
- The exponent is limited to 7–16 before the shift.
- At least 2 buffers, at most about 2 s (`rate × 2 / 512`).
- "No limit" (0x7fff) and 0 mean the most allowed.
- A fragment is at most half the limit, and still a power of two. Found in peer review: a 64 KB fragment at 8 kHz mono mu-law was bigger than the whole limit, so `GETOSPACE` reported 0 fragments.
- `GETBLKSIZE` doubles for 16-bit samples and is the fragment size, the same as `GETOSPACE`'s `fragsize`.
- An error from DigitalRenderer part way through a write returns what was written.
- (Y1 gave this path's write wait a 2 s limit.)

**Known limit.** As on the SharedSoundBuffer path, the limits use the format, channels and rate in force when `SETFRAGMENT` is called. OSS programs often call it first, so a later lower `SPEED` gives more time than 2 s: 172 buffers at 8 kHz is about 11 s.

**Verification.** `tests/host/dsp` (177 checks) gains a DigitalRenderer case:
- `GETBLKSIZE` = 2048 for 16-bit stereo, and equal to `GETOSPACE`'s `fragsize`;
- `0x7fff000a` gives exactly 172 buffers;
- exponent 40 stays within the limit;
- `0x7fff0010` at 8 kHz mono mu-law still gives at least 2 fragments;
- a write gives up with `EIO` after about 2 s when nothing plays.

The old code gives 1024 and 32767 (and hangs in the last case). Not yet run on RISC OS.

### S11. `/dev/midi` when MIDISynth is full; closing MIDI hardware (`sound/midi.c`) - commit `53e4add`

**Problem.** Found by the review. When MIDISynth took nothing, `write`
returned 0, which a write-all loop retries for ever. Closing `/dev/midi`
on MIDI hardware sent "all notes off" and "reset controllers" to all 16
channels even if the program never sent anything.

**Change.** Nothing written and the module full: `O_NONBLOCK` writes fail
with `EAGAIN`; blocking ones wait for room (yielding to other threads when
that's allowed) for up to 2 s, then fail with `EIO`. Some bytes written is
still a short write. The hardware reset on close only happens if the
program sent something.

**Verification.** `tests/host/midi`: the three full-module cases, no
`pthread_yield` with thread switching held off, and a close without
writing; they fail on the old code. `MIDI_TxByte`'s "buffer full" return
is still not checked (to be checked against the MIDI module's
documentation).

## 4. Thread ticker (K1-K9)

Background, the investigation and the `UnixLib$TickerStats` fields are in
`docs/THREAD-TICKER.md`. In short: UnixLib switches threads with an
OS_CallEvery ticker. Wimp pre- and post-filters are meant to stop the ticker
while the program is paged out, because the ticker is system-wide.

**Evidence.** With Warzone 2100 running on a Pi 4, other tasks (Organizer,
Alarm) died with "Internal error: abort on instruction fetch". The ticker
fired while another task was paged in, and its handler was in Warzone's
application memory, so the CPU fetched code from the other task's memory.

### K1. The ticker code is not in application memory - commits `8c5c824`, `890b2e9`

The ticker handler, and later the filters, only use R12 (the pthread RMA
block) and SWIs. The handler checks that the current upcall handler is
SharedUnixLibrary's, with this program's key, before it touches application
memory.

It first ran from a copy in the RMA block (`8c5c824`). K4 then made a module
the main place for it, with the RMA copy kept as the fallback.

The RMA block is described twice: in C (`incl-local/pthread.h`) and in
assembler (`asm_dec.s`). `_Static_assert`s in `pthinit.c` stop the build if
the two disagree.

### K2. Stale objects can't overrun the block - commit `214412f`

**Evidence.** The block grew from 120 to 248 bytes. An incremental build kept
an old `_syslib.o` that still claimed only 120 bytes. The copy then ran past
the end of the block and corrupted the RMA. Warzone riscos14/15 hung a Pi 4
with "abort on data transfer" in a loop.

**Change.**
- `Makefile.am` makes every assembler object (and `crt0.o`, `gcrt0.o`,
  `sul.o`, `pthticker.o`) depend on the shared assembler definitions.
  automake doesn't track what `.s` files include.
- `sys/_syslib.s` exports the size it claims (`__pthread_callevery_block_size`).
- `__pthread_prog_init` stops with "UnixLib was built from mismatched
  objects" if that size isn't the C structure's size.
- An older `_syslib.o` doesn't define the symbol, so such a mix fails to
  link.
- `tools/check-lib.sh` checks a built library or program for the same
  thing.

### K3. Filters follow the task; statistics - commits `01d8356`, `fb74e2f` (the ticker parts), `723a08a`

**What was wrong.** The task handle was read once at start-up, before
`Wimp_Initialise`, and only read again while it was 0. The filters were
registered only when a thread was created. SDL creates threads before its
window, so the ticker could run with no filters for good.

**Change.** The ticker code in `_context.s` became C, in `pthread/ticker.c`.
- The task handle is read afresh (`Wimp_ReadSysInfo 5`) whenever the ticker
  starts, and every 64 thread switches (about 1.3 s; `pthread/context.c`).
- If the handle has changed, the filters are removed with the handle they
  were registered with, then registered for the new one.
- A failure to register the filters is counted, not fatal: the handler is
  safe anyway (K1).
- If `UnixLib$TickerStats` names a file, one line of counters is appended to
  it at exit. Nothing is written when the variable is unset.

The block is now 472 bytes.

**Verification (Pi 4, Warzone 2100 with the library and the module).**
- It ran for 17 minutes with other tasks running, and nothing crashed.
- The stats line showed `first_start=0`: the ticker had started with no
  filters, the H2 case in the doc. `filter_moves=1`: the periodic check
  registered them. `pre=9307 post=9315`: the filters ran thousands of times.
- Only 1 tick in 50,980 found another task paged in.

### K4. The PThreadTicker module (new `module/pthticker.s`, `incl-local/internal/ticker.s`) - commit `2b7f8f8`

**Change.** The five routines (handler, start, stop and the two filters) are
one macro, `internal/ticker.s`. It is assembled twice: into UnixLib, and into
a small new module, **PThreadTicker** (file `PThrTicker`, 648 bytes).

- **The module.** It has no SWIs, commands or service calls, so nothing
  needs allocating.
- **Finding it.** UnixLib finds it with `OS_Module 18` and reads an interface
  table straight after the module header. At &34 are the magic "PTTk", the
  version (1), and 7 routine offsets.
- **Fallback.** If the module isn't loaded, or the table doesn't match,
  UnixLib copies its own routines into the RMA block, as in K1.
- **Killing it.** Programs attach at start-up and detach at exit. The module
  refuses to be killed while any are attached.

**Why a module, and why not SharedUnixLibrary.**
- *A module rather than only the RMA copy:* running code from an RMA data
  block assumes the RMA is executable. RISC OS Open has discussed splitting
  the RMA so that data claimed with `OS_Module 6` could be made
  non-executable. Code in a module keeps working if that happens.
- *Not SharedUnixLibrary:* SUL and its SWIs belong to GCCSDK. For one day the
  routines were in a "SUL 1.17" with a new SWI (`fb74e2f`). That was
  withdrawn, because an unofficial module under the official name and
  version would confuse anyone who has it (see section 6).

**Effect.** The module is optional. Without it, programs work as with K1.
The RMA block offsets the routines use are now an interface between
separately released pieces (listed in `docs/THREAD-TICKER.md`), and must not
move.

**Verification.**
- `tests/host/ticker`: 34 checks, with fake SWIs.
- `tests/emu/ticker_test.py`: 77 checks. It runs the built module and
  UnixLib's copy in the Unicorn ARM emulator, covering the header, the table,
  attach/detach, refusing to be killed, and the routines themselves.
- On the Pi: the K3 run used the module (`via=module`).
- Since run on RISC OS (Pi 4, 2026-10-01): without the module (the RMA
  copy, `via=RMA` lines from the Ticker tests with 5.0.3.1-rc9), and
  refusing `*RMKill` while in use (`ForkThreads`).

### K5. A fork/vfork child's exit freed the parent's ticker block (`pthread/pthinit.c`, `pthread/ticker.c`) - commit `0096397`

**Problem.** `_exit()` calls `__pthread_prog_fini` in every process. A
fork()/vfork() child has a copy of, or shares, the parent's pointer to the
pthread RMA block and its PThreadTicker attachment. A child that exited
(typically `_exit(127)` after a failed `exec`) freed the parent's block
and detached the parent from the module. The parent then restarted its
ticker on the freed block (`__fork_post`). The free itself was an upstream
bug. Since K1/K4, though, the block holds running code (the RMA copy) and
counters the handler writes every 2 cs, and the module could be killed
while the parent still used it.

**Evidence.** Found in review, by reading the code path. Not seen on a
machine.

**Change.**
- `__pthread_ticker_init` records the owning process (`getpid()`, SUL's
  pid, unique while the process exists), and `__pthread_ticker_owner()`
  says whether this is it.
- In a child, `__pthread_prog_fini` only stops a ticker the child may have
  started, then returns without writing stats, detaching or freeing the
  block.
- `__pthread_ticker_fini` and the stats writer refuse in a child too.
- If `__pthread_ticker_init` never ran (a fatal error earlier in
  `__pthread_prog_init`), the process counts as the owner, so its block is
  still freed, as before.

**Verification.** `tests/host/ticker` (38 checks): a child's fini doesn't
detach, and the parent's does. `__pthread_prog_fini` itself isn't in a
host test, because it needs the whole start-up. Not yet run on RISC OS.

---

### K6. `exec` detaches from PThreadTicker; `busy` is a count (`sys/exec.c`, `pthread/ticker.c`) - commit `2ef1bec`

**Problem.** Found by the review. `exec` stops the ticker but never
detached from the module, so the program stayed counted and the module
couldn't be killed until a reboot (the safe direction). Separately, the
`busy` flag that keeps the re-check out of start/stop was set and cleared,
so a nested call would clear it for the outer one.

**Change.** `exec` calls `__pthread_ticker_fini` after stopping the ticker
(it does nothing in a fork/vfork child, whose parent still uses the
module). `busy` is incremented and decremented.

**Verification.** `tests/host/ticker` still passes. Not yet run on RISC OS
(a threaded program that `exec`s, then `*RMKill PThreadTicker`).

### K7. PThreadTicker 0.02: the count updated with IRQs off (`module/pthticker.s`) - commit `f32a3e0`

**Problem.** Found by the review. attach/detach load, change and store the
count. Two programs in TaskWindows (which are switched pre-emptively)
starting or quitting at the same moment could interleave and lose a count;
too low a count would let the module be killed while in use.

**Change.** The update is done between `OS_IntOff` and `OS_IntOn`, skipped
if IRQs are already off; registers and flags are preserved as before. The
interface is unchanged, so every UnixLib that uses the module works with
0.02, and 0.02 is still loaded with `RMEnsure PThreadTicker 0.01` (a
newer `RMEnsure` would try to replace a copy in use and stop the `!Run`
file).

**Verification.** `tests/emu/ticker_test.py` checks the SWIs, the count,
and that flags and the I bit are restored, with IRQs on and off.

### K8. fork() on EABI: the child's exit and the parent's stack (`sys/vfork.c`, `sys/_vfork.s`)

**Problem.** On the Pi 4 (2026-10-01), `ForkOnly` (fork and `_exit`, no
threads) and `ForkThreads` aborted ("abort on data transfer at
&206CDC14", in the RMA) as soon as the fork child exited. `ForkExec`
(vfork + exec, `system()`) passes.

**Cause.** On EABI the program's stack is an ARMEABISupport stack, outside
application space. SharedUnixLibrary records its handle in the process
structure and sets the "ARMEABI" status flag; when such a process exits,
it asks ARMEABISupport to free that stack. sul_fork copies the whole
structure, flag and handle included, to the child, and the child runs on
its parent's stack. Two things followed:

1. A child that exits through UnixLib (`_exit`/`exit` after fork, or
   after a vfork whose exec failed) had SharedUnixLibrary free the
   parent's stack. In rc5 the child's handle was set to 0 instead, but
   ARMEABISupport's free doesn't check for 0 (GCCSDK
   `armeabisupport/stack.c`, `stack_free`), so it aborted there: the
   abort above. A child that execs a command is not affected: when the
   command ends, SharedUnixLibrary replaces the status word (flags
   included) with the return code.
2. SharedUnixLibrary's copy of the parent for fork covers application
   space only, so not the stack. A child that returns from the function
   that called fork and then uses the stack overwrites the parent's
   frames there.

This is in GCCSDK UnixLib as it is (SharedUnixLibrary is unchanged here).
The first sighting was the rc4 `ForkExec` test (which then also forked):
"abort on data transfer at &14AF0", the first store to the stack in
`fork_common` after the parent resumed, on the stack its fork child's
exit had freed.

**Change.** EABI builds only.
- In the child, `__fork_post` clears the ARMEABI flag in the child's
  process structure, so SharedUnixLibrary frees no stack when the child
  exits. A UnixLib program the child execs sets the flag again with its
  own stack. (rc5's handle of 0 is gone.)
- `fork` passes its entry `sp` to `__fork_pre`, which copies the stack
  from there to the top (bounds from `ARMEABISupport_StackOp` 2 and 3)
  into the heap, which the fork copy includes. In the parent,
  `__fork_post` copies it back; its own frame is below that part. If the
  copy can't be allocated, fork fails with ENOMEM. vfork doesn't copy
  anything, as before (a vfork child must not return from its caller).

**Verification.** Disassembly: the child clears bit 0 of byte 99 of the
process structure (status word at 96, flag bit 24). On RISC OS:
`ForkOnly` now also has a child return from the function that called fork
and use 8 KB of stack over its frame; the parent checks a pattern there.
Pi 4, 5.0.3.1-rc8 (with X2): `ForkOnly` PASS (three forks and the stack
check), `ForkThreads` PASS (with PThreadTicker loaded: RMKill refused),
`ForkExec` PASS (without the module).


### K9. Threads starved in a program that polls often (`incl-local/internal/ticker.s`, `module/pthticker.s` 0.03, `pthread/ticker.c`, the RMA block)

**Problem.** `Ticker` on a Pi 4 (2026-10-01, rc5-rc8): "598959 polls,
threads counted 0 and 0". A Wimp program whose main thread polls more
often than every 2 cs (SDL programs do) gave its other threads no
processor time at all.

**Cause.** The pre-filter stopped the ticker as the program entered
`Wimp_Poll` and the post-filter started it again as it returned. Each
`OS_CallEvery` began a new 2 cs period, and the next pre-filter removed it
before the period was up, so the ticker never fired while the program
was running. GCCSDK UnixLib's filters did the same.

**Change.** The ticker keeps running (details: docs/THREAD-TICKER.md,
"Starved threads"):
- the pre-filter sets `polling` in the RMA block, the post-filter clears
  it; both first check that the program is paged in (as the handler
  does), since FilterManager can call them for another task;
- a tick while `polling` is set sets `pending` instead of a callback (a
  callback then could be taken by whichever task `Wimp_Poll` returns to);
- the post-filter, if `pending` was set, sets the callback, so threads are
  switched as `Wimp_Poll` returns (counted in `post_switches`, shown in
  `UnixLib$TickerStats`);
- start and stop clear `polling`.

The RMA block grew from 472 to 640 bytes (three fields at 152-163, the
routines' copy, now 476 bytes, the whole room, at 164; `tools/check-lib.sh` expects 640).
PThreadTicker 0.03 has the new routines and interface version 2. UnixLib
uses the module only if it is version 2; earlier UnixLib uses only version
1, so neither uses a module with the other's routines or block layout,
and falls back to its own RMA copy.

**What it means for programs.** Threads in a Wimp program that polls fast
now run: each tick that comes while the program is in `Wimp_Poll` gives a
thread switch as `Wimp_Poll` returns, so they get time at the 2 cs rate
as before the filters, without a callback ever landing in another task.
Programs that poll slowly see no difference. The ticker now also runs
while other tasks do; its handler only counts then.

**Review.** Before release, a review found that the first version's
"is the program paged in?" subroutine returned through lr after a SWI,
which in SVC mode overwrites lr: every filter call (and the handler, in
SVC mode) would have looped for ever, i.e. the first `Wimp_Poll` of a
threaded program would have hung the machine. The emulator's fake SWIs
didn't touch lr, so the test missed it. Fixed (the subroutine saves lr),
and the emulator now overwrites lr at every SWI and checks that each call
returns; with the first version it reports 76 failures. The review also
noted a few instructions in the pre-filter where a tick could still set a
callback (as in the old design); IRQs are now off there.

**Verification.** `tests/emu/ticker_test.py` (210 checks, both the
module's and the RMA copy's machine code): ticks while polling set
`pending` and no callback; the post-filter switches once and clears both;
filters called for another task change nothing; critical sections are
respected; R0-R3 and flags preserved. `tests/host/ticker`: a version 1
module isn't used. On RISC OS (Pi 4, 5.0.3.1-rc9, two runs): `Ticker`
PASS, "1055743 polls, threads counted 1493779377 and 1486347011" and
"1023330 polls, ... 1477175375 and 1474375386", against "598959 polls,
threads counted 0 and 0" before. The main thread still polled about
50000 times a second, and no other program crashed. `TickerStartTask`
PASS too: "803771 polls, 3 child tasks, threads counted 1197408353 and
1197078111". With PThreadTicker 0.03 loaded (LoadTicker):
`Ticker` PASS ("1065393 polls, threads counted 1520222480 and
1510499546"), and `ForkThreads` found the module with 1 program
attached (so a 5.0.3.1 program uses interface version 2), RMKill
refused, PASS. `ExitJoin` PASS. `TickerEarly` (threads started before
`Wimp_Initialise`) PASS: "1059940 polls, threads counted 1525181594 and
1522396949". The TickerStats lines from these runs: `ticks` about
1000 in 20 s (the ticker ran its full 2 cs rate throughout), `pre` =
`post` = the poll count, `post_switches` 192-233 (about a fifth of the
ticks came while the program was in `Wimp_Poll` and switched threads as
it returned), `foreign` 54-228 (ticks while other tasks ran, now expected
and harmless; nothing crashed), `via=RMA` and, after LoadTicker,
`via=module`. (The program name in those lines read "BASIC": it is taken
from `OS_GetEnv` at exit, which by then can be another task's command
line. Cosmetic.)

### K10. fork() on EABI: only the forking thread exists in the child; the stack copy is taken later (`sys/vfork.c`, `pthread/join.c`, `pthread/newnode.c`, `incl-local/pthread.h`)

**Problem.** Found by the 2026-10-04 audit, by reading the code.

1. **K8 saves only the forking thread's stack.** On EABI every other thread's stack is an ARMEABISupport stack outside application space. The child shares those stacks with the parent, and its thread list still names those threads.
   - A child that yields lets them run on the parent's real stacks. Examples: `exit()` → atexit → `SDL_Quit` → `SDL_WaitThread`, a mutex, or `sleep`.
   - A thread that finishes in the child has its stack freed by the child's context switcher (`__pthread_cleanup_idle`, `ARMEABISupport_StackOp 1`), from under the parent.
2. **The copy was taken before the atfork prepare handlers ran and before the ticker stopped.**
   - The parent's restore undid whatever the handlers changed in the callers' frames.
   - A thread switch could happen in the middle of the copy.
3. **The child dropped `status.is_armeabi` only after `__env_unixlib()`.** A signal taken there would end the child with the flag set, and SharedUnixLibrary would free the parent's stack (the K8 abort).

**Change.**
1. **In a fork child the thread list is cut down to the forking thread,** as POSIX has it (only the calling thread exists in the child).
   - The other threads are never scheduled and never cleaned up as idle threads; the parent frees their stacks.
   - `pthread_num_running_threads` becomes 1.
   - Each other thread is marked `fork_gone` and taken off any mutex or condition variable it was waiting on, so an unlock or signal in the child reaches the child's own threads. For a mutex this goes by `th->mutex`, which is set while the thread is on the list, including when it has been woken but hasn't run yet (second review).
   - `pthread_join` on a gone thread gives `ESRCH`, unless the thread had already finished, which can still be joined as before.
   - `fork_gone` is a new 1-bit field in the same word as `suspended`, so the layout is unchanged (peer review compiled both versions: same size and offsets).
   - Not for vfork: its child shares the parent's memory.
   - All of this happens in the child's copy of application space; SharedUnixLibrary puts the parent's back when the child exits.
2. **The stack copy is taken after** `__pthread_atfork_callprepare` and `__pthread_stop_ticker`. If it can't be made (`ENOMEM`), the ticker is restarted and the parent handlers run before `fork` fails.
3. **The child clears `is_armeabi`** as the first thing in `__fork_post`.

**Peer review.** The first version marked the threads and had the context switcher skip them with `continue`. Inside its `do … while (state < STATE_RUNNING)` loop, that `continue` jumps to the test, so a running gone thread was still switched in. The same `continue` upstream means `pthread_suspend_thread` has never stopped a running thread; that is unchanged here. Cutting the list avoids the loop entirely. Review also found that `pthread_num_running_threads` and the wait lists needed resetting.

**Verification.** New Pi test `ForkWorker` (`tests/riscos/fwtest.c`):
- a worker thread runs while the program forks;
- the child yields 100 times, and the worker must not run;
- the child's atexit handler joins the worker and must get `ESRCH`;
- the parent's worker must still run, with its stack pattern intact;
- a change an atfork prepare handler made to `main`'s frame must survive.

Peer review confirmed the test would fail on the code before K10, and on K10's first version. The library builds and `make check` passes. Not yet run on RISC OS.

### K12. PThreadTicker 0.04: ROOL's error number (`module/pthticker.s`) - commits `18a518f`, `26f6d81`

**Change.** ROOL reserved the module name `PThreadTicker` and allocated it
the error block &823900-&8239FF (reply of 7 Nov 2026). The module's one
error, "PThreadTicker is in use by UnixLib programs" (from finalisation
while programs are attached), had number 0; from 0.04 it is &823900. The
interface (version 2), the code and the workspace are unchanged, so every
UnixLib that uses 0.03 uses 0.04. `RMEnsure PThreadTicker 0.01` stays the
recommended load line. ReadMe and `docs/THREAD-TICKER.md` updated. (K11
is not used: it was a withdrawn release's ID.)

**Verification.** Peer-reviewed. `tests/emu/ticker_test.py` checks the
error number (211 checks). `tools/make-release.sh` reads 0.04 from the
help string. Not run on RISC OS separately (only the error number
changed).

### K13. Key nodes freed with thread switching held off at thread exit (`pthread/keydest.c`) - commit `360fe53`

**Problem.** Found by riscos-unixlib-web (W46) while tracing a crash at thread exit in the web browser under RISC OS on Linux. `pthread_exit` calls `__pthread_key_calldestructors` with thread switching on, so that the destructors can block. But that function also freed each of the thread's key nodes with `free_unlocked` there: another thread inside `malloc` or `free` at the same moment could find the heap half-changed. Any program whose threads use `pthread_setspecific` (C++ `thread_local` with destructors, GLib, Mesa) and end while other threads allocate could have corrupted its heap.

**Change.** Each node is taken off the thread's list and freed with switching held off, as `pthread_setspecific` and `pthread_key_delete` already do; its value and destructor are copied first, and the destructor is called with switching on, as before.

**Not changed.** `PTHREAD_DESTRUCTOR_ITERATIONS` (50) still counts destructor calls rather than rounds over the keys, so a thread with more than 50 keys holding values doesn't get the rest destroyed (section 8).

**Verification.** Peer-reviewed. New Pi test `KeyDest` (`tests/riscos/keydtest.c`): for about 10 s, short-lived threads each set 8 keys and end while 4 threads allocate and free blocks without stopping; every destructor must run once, every block keep its pattern, and the heap work for every size afterwards.

### O1. Threads and signals on RISC OS for Linux (`incl-local/internal/pvops.s` (new), `asm_dec.s`, `unix.h`, `common/global.c`, `pthread/_context.s`, `pthread/_yield.s`, `signal/_signal.s`, `sys/_getcpuarch.s`, `sys/_syslib.s`)

**Problem.** Found and fixed by the ROL-Testbed project (2026-10-17),
which uses the Linux port of RISC OS (Timothy Baldwin's RISC OS 5 that
runs as a Linux program) as a test bed. On the port, a UnixLib program
hung the first time a second thread ran, and hung on a fault instead of
printing "Fatal signal received". Single-threaded programs worked.

**Cause.** The port runs all of RISC OS in a Linux user-mode process: the
processor never leaves USR mode, and RISC OS's modes and their banked
registers are kept in software. So `MSR CPSR_c` is ignored, `MRS/MSR SPSR`
are undefined, `STM/LDM {..}^` use the current bank and `MOVS pc, lr` has
no SPSR to return through. The thread switcher (`_context.s`, `_yield.s`)
and the signal code (`_signal.s`) use all four.

**Change** (the project's patch, `1f6d646`, with review fixes `b3e15e9`).
- The port's HAL offers these operations as routines in a HAL device
  (type &30A, ID 1, "Linux HAL PSR Manipulation"). At start-up
  `_syslib.s` looks for it with `OS_Hardware 5` and stores its descriptor
  in a new last field of the internal `struct ul_global`, `pvops`
  (`GBL_PVOPS`: 124 with VFP, 120 without; a `_Static_assert` in
  `common/global.c` keeps the C and assembler offsets in step). On every
  other machine there's no such device and `pvops` is 0.
- `incl-local/internal/pvops.s` describes the routines (offsets and
  register contracts) and has the macros `PV_CALL`, `PV_CHGMODE` and
  `CHGMODE_PV` (a CHGMODE, or the HAL routine when `pvops` is set).
- Each site that used those instructions tests `pvops` and, when it is
  set, calls the routines instead: the mode changes and the return to a
  thread in `_context.s`; the mode change and USR r13/r14 store in
  `_yield.s`; `__raise`, `__h_error`, the EABI exception handlers (a new
  macro, `STORE_USR_BANKED`), `__h_sigsys`, `__h_cback`'s returns and
  `__setup_signalhandler_stack` in `_signal.s`.
- `__get_cpu_arch` returns 0 ("unknown", which start-up accepts) on the
  port, where the CP15 ID registers can't be read.
- **Only the EABI build is converted.** The APCS exception handlers still
  use `STM ^`/`MRS SPSR`, so an APCS program on the port would still hang
  on a fault. The Wimp filters' `MSR CPSR_c` (`ticker.s`), profiling and
  `DRender.s` are unchanged; on the port the filters' IRQ masking is
  simply ignored.

**Where the interface came from.** The device's type, ID, offsets and
register contracts come from the port's HAL (Timothy Baldwin's own code,
Apache-2.0) and were confirmed on the running port, which lists the
device and its table. No code was copied. (The project also cross-checked
them against a RISC OS Open header; we didn't read that, as we don't read
ROOL source.)

**Performance and behaviour.** On a real machine every site takes the old
instructions after a load, a `TEQ` and a branch: about 15 instructions
more per thread switch, which is negligible. Start-up makes one more SWI.
`__raise` now stores r0-r12 and then the USR sp and lr with a second
`STM ^` (the same 15 words). Programs behave as before.

**Peer review** (two reviewers, native paths and port paths). Both found
the same real bug in the patch: in the PIC (shared library) build,
`__get_cpu_arch` loaded the GOT into ip, which `__main` still uses as
`__ul_global`'s address after the call, so start-up wrote its globals
into the GOT on every machine. The static library wasn't affected. Fixed
(`b3e15e9`) by using a2. Otherwise both confirmed that every native
site is unchanged (registers, flags, PIC GOT registers, the `STM ^`
block layout, literal pools), and that the port paths match the
routines' contracts. A remaining risk they noted: if a real machine's HAL
ever registered a device of type &30A with ID 1, it would take the port
paths.

**Verification.**
- On the port (the project's tests, QEMU 8.2.2): threads (create, yield,
  join), 4 threads with VFP state through context switches, preemptive
  switching, alarms raised through `__raise`, and a fault that prints
  "Fatal signal received" and exits non-zero all pass, with 13 other
  checks still passing.
- Here: the library builds (same warnings as before), `make check`
  passes, and a disassembly of the changed objects in the static, PIC,
  APCS and soft-float builds shows only the intended differences.
- New Pi tests `Preempt`, `ITimer` and `Fault`, plus the existing thread
  and signal tests (`Ticker`, `TickerEarly`, `TickerStartTask`,
  `ForkThreads`, `Sched`, `ExitJoin`, `EventFD`), check the native paths.
  Not yet run on RISC OS.

### O2. Fatal signal reports: registers and the RISC OS error (`signal/post.c`) - commit `7afcaf6`

EABI backtraces stop at the first function without a frame record (Thumb
code, most -O2 code), so reports rarely said where a fault was.
- SIGILL, SIGSEGV and SIGBUS: the registers the fault handler saved
  (r0-r15, cpsr), labelled as not meaningful if the program raised the
  signal itself (then they are an older save).
- SIGEMT and SIGFPE: the RISC OS error's number, message and pc, as for
  SIGOSERROR.
- SIGEMT from a hardware exception RISC OS reported as an error: the
  registers from RISC OS's exception dump area (OS_ChangeEnvironment 13),
  and 64 bytes at each register that points at memory.

From riscos-unixlib-web (the web browser's private copy of this library), where it has run in the WebKit port on the owner's Pi 4 since W12, W13 and W16. Only the text of a fatal report changes.
**Verification.** Peer-reviewed. Pi test `Fault` shows it.

## 5. Files over 2GB (L1-L5)

Background and the compatibility table are in `docs/LARGE-FILES.md`.

RISC OS file pointers and extents are unsigned 32-bit, so a file can be up to
4GB-1 bytes (FileCore on RISC OS 5, FAT32). There is no 64-bit FileSwitch
interface.

UnixLib's `off_t` is a signed 32-bit `long`. Its Large File Support interface
(`_FILE_OFFSET_BITS=64`, `_LARGEFILE64_SOURCE`) existed but stopped at
2GB-1.

**The rule for all four changes:** nothing that was already compiled may
change. New layouts get new symbol names, mapped in the headers, and the old
symbols stay.

### L1. `struct stat64` with a 64-bit `st_size` - commit `f97de08`

**Problem.** `struct stat64` was identical to `struct stat`, with a signed
32-bit `st_size`. Sizes of 2GB and over came back negative.

**Change.**
- **Layout.** `struct stat64` has a 64-bit `st_size`: 72 bytes, with
  `st_size` at offset 32. Under `_FILE_OFFSET_BITS=64`, `struct stat` is the
  same. The default `struct stat` is unchanged: 64 bytes, `st_size` at 28.
- **New functions.** `__unixlib_stat64`, `__unixlib_fstat64` and
  `__unixlib_lstat64` fill the new layout, reading the RISC OS size as
  unsigned. The headers map `stat64`/`fstat64`/`lstat64` to them, and
  `stat`/`fstat`/`lstat` too under `_FILE_OFFSET_BITS=64`.
- **Old symbols kept.** `stat64`, `fstat64` and `lstat64` keep the old layout
  (asm labels in `stat.c`, `lstat.c`, `fstat.c` and `scl_fstat.c`).
- **SharedCLibrary build.** It gets `__unixlib_fstat64` too.

**Why this way.** Objects and libraries built with the old headers call
`stat64` with the smaller structure; the toolchain's `libstdc++.a` and
`libstdc++fs.a` do. Enlarging the structure under the same name would make
them overwrite 8 bytes past it.

### L2. 64-bit seeking to 4GB-1 - commit `95a33d4`

**Change.**
- **`lseek64`.** On a RISC OS file it uses the new `__fslseek64` (`unix/dev.c`).
  That works out the position in 64 bits from the unsigned pointer or extent,
  refuses negative positions (`EINVAL`) and positions past 4GB-1
  (`EOVERFLOW`), and passes the unsigned value to `OS_Args`. Other devices
  behave as before.
- **stdio.** `fseeko64` is `fseeko` with a 64-bit offset, using `lseek64`.
  `ftello64` and `fgetpos64` read the stream position back as unsigned.
- **`FILE` is unchanged.** Positions up to 4GB-1 fit in its 32-bit field.
- **Bug fixed.** `fsetpos64` converted the *pointer* it was given, not the
  position, so it moved to a meaningless place. It now calls
  `fseeko64(stream, *pos, SEEK_SET)`.

The 32-bit `lseek`, `fseeko`, `ftello`, `fgetpos` and `fsetpos` are
unchanged. `fpos_t` is 64-bit under `_FILE_OFFSET_BITS=64`, as it already
was.

### L3. `truncate64`, `ftruncate64` (`unix/truncate.c`, `include/unistd.h`) - commit `f769559`

**Change.** New functions with a 64-bit length: negative gives `EINVAL`, over
4GB-1 gives `EFBIG`. The headers map `truncate` and `ftruncate` to them
under `_FILE_OFFSET_BITS=64`. They are built for the SharedCLibrary variant
too. The 32-bit functions are unchanged.

### L4. `mmap64` (new `sys/mmap64.c`, `include/sys/mman.h`) - commit `40029ac`

**Problem.** `<sys/mman.h>` declared `mmap` with `off_t`, which is 64-bit
under `_FILE_OFFSET_BITS=64`, but the library's `mmap` takes a 32-bit offset.
Such programs passed the offset where `mmap` didn't look for it.

**Change.** `mmap` is declared with `__off_t`. Under `_FILE_OFFSET_BITS=64`
it maps to the new `mmap64`, which takes a 64-bit offset. On EABI (since
5.0.3.1-rc2) offsets up to 4GB-1, the largest RISC OS file, are mapped:
ARMEABISupport keeps the offset as one 32-bit word, which `mmap`, `munmap`
and `msync` now treat as unsigned, moving the file position with `lseek64`.
Larger offsets give `EOVERFLOW`. `mmap` itself refuses a negative offset
(`EINVAL`, as POSIX says); it used to seek nowhere and map whatever
followed the file's current position. Other builds: the offset must fit in
32 bits signed.

**Effect.** New compiles are correct. Objects already compiled with
`_FILE_OFFSET_BITS=64` that call `mmap` still pass the offset wrongly, as
before, until they are recompiled.

### L5. `glob()` with `GLOB_ALTDIRFUNC` under `_FILE_OFFSET_BITS=64` (`unix/glob.c`) - commit `5da8c32`

**Problem.** New with L1. A program built with `_FILE_OFFSET_BITS=64`
has a 72-byte `struct stat`. With `GLOB_ALTDIRFUNC` it gives `glob()` its own
`gl_stat`/`gl_lstat`, which fill that layout. `glob.c` is built without
large files, though, and passed a 64-byte `struct stat` on its stack, so 8
bytes were overrun. GNU make does this.

**Change.** `glob2` passes a buffer big enough for either layout (a union of
`struct stat` and `struct stat64`). It only reads `st_mode`, which comes
before `st_size` and so is at the same offset in both.

**Verification.** `glob2`'s stack frame grows from 92 to 100 bytes (from
the disassembly). No runtime test.

### Verification of L1-L4

`tests/abi/check.sh` runs as part of `make check`. It checks:
- the structure layouts in each mode, against `tests/abi/expected-layout.txt`
  (the default mode must match 5.0.1);
- which symbols each call compiles to (`expected-calls.txt`);
- that the old symbols are still exported;
- that a C++ program links with the toolchain's libstdc++.

**On RISC OS (2026-09-29).** The Pi test `LargeFile` passed on SDFS with a 3GB
file:
- the size read back correctly through `fstat` and `stat`;
- data written and read back just past 2GB and at the last bytes;
- `lseek` to the end and relative to the current position;
- `fseeko`/`ftello`/`fgetpos`/`fsetpos` past 2GB;
- `EOVERFLOW` at 4GB and `EFBIG` at 5GB.

---

## 6. Version, build and symbols

### V1. Version number (`configure.ac`, `doc/UnixLib/Help`) - commits `d0bff5c`, `de2f01e`, `f9a1d48`, and the 5.0.3, 5.0.3.1, 5.0.3.2, 5.0.3.3, 5.0.3.4, 5.0.3.5, 5.0.3.6, 5.0.3.7, 5.0.3.8, 5.0.3.9, 5.0.3.10, 5.0.3.11, 5.0.3.12 and 5.0.3.13 release commits

`AC_INIT` and the Help file say **5.0.3.13**. Releases continue UnixLib's own
numbering from GCCSDK's 5.0. The libtool `-version-info` is `11:0:6`:
interfaces have been added (6:0:1 for 5.0.3.1; `getservbyname_r` and
friends for 5.0.3.2, 7:0:2; P6's thread attribute functions for 5.0.3.4,
8:0:3; 5.0.3.5 to 5.0.3.7 changed code only, 8:3:3;
`__pthread_vfp_reclaim` for 5.0.3.8, 9:0:4; 5.0.3.9 and 5.0.3.10 changed
code only, 9:1:4 and 9:2:4; `mkdtemp` for 5.0.3.11, 10:0:5; 5.0.3.12
and 5.0.3.13-rc1 to rc3 changed code only, 10:1:5 and 10:2:5;
`__errno_location` for 5.0.3.13-rc4 and
`pthread_attr_setmwc_np`/`getmwc_np` for rc5, 11:0:6) and none
removed, so the shared library's major
version stays 5.

### D1. Unofficial fork (`doc/UnixLib/Help`, `configure.ac`; README and other docs)

The Help file used to say "The UnixLib is part of the RISC OS GCCSDK … This
should be checked for updates and bug-fixes", and `configure.ac`'s
bug-report address was GCCSDK's. Both now say that this is riscos-unixlib,
an unofficial fork, not released or supported by the GCCSDK developers.
They send reports to this repo, and the Help file still points to GCCSDK
for the official UnixLib. README, this file, MAINTAINING and the
PThreadTicker ReadMe say the same.

### B1. `Makefile.am`, `vscript`

- **New sources.** The new files are added to the source lists:
  `pthread/ticker.c`, `sched/sched_prio.c`, `sound/midi.c`, `sys/mmap64.c`,
  `unix/stat64.c` and `internal/ticker.s`.
- **Assembler dependencies.** See K2.
- **The module.** It is built with the library: `bin_PROGRAMS = sul
  pthticker`.
- **`vscript`.** The new internal symbols (`__midi*`, `__pthread_ticker_*`,
  `__pthread_call_every_code*`, `__pthread_callevery_block_size`) are local,
  like the existing `__dsp*`.

Outside `libunixlib/`, the repository has its own build and test kit:
`build/`, `tests/`, `tools/` (including a fixed `elf2aif` for images over
32MB) and `Makefile`. None of it goes into the library.

---

## 7. Withdrawn

- **T7. The time of day without OS_Word 14 each time** (`time/clk_gettime.c`, `time/gettod.c`; commits `d015c5d`, `9f3d507`; withdrawn by `4b3c498` in 5.0.3.11-rc6). From riscos-unixlib-web W39: `gettimeofday` and `CLOCK_REALTIME` as the monotonic clock (T6) plus an offset from OS_Word 14 checked once a second, for microsecond resolution and cheaper reads under RISC OS on Linux. Taken out for compatibility: the time could disagree with `time ()` and file timestamps by a second near a second boundary, saw a change to the clock up to a second late, and on the Pi cost more per call natively (2.05 µs, against 0.50 µs for OS_Word 14 itself; under RISC OS on Linux 2.50 µs against 1.50 µs). `CLOCK_MONOTONIC` (T6) already gives microseconds to programs that time things. `gettimeofday` and `CLOCK_REALTIME` are exactly 5.0.3.10's. If a port needs a finer time of day, the safer design is OS_Word 14's seconds and centiseconds on every call plus only the fraction of a centisecond from the fine clock. Pi test `RealTime` (`rttest.c`) removed with it.
- **SharedUnixLibrary "1.17"** (`fb74e2f`, 2026-09-27). It put the ticker
  routines into SUL behind a new SWI, `SharedUnixLibrary_Ticker`. It was
  undone the same day by `2b7f8f8`, and `module/sul.s` is GCCSDK's 1.16
  again. SUL belongs to GCCSDK, and an unofficial version under its name
  would cause confusion. The routines went into PThreadTicker instead (K4).
- **The RMA copy as the only home of the ticker** (`8c5c824`). It is kept as
  the fallback when the module isn't loaded (K4).
- **5.0.3.4-rc1: fixes adopted from Rob Heaton's riscos-gcc16 UnixLib**
  (`582889d`..`bf6eaab`, tag `v5.0.3.4-rc1`, 2026-10-11). C1 DDEUtils
  prefix loop, K11 fork child's execed flag, A4 vfork + exec heap limit, I1
  `.fini_array` at exit, P3 `pthread_once`, P4 `pthread_cond_timedwait`
  deadlines, P5 blocking semaphores and `sem_timedwait`, C2 `sysconf`
  names, C3 `scanf` length modifiers, C4 `fread`/`fwrite` short transfers,
  each peer-reviewed in two rounds. Rolled back by `a5c2382` the same day,
  before it ran on RISC OS: a user reported that programs built with
  riscos-gcc16's UnixLib made running programs abort one after another
  until the machine locked up. The cause isn't known (that library also
  differs in being shared, built with GCC 16, and changing
  SharedUnixLibrary), so nothing from it ships here until it is. The
  commits, their tests and their review notes stay in the history for
  reference.
  **5.0.3.11-rc1 takes C1, I1, P3, P4, C2, C3 and C4 again** (section 2),
  after they had run in the web browser's copy of this library on a Pi for
  over two weeks. K11 and A4 (fork and vfork) stay out: nothing has tested
  them. P5 stays out: 5.0.3.6's semaphores (P7) replaced it.

---

## 8. Still to be done

**Wide-character stdio is declared but not defined (2026-11-30).** `fwide`, `wprintf`, `fwprintf`, `vfwprintf`, `vwprintf`, `vswprintf`, `wscanf`, `fwscanf`, `swscanf`, `vfwscanf`, `vswscanf`, `vwscanf`, `getwchar`, `putwchar`, `fgetws` and `fputws` are in `<wchar.h>` but not in the library, so a program using them fails to link (`swprintf` is there). Found while checking the CuraEngine report; not yet asked for by a port.

**ARMEABISupport 1.08: two `mmap` bugs (2026-12-01, P16).**
- **A protection fault inside an `mmap` block crashes ARMEABISupport.** `mmap_abort_handler` runs a leftover `REPORT_TEXT` (`SWI &74C81` with inline text), so without the Reporter module the text executes: SIGILL in SVC mode instead of SIGSEGV.
- **A MAP that fails for want of memory leaves a phantom block.** The block stays on its allocator, so that dynamic area can never be freed. UnixLib checks the free pool before MAP for thread stacks.

To report to Lee Noar.

**A "commit" stack operation (P15): no longer needed since P16.** P15 mapped a thread's whole ARMEABISupport stack by touching every page, and a StackOp that claimed and mapped the pages and returned an error would have let `pthread_create` give EAGAIN. Since P16 such threads use an `mmap` stack, and the commit is only a fall-back for when the guard page can't be made, so there's nothing to ask for here.

**ARMEABISupport: the first load from a fresh stack page gets 0 (Pi 4,
RISC OS 5.31, ARMEABISupport 1.08, 2026-11-26).** Pi test `TouchRead`:
when an LDRB, LDR or NEON lane load is the first touch of a thread stack
page, it gets 0, but the page isn't cleared, so a second read finds the
page's old contents (28-31 of 40 pages differed). Harmless for stack a
program never wrote, but if pages given back with `madvise
(MADV_DONTNEED)` behave the same, a program expecting zeros there could
see 0 and then old data. To report to Lee Noar with the 60-byte limit
(M3), and that a 16-byte NEON VST1 running from a page into a fresh one
kills the program (C10).

**Run on RISC OS (Pi 4, native 5.31, 2026-11-11):** VFPPoll and
VFPPollThr (ARM) pass; VFPPollT and VFPPollTThr (Thumb) show the
VFPSupport lazy-restart bug; VFPPollTR and VFPPollTRThr (Thumb with
`__pthread_vfp_reclaim`) pass. `Shm` passes in full with ARMEABISupport
1.07 or later, including Q3's `PROT_NONE` and `PROT_READ` mappings (the
first native run of Q1/Q2's checks).

**Run on RISC OS (5.0.3.7-rc2/rc4, RISC OS on Linux, 2026-11-06 to
11-10):** `Shm` (Q1, Q2) passes with ARMEABISupport 1.08; MixTest (J1, 12
tests) passes with 1.05 and 1.08; riscos-gtk's mixed-linked Geany runs.
On native RISC OS 5 (2026-11-10), MixTest passes and the mixed-linked
L3afpad runs, both while Iris was running. `Shm` not yet on native.

**Run on RISC OS (5.0.3.6-rc1, native RISC OS 5.31, 2026-11-03):** `Sem`
(P7) passes.

**Run on RISC OS (Pi 4, 5.0.3.5-rc1, 2026-11-03):** `Rename` (M1) passes
in the desktop: a Text and a Data `.xml` rename and keep their types, and
an XML `.xml` and a Text `.tmp` get the types the new names give, as
before. riscos-gtk confirmed Claws Mail on RISC OS 5.31-6.

**Run on RISC OS (Pi 4, 5.0.3.4-rc5, 2026-11-02):** `Preempt` (O1's
native path; with and without PThreadTicker), `ITimer` (T5: 6 alarms in
0.81 s, 3 in 2.06 s), `Fault` (O1), `Ticker`, `TickerEarly`,
`TickerStartTask`, `ForkThreads` (without the module), `Sched`,
`ExitJoin` and `EventFD` all pass. Two notes:
- After the first `Preempt` run (which passed), Pinboard's backdrop
  conversion failed repeatedly with "Attempt to use badly nested error
  handler (or corrupt R13)" / "Not found". It didn't happen again: rc5
  `Preempt` without and with PThreadTicker, rc5 `Preempt` without
  floating point in the threads, and `Preempt` linked with 5.0.3.3 were
  all clean. Not explained. One idea to check if it recurs: a thread
  ticker callback left pending when a program exits, landing in the next
  task (Pinboard's converter may have been running at the time).
- `Fault`'s backtrace after the fatal signal stops with "Stack frame has
  gone out of bounds". The walker follows APCS frame pointers, which
  `-O2` EABI code doesn't keep, so it reads junk after a frame or two
  (`post.c` is unchanged). Probably cosmetic; to compare with 5.0.3.3
  (`Fault533` in the review folder's `UnixLibAB.zip`).

**Run on RISC OS (Pi 4, 5.0.3.3-rc1, 2026-10-06):** `ForkWorker` (K10),
`EventFD` with its cancel part (Y1, E1), `ToneStdio` and `ToneStdioDR`
(Y1, S12, through SharedSoundBuffer and DigitalRenderer) all pass and
behaved as expected.

**Not yet run on RISC OS:**
- the sound tests (`Tone*`, `Mix`, `ExitBug`, `ExitBugSSB`);
- R1 and R2 (on the machine where Warzone 2100 crashed).
- S6-S11, W2-W4, T3, T4, L5 and the L4/R1/R2 follow-ups (the fixes
  from the 2026-10-01 review).
- O1 on RISC OS for Linux itself (the ROL-Testbed project's tests).

**A decision to make:** `signal/post.c` resets a handler to `SIG_DFL` on
delivery even when it was installed with `sigaction` without
`SA_RESETHAND` (System V `signal()` behaviour, applied to both). POSIX
keeps the handler. A program that relies on that dies at its second
signal ("Termination signal received"). Changing it alters long-standing
behaviour, so it's left as it is for now. Found by the ROL-Testbed
project (2026-10-17).

**Done on RISC OS (Pi 4, 5.0.3.1-rc8 and rc9; released as 5.0.3.1 with
the sound tests still to run):** `ForkOnly`, `ForkThreads`,
`ForkExec` (K5, K6, K8, X2), `ExitJoin` (X1), `FsyncRO` (F1), `Sched`
(P1, P2), `BigHeap`/`HeapCheck` (A2) all PASS.

**Also:** `*RMKill PThreadTicker` while a UnixLib program was
using the module (Pi 4, 2026-10-01) was refused with "PThreadTicker is in
use by UnixLib programs". This settles the point the review disputed:
`OS_Module 18` gives the private word's contents (the workspace pointer)
in R4, as the code assumes, so the module's count works.

**Stack pages and other SWIs (R2):** only `read()` on RISC OS files maps a
stack buffer's pages first. Socket reads, OS_File loads, `readlink` and
UnixLib's own stack buffers passed to SWIs could hit the same abort.

**Known problems** (details in `docs/TODO.md`), not caused by these changes:
- sleeping in a Wimp task doesn't multitask;
- `/dev/dsp` spins when its queue is full;
- `>` redirection can crash at start-up in a TaskWindow;
- `popen`/`system` run RISC OS commands;
- some functions are still missing;
- the scheduler has no real-time policies.

**Registering and reporting:**
- register the module name "PThreadTicker" with RISC OS Open;
- offer these changes to GCCSDK (not yet done; the patches are made for
  that). SharedUnixLibrary would stay unchanged.
