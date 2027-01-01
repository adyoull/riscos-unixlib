# Changelog

Versions are UnixLib version numbers, continuing from GCCSDK's UnixLib 5.0
(the base, see README); git tags are `vX.Y.Z`. The first releases of this
repo were numbered 0.1.x: 0.1.0, and 0.1.1-rc1, the pre-release of 5.0.1.
How to release: docs/MAINTAINING.md.

## 5.0.3.23-rc2 (2027-01-01, pre-release, tag v5.0.3.23-rc2)

5.0.3.23-rc1 with three more changes. libtool `-version-info` 24:7:19 (no new functions; the shared library is still `libunixlib.so.5`).

- **An atomic operation could lose another's change on ARMv7 processors** (P200; the ARMX6, not the Pi 3 or 4), if a signal handler, or in theory a thread switch, came in the middle of it. That could mean a wrong count, or a lock with two owners. Reported by Strada for the thread switch; the test shows it for a handler of a fault.
- **An `fopen` that failed lost a little memory, and made every later `fopen` slower** (P202). In every version so far, and in GCCSDK's. It matters to programs that look for files in many places.
- **`UnixLib$Profile` says so when it can't write its file,** and tries a second name (P201).
- **New tests:** `ExMon` and `FOpenFail`.

**Tested (RISC OS 5.31):**
- **On the ARMX6 (MWC 1.34):** `ExMon`: with rc1, 1,000 of 1,000 changes lost with a fault's handler, now none. Nothing was lost across a thread switch or SIGALRM with either. `FOpenFail`: 861 KB lost by 9,000 failed `fopen`s with rc1, now nothing, and they take 2.5 s instead of 4.8. The thread and join tests, RA and RB pass.
- **On the Pi 4 (MWC 1.35):** the three new tests of 5.0.3.23, the thread, fault and join tests, RA and RB pass, but for one line of `MWCModes`, once: a `pthread_join` returned just before the crash of the thread it waited for was raised. That can happen with every version, by reading; 25 more runs with rc1 and 25 with this one were right.
- **Not run:** RISC OS on Linux; any program. Strada has been linked with rc1 and its own version of the `CLREX` change, and not run yet.

## 5.0.3.23-rc1 (2027-01-01, pre-release, tag v5.0.3.23-rc1)

5.0.3.22 with two changes. libtool `-version-info` 24:6:19 (no new functions; the shared library is still `libunixlib.so.5`).

- **Code in a `malloc` block could hang the program** (P198; GitHub issue 9, reported by David Sharp). It affects programs that make code as they run, such as JITs and emulators, in 5.0.3.13 and later. A large block was executable only if it came from the heap; once the heap was full it came from UnixLib's mmap pages, which weren't.
  - **All memory a program can write, from `malloc` or `mmap`, can now be executed,** as the heap always could.
  - **The hang itself is RISC OS's:** it tries a jump to memory that can be written but not executed again for ever, without telling the program. UnixLib no longer makes such memory.
  - **Programs still need to sync the caches** (`__clear_cache`) before running code they have written. Calling `mprotect` with `PROT_EXEC` still works, and is right for other systems.
- **The report of a fatal jump names the address jumped to** (P199), not the one 4 bytes after it.
- **New test:** `ExecMem`.

**Tested (RISC OS 5.31):**
- **On the Pi 4 (MWC 1.35):** all 34 checks of `ExecMem`; the same test built with 5.0.3.22 hangs at every block from the mmap pages. The mmap, heap, thread, fault and join tests and the regression sets RA and RB pass, but for one wake-up time in `Sem`, which was the test's own (it started its clock late; corrected, and 12 more runs pass).
- **On the ARMX6 (MWC 1.34):** the parts of `ExecMem` that don't jump to memory that can't be executed, the mmap and heap tests, RA and RB. `Clock` failed one check once (448 of 100,000 readings early) and passed the next 4 runs, as 5.0.3.22 does; it was seen before this version too.
- **Not run:** the jumps to memory that can't be executed on the ARMX6; RISC OS on Linux; any program, ioquake3 included.

## 5.0.3.22 (2026-12-30, tag v5.0.3.22)

The same library code as 5.0.3.22-rc2. libtool `-version-info` 24:5:19 (no new functions; the shared library is still `libunixlib.so.5`). No public header has changed since 5.0.3.21.

**`select` and `poll`** (in every version so far, and in GCCSDK's):
- **With more than 32 files and sockets open, idle sockets were given as ready** (P192): a program could use a core for nothing, block in `read`, or starve its other work. Found and first fixed by Strada.
- **A socket made by `dup` or `dup2`** could be waited for for ever (P193).
- **After a `vfork` child closed its sockets,** its parent's `select` and `poll` no longer saw them (P193).

**Quitting while threads on other cores are busy** (MWC only; found by the Multicore project):
- **It could crash other programs** (P194), when a thread on another core quits a program that keeps its thread stacks in UnixLib's memory area, as OpenJDK does.
- **It could freeze the desktop** (P195), if a thread was in the middle of `mmap`, `munmap` or a large `malloc` or `free`.
- **It could write rubbish to an open file** (P196), and **`exec` could crash** (P197). Both found by reading; not seen.

**Tests:** `Select` and `ExitMWC` are new. `UpCall6`, `PollWait`, `MWCStack` and `MWCRun` allow for RISC OS on Linux.

**Tested:**
- **On the Pi 4 and the ARMX6 (RISC OS 5.31, MWC 1.27):** 60 quits on each with busy threads, all clean. `Select` gets 465 answers of 465 right (5.0.3.21: 136). The thread, fault and join tests and the regression sets RA and RB pass, but for one clock check on the Pi that rc1 fails too (its centisecond was 9,999 us long that day; the check allows for no difference).
- **On RISC OS on Linux (in QEMU; ROM 5.31-60, MWC 1.27):** 116 quits with busy threads, all clean, where rc1 froze at its third. The other tests run there pass.
- **In programs:** Strada on both machines, with pages, video and quits. OpenJDK on the Pi 4, where it quit cleanly each time.
- **Not yet:** quitting Aladin (OpenJDK) on a real RISC OS on Linux machine, which is where the crash was reported.

## 5.0.3.22-rc2 (2026-12-29, pre-release, tag v5.0.3.22-rc2)

5.0.3.22-rc1 with four more changes. libtool `-version-info` 24:4:19 (no new functions; the shared library is still `libunixlib.so.5`). All four are for programs with threads on other cores (MWC); others are unaffected. Found by the Multicore project.

- **Quitting could crash other programs** (P194), when a thread on another core quits a program that keeps its thread stacks in UnixLib's memory area, as OpenJDK does. Seen on RISC OS on Linux (Chris Gransden's report about Aladin fits it); the Pi and the ARMX6 could be hit too, but less easily.
- **Quitting could freeze the desktop** (P195), if a thread on another core was in the middle of `mmap`, `munmap` or a large `malloc` or `free`.
- **Quitting could write rubbish to an open file** (P196), if such a thread was just making a shared file mapping. Found by reading; not seen.
- **`exec` from a thread whose stack is in that memory area** could crash (P197). Found by reading; not seen.
- **New test:** `ExitMWC`.

**Tested on the Pi 4 and the ARMX6 (RISC OS 5.31, MWC 1.27):**
- 60 quits on each with threads busy in every way above, all clean, with no memory areas left behind. The old version wasn't run there, as it can freeze the machine; Multicore showed both faults, and a first version of these fixes, in QEMU.
- The thread, fault and join tests, and the regression sets RA and RB. One check of `Clock` failed on the Pi, with 5.0.3.22-rc1 too: that day its centisecond was 9,999 us long by its own timer, not 10,000, and the check allows for no difference.
- rc1's changes, in Strada 0.0.0.463 on both: no problem found.

**Not run before its release:** on RISC OS on Linux, or in OpenJDK. Both have been since: see 5.0.3.22.

## 5.0.3.22-rc1 (2026-12-29, pre-release, tag v5.0.3.22-rc1)

libtool `-version-info` 24:3:19 (no new functions; the shared library is still `libunixlib.so.5`).

- **`select` and `poll` were wrong in a program with more than 32 files and sockets open** (P192): idle sockets were given as ready, so a program could use a core for nothing, block in `read`, or starve its other work. Found and first fixed by Strada, whose pages stopped part way. In every version so far, and in GCCSDK's.
- **`select` and `poll` on a socket made by `dup` or `dup2`** could wait for ever (P193).
- **After a `vfork` child closed its sockets,** its parent's `select` and `poll` no longer saw them (P193).
- **New test:** `Select`.

**Tested:**
- **On the Pi 4 and the ARMX6:** `Select` fails with 5.0.3.21 and passes with this. The thread, fault and join tests and the regression sets RA and RB pass.
- **In Strada:** 0.0.0.462 has its own fix for P192, and its pages load whole. This version, with P193, hasn't been run in Strada yet.

## 5.0.3.21 (2026-12-28, tag v5.0.3.21)

The same library code as 5.0.3.21-rc1. libtool `-version-info` 24:2:19 (no new functions; the shared library is still `libunixlib.so.5`).

- **Starting threads on other cores is much faster** (P191, by David Sharp, pull request 8): about 0.03 ms instead of 1.5 ms on a Pi 4, and about 0.11 ms instead of 14.5 ms on an ARMX6. Their stacks come from UnixLib's own memory area, which keeps the pages for the next thread. A program that has used such threads can keep up to 32 MB claimed until it exits.
- **Empty 100 MB "mmap#0" areas** could be left behind by such programs until a restart (also P191). David Sharp saw this; it doesn't happen on our two test machines.
- **Copyright lines** in the files changed or added here. No code changes.
- **New test:** `StackArea`.

**For ports that keep old objects:** 35 public headers have a new copyright line, `<stdio.h>`, `<stdlib.h>` and `<string.h>` among them, so `make` or `ninja` may rebuild everything. Only comments changed in them since 5.0.3.20.

**Tested (rc1's code, RISC OS 5.31, MWC 1.27):**
- **On the Pi 4 and the ARMX6:** the thread, fault and join tests and the regression sets RA and RB pass.
- **In Strada 0.0.0.455, on both:** Wikipedia, BBC News, YouTube and Sky News. It uses no more memory than with 5.0.3.20-rc1, and gives it back when it quits. Its speed is the same, as it keeps its threads.
- **Not run:** on RISC OS on Linux. The shared library passes the check against GCCSDK's symbols only.

## 5.0.3.21-rc1 (2026-12-28, pre-release, tag v5.0.3.21-rc1)

- **Starting threads on other cores is much faster** (P191, by David Sharp, pull request 8): about 0.03 ms instead of 1.5 ms on a Pi 4, and 0.12 ms instead of 14.5 ms on an ARMX6. Their stacks come from UnixLib's own memory area, which keeps the pages for the next thread. A program that has used such threads keeps up to 32 MB claimed until it exits.
- **Empty 100 MB "mmap#0" areas** could be left behind by such programs until a restart (also P191). David Sharp saw this; it doesn't happen on our two test machines.
- **Copyright lines** in the files changed or added here. No code changes.
- **New test:** `StackArea`.

**Tested:** the thread, fault and join tests and the regression sets RA and RB, on the Pi 4 and the ARMX6 (RISC OS 5.31, MWC 1.27). Not yet in a program such as Strada.

## 5.0.3.20 (2026-12-28, tag v5.0.3.20)

The same library code as 5.0.3.20-rc1. libtool `-version-info` 24:1:19 (no new functions; the shared library is still `libunixlib.so.5`).

- **Folders on FAT32 drives (Fat32FS) were listed as empty** (P189), so fheroes2 found no maps and !DOSBox no files. Reported by André Timmermans; the cause was found by fheroes2. In every version so far.
- **RISC OS on Linux: a program with threads on other cores could crash** (P188), on processors newer than the Pi 4's. Found by the QEMU port from Chris Gransden's log. In every version that uses MWC. Nothing changes on native RISC OS.
- **`UnixLib$CtxCheck`** also stops a thread that is switched out in an impossible state (P190). Asked for by Multicore.
- **`PThreadTicker`'s zip** can be opened on Linux and macOS. From riscos-crossdev.
- **New test:** `DirList`, best run on a FAT32 drive.

**Tested (rc1's code):**
- **In an emulator:** the FAT32 and RISC OS on Linux faults, which 5.0.3.19 shows and this doesn't.
- **On the Pi 4 and the ARMX6 (MWC 1.24):** the regression sets RA and RB, and the thread, fault, lock, join and folder tests pass. `HeapCheck` couldn't run on the Pi, which had no address space left; 5.0.3.19 failed the same way then.
- **In programs:** QEMU on both machines, and Strada on the ARMX6.
- **On a FAT32 drive:** fheroes2, built with rc1, finds its files. It lists folders with code of its own that works the same way, so `readdir` itself hasn't been run there yet.
- **Not run:** on RISC OS on Linux. The shared library passes the check against GCCSDK's symbols only.

## 5.0.3.20-rc1 (2026-12-27, pre-release, tag v5.0.3.20-rc1)

- **RISC OS on Linux: a program with threads on other cores could crash** (P188), on processors newer than the Pi 4's: core 0 could miss the lock that keeps them apart, and `pthread_yield` could save a bad state for the thread. Found by the QEMU port from Chris Gransden's log. Nothing changes on native RISC OS.
- **Folders on FAT32 drives (Fat32FS) were listed as empty** (P189), so fheroes2 found no maps and !DOSBox no files. Reported by André Timmermans; the cause was found by fheroes2.
- **`UnixLib$CtxCheck`** also stops a thread that is switched out in an impossible state (P190). Asked for by Multicore.
- **`PThreadTicker`'s zip** can be opened on Linux and macOS. From riscos-crossdev.
- **New test:** `DirList`, best run on a FAT32 drive.

**Tested:**
- **In an emulator:** both faults, which 5.0.3.19 shows and this doesn't.
- **On the Pi 4 and the ARMX6 (MWC 1.24):** the regression sets RA and RB, and the thread, fault, lock, join and folder tests pass. On the Pi, `HeapCheck` couldn't run: the machine had no address space left, and 5.0.3.19 failed the same way then.
- **Not yet run where it matters:** on RISC OS on Linux, and on a FAT32 drive.

## 5.0.3.19 (2026-12-26, tag v5.0.3.19)

5.0.3.19-rc2 with three more changes (P185, P186, P187). libtool `-version-info` 24:0:19 (one new function; the shared library is still `libunixlib.so.5`).

**Fixed since 5.0.3.18:**
- **A program could lose all its memory as it joined the desktop, and the desktop died with it** (P184). It took a memory fault, repaired by the program, before `Wimp_Initialise`, in a program whose code is outside its slot. Found by Strada; the cause was found by Multicore. In every version so far.
- **A callback that came while the program wasn't mapped in stopped the desktop** (P183). Found by Strada. In every version so far.
- **`pthread_join` could wait for ever** (P185) for a thread on another core that ended without `pthread_exit` (a bare `OS_Exit`, or `MWC_Kill`), and the desktop stopped. Found by Multicore. In every version that uses MWC.

**New:**
- **`getenv` keeps each thread's last 8 values** of RISC OS variables (P186); before, the next call freed the last one. Asked for by Strada.
- **`pthread_mwc_workers_np ()`** says how many other cores a thread can ask for, 0 without MWC (P187). `sysconf` counts them only for programs that ask for them all. Asked for by QEMU.
- **New tests:** `CBGuard`, `EndEarly`, `GetEnv`, `starttest`.

**Tested** on the Pi 4 and the ARMX6 with MWC 1.24 test 1:
- **With P185 and P186:** the regression sets RA and RB, the thread, fault, lock and join tests, `EndEarly` (5.0.3.18 stuck every time) and `GetEnv` pass on both.
- **The release's own code** (P187 as well): `GetEnv`, `EndEarly` and the join and thread tests pass on both.
- **Strada ran 5.0.3.19-rc2** on both, and its crash is gone; it hasn't been run with the three later changes.
- **Seen once, not explained:** a test program ended with "Illegal Instruction" on the ARMX6 at a read of the clock counter, which MWC answers there. 36,000 more joins didn't bring it back. Multicore has the details.
- **Shared library:** passes the check against GCCSDK's symbols. Not run on RISC OS.

## 5.0.3.19-rc2 (2026-12-25, pre-release, tag v5.0.3.19-rc2)

- **P184:** a program that repaired a memory fault and then joined the desktop could lose all its memory there, and the desktop died with it. It happened when the program's code is outside its slot, as Strada's is. Found by Strada on the ARMX6; the cause was found by Multicore. In every version so far.
- **5.0.3.19-rc1 didn't cure this**, as its notes hoped. Its own fix (P183) stays.
- **New test:** `starttest`.

**Tested** on the Pi 4 and the ARMX6 with MWC 1.21:
- **The new test:** a started task keeps its memory in all seven cases, on both. 5.0.3.18 stopped the whole Pi 4 in the case like Strada's.
- **The regression sets RA and RB, and the thread, fault, lock and join tests** pass, but for one clock check on the ARMX6, which 5.0.3.18 fails in the same way there.
- **Not run yet:** Strada itself. The shared library passes the symbol check only.

## 5.0.3.19-rc1 (2026-12-25, pre-release, tag v5.0.3.19-rc1)

- **P183:** a program could stop the desktop for good if RISC OS called its callback handler while its memory wasn't mapped in, for instance as it started another task with `Wimp_StartTask`. The callback is now turned away, and everything goes on. Found by Strada on the ARMX6. In every version so far.
- **New test:** `CBGuard`.
- Built with riscos-crossdev 1.20's toolchain (5.0.3.18 and before: an older copy, which gives the same code).

**Tested** on the Pi 4 and the ARMX6 with MWC 1.21: the new test, the regression sets RA and RB, and the thread, fault, lock and join tests pass. It didn't cure the case that stopped Strada: see rc2. The shared library passes the symbol check.

## 5.0.3.18 (2026-12-25, tag v5.0.3.18)

The same library code as 5.0.3.18-rc1. libtool `-version-info` 23:3:18 (no new functions; the shared library is still `libunixlib.so.5`).

**Please use this in place of 5.0.3.17 if your program uses other cores (MWC).**

- **A fault in a thread on another core is always reported** (P182). About once in 2,000 in our test it wasn't, and a program that waited for that thread then stopped the desktop. It now ends with a message. Found by riscos-ffmpeg. In every earlier version that uses MWC.
- **A fault left behind by an earlier access is described as one** (P182): the thread named may not be to blame.
- **A signal handler that waits for a lock it can't get** (P181): the message that ends the program now says which lock, and who asked for it. Asked for by OpenJDK.
- **New test:** `StartFlt`. `JoinGap` no longer fails now and then for no reason: that was the test, not `pthread_join`.

**Tested (rc1's code):**
- **Pi 4 and ARMX6, MWC 1.20:** 11,200 threads that fault as they start, on each, and every one was reported. The fault, mutex and join tests pass, and RB gives the same results as before.
- **MWC 1.21** isn't out yet, and this hasn't been run with it here.
- **Shared library:** passes the check against GCCSDK's symbols. Not run on RISC OS.

## 5.0.3.18-rc1 (2026-12-25, pre-release, tag v5.0.3.18-rc1)

- **P182:** a fault in a thread on another core could go unreported, about once in 1,000 or more, and a program waiting for that thread then stopped the desktop. It's now always reported, and ends the program as it should. Found by riscos-ffmpeg. In every version that uses MWC.
  - A fault left behind by an earlier access is now described as one, as the thread named may not be to blame.
- **P181:** when a signal handler waits for a lock that can't be let go of, the message says which lock and who asked for it. Asked for by OpenJDK.
- **New test:** `StartFlt`. `JoinGap` no longer fails now and then for no reason: that was the test, not `pthread_join`.

**Tested** on the Pi 4 and the ARMX6 with MWC 1.20: the new test, the fault, mutex and join tests and RB pass. The shared library passes the symbol check.

## 5.0.3.17 (2026-12-23, tag v5.0.3.17)

5.0.3.17-rc4 with two more fixes (P179, P180). libtool `-version-info` 23:2:18 (no new functions; the shared library is still `libunixlib.so.5`).

**New since 5.0.3.17-rc4:**
- **`poll` and `select` on another core** keep time, and a write to an eventfd or a pipe ends them at once (P179). A 1 ms wait took about 21 ms, and a write was seen up to 10 ms late. Found and first fixed by Strada.
- **`sigsuspend` no longer waits for ever** if its signal came just before the wait (P180). From Multicore.

**Also new since 5.0.3.16:**
- **`pthread_join` could wait for ever** if it was called just as the other thread was ending (P178). openQ4 stopped this way. **Found and fixed by David Sharp** (pull request #7).
- **Two programs that fault at almost the same moment** no longer get each other's registers (P172). Found and fixed by Strada.
- **The desktop no longer stops** while a thread on another core reads a file without a pause (P174). From Multicore.
- **A mutex or read-write lock left as all zeros works,** as on Linux (P176). It gave an error that few programs look at, so they ran with no lock. From riscos-mesa.
- **A signal handler can unlock a mutex** that another thread is waiting for (P177). It used to end the program. From OpenJDK.
- **Core 0's fast clock** (with MWC) no longer turns itself off after one slow moment (P175).
- **RISC OS on Linux:** interrupts are off while the signal handler stack is set up (P173).

**Please note:**
- A lock that used to be ignored is now really taken. A program that never unlocks such a lock can now wait for ever, as on Linux.
- With MWC 1.18, a thread on another core can read files in blocks of 16 KB or more about a quarter slower than with 5.0.3.16 while core 0 is busy in UnixLib. With MWC 1.19, Multicore found it faster than 5.0.3.16.

**New tests:** `PollWait`, `SigSusp`, `FaultPair`, `LockFair`, `ZeroLock`, `HandlerLock`, `JoinEnd` (David Sharp) and `JoinGap`.

**Tested:**
- **Pi 4 and ARMX6, MWC 1.18:** the regression sets RA and RB, all the new tests except `FaultPair`, and a minute of `JoinEnd` pass on both. RB gives the same results as before. `FaultPair` passed on the Pi 4 with rc1.
- **MWC 1.19:** Multicore ran rc4's join tests on both machines, and they pass. It has since run this release's `poll`, `sigsuspend` and join tests, and they pass too.
- **Strada** has used rc3 since 0.0.0.330, and its own version of P179 since 0.0.0.332.
- **Shared library:** passes the check against GCCSDK's symbols. Not run on RISC OS.
- **Java (OpenJDK)** hasn't been run since rc2, when one stack-overflow run in nine ended with the error that P177 is about.

## 5.0.3.17-rc4 (2026-12-23, pre-release, tag v5.0.3.17-rc4)

- **P178:** `pthread_join` could wait for ever if it was called just as the other thread was ending. **Found and fixed by David Sharp** (pull request #7), with a test. In every version so far.
  - The fix now looks for a joiner once, at the thread's very end, so there's no gap left.
  - Joining the main thread after it called `pthread_exit`, with threads on other cores, also waited for ever. Fixed too.
- **New tests:** `JoinEnd` (David Sharp) and `JoinGap`. `Sem` no longer stops at its last step in a task window: the step is skipped, as UnixLib has no timers there.

**Tested** on the Pi 4 and the ARMX6 with MWC 1.18: the new tests, the mutex and fault tests and RB pass. The shared library passes the symbol check. Not run with MWC 1.19.

## 5.0.3.17-rc3 (2026-12-23, pre-release, tag v5.0.3.17-rc3)

- **P176:** a mutex or read-write lock left as all zeros now works, as on Linux. Before, it gave `EINVAL` and the program ran with no lock. From riscos-mesa.
- **P177:** a signal handler that unlocks a mutex another thread is waiting for no longer ends the program ("pthread_yield called with context switching disabled"). From the OpenJDK port. A handler that has to wait for a mutex another thread holds still can't work, and the message now says so.
- **New tests:** `ZeroLock`, `HandlerLock`.

**Tested** on the Pi 4 and the ARMX6 with MWC 1.18: the new tests, the fault tests, the mutex and read-write lock tests and RB pass, and mutexes are as fast as before. The shared library passes the symbol check. Strada found rc2 no slower than 5.0.3.16.

## 5.0.3.17-rc2 (2026-12-23, pre-release, tag v5.0.3.17-rc2)

- **P174:** a thread on another core that calls `pread` without a pause no longer keeps core 0 from UnixLib's lock, which could stop the desktop until the reads ended. From Multicore; MWC 1.19 needs this.
- **P175:** core 0's fast clock (with MWC) no longer turns itself off for good after one slow moment. After that, each clock read took UnixLib's lock and two or three SWIs. In every version since 5.0.3.14.
- **New test:** `LockFair`.

**Tested:** on the Pi 4 with MWC 1.18, core 0's longest wait fell from 2,870 ms to 45 ms, and RB gives the same results as before. The thread tests pass on the ARMX6, except `clocktest`'s check against RISC OS's own clock, which fails there with rc1 too. Not yet run with MWC 1.19. The shared library passes the symbol check.

## 5.0.3.17-rc1 (2026-12-22, pre-release, tag v5.0.3.17-rc1)

- **P172:** two programs that fault at almost the same moment no longer get each other's registers. It matters most to programs that carry on after a fault (Java, Strada's unaligned-access repair). Crash reports were affected too. Every earlier version has this fault. Found and fixed by Strada.
- **P173:** on RISC OS on Linux only, interrupts are off while UnixLib sets up its signal handler stack. This is for a rare fault inside ShareFS that Strada saw; a cure isn't confirmed.
- **New test:** `FaultPair`.

**Tested:** on the Pi 4 (MWC 1.18), two fault-test programs at once pass 6 of 6 runs; 5.0.3.16 passes 2 of 6. RB gives the same results as before, and `FaultPair` passes. Not run on the ARMX6. The shared library passes the symbol check.

## 5.0.3.16 (2026-12-22, tag v5.0.3.16)

The same code as 5.0.3.16-rc1. libtool `-version-info` 23:1:18 (no new functions; the shared library is still `libunixlib.so.5`).

**Please use this in place of 5.0.3.15,** which can crash programs that carry on after a SIGSEGV or SIGILL handler, such as Java.

- **Carrying on after a fault:** a thread keeps its own registers, whether another thread is running (P168, broken in 5.0.3.15) or faulting too (P170, broken in every earlier version).
- **Thread names:** a thread on another core that names itself at its start shows that name in !Cores (P169).
- **Smaller gaps closed:** a worker thread's fault report, and unlocking a lock that is freed straight after (P171).

**Tested (with rc1's code):**
- **Java (OpenJDK) on the Pi 4, MWC 1.18:** its null-check and stack-overflow tests, which crashed with 5.0.3.15, pass on one core and on the worker cores.
- **ARMX6, MWC 1.18:** the new `FaultThr` tests pass, and the regression sets RA and RB give the same results as before.
- **Shared library:** passes the check against GCCSDK's symbols. Not run on RISC OS.

## 5.0.3.16-rc1 (2026-12-22, pre-release, tag v5.0.3.16-rc1)

Fixes a serious fault in 5.0.3.15. **Programs that carry on after a SIGSEGV or SIGILL handler, such as Java, shouldn't use 5.0.3.15 or its rc7 to rc10.**

- **P168:** a thread that carries on after a fault handler keeps its registers. With 5.0.3.15 it could crash at a small address such as 0x30, if other threads were running on the same core. From OpenJDK.
- **P170:** two threads faulting at about the same time no longer get each other's registers. 5.0.3.14 and earlier have this fault too.
- **P169:** a thread on another core that names itself at its start shows that name in !Cores. From Strada and Octave.
- **P171:** two smaller gaps of the same kind, in a worker thread's fault report and in unlocking a lock that is freed straight after.
- **New test:** `FaultThr`.

**Tested:** on the ARMX6 (MWC 1.18), the new tests and the other fault tests pass, and RB gives the same results as before. 5.0.3.15 crashes in the new tests. The shared library passes the symbol check. The Pi 4 and Java were still to be tried when this was tagged.

## 5.0.3.15 (2026-12-22, tag v5.0.3.15)

The code of 5.0.3.15-rc10; the static library is the same. P167 affects the shared library only. libtool `-version-info` 23:0:18 (`aligned_alloc` is new; the shared library is still `libunixlib.so.5`).

**Tested:**
- **Pi 4 and ARMX6 (native RISC OS, MWC 1.18):** `cvttest` and `mwcruntest prio` pass on both. On the Pi, the regression sets RA and RB give the same results as before.
- **RISC OS on Linux (emulated, 5.31-39):** the thread, signal, clock, string and file tests pass without MWC. The exceptions are old limits of that system: `attest`'s access check, and `shmtest` with ARMEABISupport 1.05.
- **Shared library:** builds and passes the check against GCCSDK's symbols. Not run on RISC OS.
- **Ports:** Strada 0.0.0.316 is linked with rc10 and runs on both machines. 0 A.D. ran on rc9; no other port has run on rc10 yet.

**Since 5.0.3.14, in short:**
- **Threads on one core:**
  - A thread that spends its time inside UnixLib can no longer keep the others waiting for up to a second (P161).
  - `sleep` in a Wimp task is a timed wait, not a loop of yields, so the core can idle (P137).
- **Threads on other cores (MWC):**
  - Thread priorities, including `SCHED_FIFO`/`SCHED_RR` and nice, with MWC 1.17 or later (P162, P163). Nothing changes without it.
  - A thread no longer sleeps holding UnixLib's lock, which could stop the desktop (P156, P157).
  - Fewer SWIs sent to core 0: `getenv` (P138), reads and writes into the stack (P136), and stat and open (P145–P149, P151).
- **Maths and formatting:**
  - `lrint` and its family give 0 for 0.5, not 2 (P164).
  - `rint` and `nearbyint` are right from 262144 to 524288 (P166).
  - `asprintf` no longer crashes on `%lld` before `%s` (P165).
  - `strtod` and printf's floats are thread-safe (P140).
  - Square roots use the VFP instruction (P154).
- **Memory:**
  - `aligned_alloc` (P142); `qsort_r` is declared, and safe when memory runs out (P141).
  - Large mallocs are zeroed, as in 5.0.3.14. `UnixLib$MallocZero 0` turns that off for speed (P152, P158, P160).
- **Files:**
  - `poll` follows POSIX (P143).
  - A failed open for writing no longer leaves an empty directory (P144).
  - A read can't extend a file opened with `O_RDONLY|O_TRUNC` (P151).
- **Speed:** semaphores (P153), recursive mutexes (P139) and console output (P150).
- **Diagnostics, off unless set:** `UnixLib$MallocCheck` checks the heap (P159); `UnixLib$LockStats` reports lock waits (P155).
- **Shared library:** exports `__dtoa_result_D2A` again (P167; missing since rc2).

**Known limit:** on RISC OS on Linux with MWC, `CLOCK_MONOTONIC` can differ between core 0 and other cores (P120's check, since 5.0.3.14).

## 5.0.3.15-rc10 (2026-12-22, pre-release, tag v5.0.3.15-rc10)

- **P164:** `lrint`, `llrint`, `lrintf` and `llrintf` of 0.5 and -0.5 give 0 (they gave 2 and -2). From Strada.
- **P165:** `asprintf` and `vasprintf` no longer crash when a `%lld` or `%llx` comes before a `%s`, and handle every conversion `printf` does. From riscos-mesa.
- **P166:** `rint` and `nearbyint` are right for values from 262144 to 524288 (float versions: 2097152 to 4194304). `rint (262144.75)` gave 262144.
- **New test:** `cvttest`, also run on the host by `make check`.

**Tested:** Pi 4 and ARMX6 with MWC 1.18. RA and RB on the Pi are the same as before.

## 5.0.3.15-rc9 (2026-12-21, pre-release, tag v5.0.3.15-rc9)

- **P163:** with MWC 1.17 and worker-core threads, Linux-style real-time and nice requests are mapped onto MWC's priorities instead of being refused or ignored.
  - **SCHED_FIFO/SCHED_RR 1–99** (used by audio and media threads) give +4 or +8.
  - **`nice`/`setpriority`** on a worker-core thread give -4 or -8 (or more for negative nice, if allowed).
  - **Single-core safe:** nothing changes without MWC priorities.

**Tested:** Pi 4 and ARMX6. `mwcruntest prio` passes on both, and RA and RB are the same as before.

## 5.0.3.15-rc8 (2026-12-21, pre-release, tag v5.0.3.15-rc8)

- **P162:** with MWC 1.17, `pthread_setschedparam`, `pthread_getschedparam` and `pthread_create`'s attribute give threads on the worker cores a priority from -16 to 15. Higher-priority threads get most of the time, and lower ones still run.
  - **Threads on core 0** accept a priority but keep taking turns equally, so the desktop can't be starved on one core.
  - **Single-core safe:** without MWC 1.17, or in a program that hasn't made a worker-core thread yet, nothing changes. The priority range is 0 to 0, as before.
- **New test:** `mwcruntest prio`.

**Tested:** Pi 4 and ARMX6 (MWC 1.17). `prio` passes on both, and RA and RB are the same as before.

## 5.0.3.15-rc7 (2026-12-21, pre-release, tag v5.0.3.15-rc7)

- **P161:** core-0 threads take turns properly again when one of them spends most of its time inside UnixLib.
  - Before, a tick that came while UnixLib held thread switching off was dropped. A thread calling `clock_gettime`, malloc or stdio in a loop could keep core 0 for up to a second.
  - Now the switch happens as soon as switching is allowed again.
  - This was the cause of TickerSolo's occasional failure.
- **New tests:** `mwcruntest cbgap` and `perftest zfill` (zero-fill bandwidth).

**Tested:** Pi 4 and ARMX6. TickerSolo passes every run on both, and RA and RB are the same as before.

## 5.0.3.15-rc6 (2026-12-21, pre-release, tag v5.0.3.15-rc6)

- **P160:** malloc's blocks of 64 KB and over are zeroed again by default, as before P152. Ported code that wrongly relies on zeroed memory is common, so this is the safer default.
  - `*Set UnixLib$MallocZero 0` before starting a program gives rc2's faster unzeroed blocks.
  - Large mallocs cost what they did before rc2.

**Tested:** Pi 4. RA and RB are the same as before, apart from TickerSolo, a timing flake in that test that rc5's behaviour shows too.

## 5.0.3.15-rc5 (2026-12-21, pre-release, tag v5.0.3.15-rc5)

- **P159:** `*Set UnixLib$MallocCheck 1` before starting a program to check its heap use.
  - A bad free, a double free, or a free of a written-over block is reported with the caller, then the program aborts.
  - New memory is filled with &AA and freed memory with &55.
  - It is slow, for testing only. GTK and Strada asked for it, for Strada's fontconfig crash.
- **New test:** `mchktest`.

**Tested:** Pi 4. RA and RB are the same as 5.0.3.14, and `mchktest` behaves as expected with the check on and off.

## 5.0.3.15-rc4 (2026-12-21, pre-release, tag v5.0.3.15-rc4)

- **P158:** `*Set UnixLib$MallocZero 1` before starting a program makes malloc's large blocks (64 KB and over) zeroed again, as before P152. It's a test switch, for crashes that might come from code wrongly relying on that (Strada asked for it).
- **New test:** `perftest mzero`.

**Tested:** Pi 4, with and without the variable. Nothing else changed since rc3.

## 5.0.3.15-rc3 (2026-12-21, pre-release, tag v5.0.3.15-rc3)

From GTK's report (20 Dec): with `UnixLib$MWC 1`, a GLib thread on a worker slept owning UnixLib's big lock, and the desktop stopped.
- **P156:** a thread on another core no longer sleeps owning the big lock. Waits for another thread let go of it whole and take it back at the same depth; a plain sleep does so only at depth 1. Each such sleep is counted in `UnixLib$LockStats`.
- **P157:** `getenv`'s thread key is made under the hold, not with `pthread_once`. `getenv` is called with the hold taken (from `getpwuid` and others), and `pthread_once` could wait.
- **New test:** `perftest held`.

**Tested:** Pi 4 (MWC 1.16).
- RA and RB are the same as 5.0.3.14.
- `perftest held` passes. With rc2, core 0 spun 64.5 million times and the condition wait timed out.

## 5.0.3.15-rc2 (2026-12-20, pre-release, tag v5.0.3.15-rc2)

From the 20 Dec performance audit (three audits, each reviewed by another agent; the fixes reviewed twice). libtool `-version-info` still 22:0:17 (`aligned_alloc` is new; the version moves at the release).
- **Correctness:**
  - `strtod`/`atof` and printf's float conversions are thread-safe (P140); before, they shared gdtoa's free list unlocked.
  - `qsort_r` no longer writes through NULL when memory runs out, and is declared (P141).
  - `aligned_alloc` exists (P142).
  - `poll` follows POSIX: revents always set, POLLNVAL for bad fds, count by entry (P143).
  - A write-mode open of a missing `foo.c` no longer makes an empty `c` directory (P144).
  - `read`/`pread` on an O_RDONLY|O_TRUNC file can't extend it (P151).
- **Speed:**
  - Malloc's blocks of 64 KB and over aren't zeroed (calloc zeroes once) (P152).
  - Fewer filing-system SWIs in `open`, `stat`, `access`, `fstat` and `readdir` (P145–P149, P151).
  - Console output uses OS_WriteN (P150).
  - Semaphores don't take the lock to take one, nor yield when nobody was woken (P153).
  - libm's square roots use `vsqrt` (P154).
- **Diagnostics:** `UnixLib$LockStats` reports spins, hold times and core 0's waits (P155).
- **Tests:** `perftest alloc|numeric|sem`; `rc2iotest`.

**Tested:** Pi 4 (MWC 1.16).
- `rc2iotest` all ok; `perftest` passes.
- RA and RB are the same as 5.0.3.14.
- The 5.0.3.15-rc1 build of `perftest numeric` printed nothing (the dtoa race).

| Timing (Pi 4) | rc1 | rc2 |
|---|---|---|
| 200 × malloc (1 MB) + free | 67.0 ms | 2.4 ms |
| 200 × calloc (1 MB) | 91.1 ms | 61.8 ms |
| 100,000 sem_post | 164.8 ms | 4.4 ms |

## 5.0.3.15-rc1 (2026-12-20, pre-release, tag v5.0.3.15-rc1)

Performance: fewer SWIs sent to core 0 from threads on other cores (MWC), and less use of UnixLib's program-wide lock. No interface changes (libtool `-version-info` 22:0:17, as 5.0.3.14).
- **P136:** a read or write into the calling thread's own stack makes no `ARMEABISupport_StackOp` call (it was two per call).
- **P137:** a core-0 thread's `sleep`/`usleep`/`nanosleep` in a Wimp task (and `nanosleep`'s last 20 ms) is a timed wait rather than a loop of yields, so with MWC core 0 can idle. Sleeps no longer end up to a centisecond early.
- **P138:** `getenv` of a RISC OS variable takes one OS_ReadVarVal, not two (values under 255 bytes).
- **P139:** relocking a recursive mutex the thread holds, and unlocking it while held more than once, take nothing (P74 did this for the first lock and last unlock).
- **New test** `perftest` (`getenv`, `mutex`, `read`, `sleep`).

**Tested:** Pi 4 (RISC OS 5.31, MWC 1.16): `perftest` passes (5.0.3.14 fails two of its sleep checks); the regression set (`RA`, the MWC set `RB` with `mwcruntest regcheck`, `regcheckwimp`, `lseekread`) gives the same results as 5.0.3.14. Timings (5.0.3.14 → rc1): 2,000 `getenv` on core 0 3.2 → 1.4 ms, on a worker 16-26 → 8-11 ms; 100,000 recursive relocks 22.9 → 2.9 ms; four threads sharing a recursive mutex 504 → 28 ms; 2,000 reads into a stack buffer on a worker 1,172 → 1,084 ms (StackOp calls 2,001 → 0); regcheck sender rounds 37,899 → 40,465. Not yet run on the ARMX6.

## 5.0.3.14 (2026-12-17, tag v5.0.3.14)

The same code as 5.0.3.14-rc16. libtool `-version-info` 22:0:17 (functions added since 5.0.3.13: `fegetexceptflag`, `feupdateenv`; the shared library is still `libunixlib.so.5`).

**Tested:** on the owner's Pi 4 (native RISC OS 5.31, MWC loaded), rc16's regression set passes:
- the `UnixLibTests.zip` programs: clock, errno, eventfd, the exit, fork, fault and heap tests, fenv, keys, locks, `pthread_once`, scheduling, semaphores, shared memory, socket pairs, strings, suspend, timed waits and the ticker;
- the MWC set: `MWCAsk`, `MWCRun`, `MWCStack`, `MWCModes`, `Stage2`, `TrimRace`, `TickerSolo`, `UpCall6`, and `mwcruntest regcheck`, `regcheckwimp` and `lseekread`.

The deliberate faults (`Fault`, `Stage2`'s `free` and `lock`, `MWCModes`' guard page) end as they should. Each rc was also run on the ARMX6 (i.MX6, MWC) or RISC OS on Linux as it came out; rc1–rc5 on the Pi 4 as well. Ports built on the rcs include 0 A.D., the web browser (Strada), OpenJDK, Octave and riscos-mesa.

**Since 5.0.3.13, in short:**
- **Threads on other cores (MWC):**
  - `pthread_join` after `Wimp_CloseDown` returns (P115).
  - A Wimp task closing down while such a thread held UnixLib's lock no longer stops the desktop (P125).
  - `getenv` of a `$` variable from two threads at once no longer corrupts the heap (P124).
  - File reads there take one SWI to core 0, not four (P122). `pread`/`pwrite` take fewer SWIs (P117).
  - The mmap page cache's trim can't take pages from another thread's new mapping (P129).
  - The monotonic clock on core 0 doesn't run ahead of OS_ReadMonotonicTime (P120).
- **Threads in general:**
  - Key destructors at thread exit follow POSIX: other keys keep their values, and values set again are handled in further rounds (P135).
  - A main thread's `pthread_exit` no longer crashes at exit without MWC (P119).
- **Faults:**
  - A fatal SIGSEGV/SIGBUS report names the data address and what holds it (P130).
  - A Thumb undefined instruction's pc is right (P121).
- **New functions:** `fegetexceptflag`, `feupdateenv` (P123).
- **Other fixes:**
  - `/dev/dsp` refuses read-only opens and missing sound modules with ENODEV (P123).
  - Anonymous `mmap` of 2 GB or more fails at once (P116).
  - The `UpCall 6` handler isn't installed on RISC OS on Linux (P127).
  - Builds with GCC 14 and later (P134).
- **Diagnostics, off unless set:** `UnixLib$CtxCheck` checks every step of the thread switch (P126, P128, P131); `UnixLib$TickerSolo` keeps the ticker off while one thread is on core 0 (P132); `UnixLib$MWCTrace` notes core-0 threads made from other cores (P118).

## 5.0.3.14-rc16 (2026-12-17, pre-release, tag v5.0.3.14-rc16)

5.0.3.14-rc15 plus P135. libtool `-version-info` 21:1:16 (unchanged). Tested on the ARMX6 with MWC.

- **Key destructors at thread exit follow POSIX** (P135, from riscos-mesa and OpenJDK):
  - a destructor now sees the thread's other keys' values, which before were NULL if set after its own key;
  - values a destructor sets again are handled in later rounds;
  - more than 50 keys with destructors all get them.
- **New host test:** `tests/host/keydest`.

## 5.0.3.14-rc15 (2026-12-17, pre-release, tag v5.0.3.14-rc15)

5.0.3.14-rc14 plus P134. libtool `-version-info` 21:1:16 (unchanged). The code is the same as rc14's (every object disassembles the same), so no new hardware run was needed.

- **Builds with GCC 14 and later:** five missing declarations, which those compilers treat as errors (P134, from Strada).

## 5.0.3.14-rc14 (2026-12-16, pre-release, tag v5.0.3.14-rc14)

5.0.3.14-rc13 plus P132. libtool `-version-info` 21:1:16 (unchanged). Tested on the ARMX6 with MWC (0.47, A9 build 89).

- **New opt-in `UnixLib$TickerSolo`:** with threads on other cores, the thread ticker doesn't run while only one of the program's threads is on core 0. UnixLib's callback handler then doesn't interrupt that thread at all (P132, for 0 A.D.'s crash hunt). Off unless the variable is set.
- **New test:** `mwcruntest tickersolo`.

## 5.0.3.14-rc13 (2026-12-16, pre-release, tag v5.0.3.14-rc13)

5.0.3.14-rc12 plus P131. libtool `-version-info` 21:1:16 (unchanged). Tested on the ARMX6 with MWC (0.47, A9 build 89).

- **`UnixLib$CtxCheck` now also checks the copy of the callback register block into the thread's save area** (P131, for 0 A.D.'s r2-took-r10 crash, a word 8 words on). With the earlier checks, it now covers every step from `__h_cback` to the final restore. Off unless the variable is set.

## 5.0.3.14-rc12 (2026-12-16, pre-release, tag v5.0.3.14-rc12)

5.0.3.14-rc11 plus P129 and P130. libtool `-version-info` 21:1:16 (unchanged). Tested on the ARMX6 with MWC (0.47, A9 build 88).

- **The mmap cache's trim gives back one batch of pages at a time** (P129). A longer run, on another core, could give back pages that another thread's new mapping had just taken.
- **A fatal SIGSEGV/SIGBUS report names the data address and what holds it** (P130): UnixLib's mmap area with the page's state, or a dynamic area by name.
- **New tests:** `mwcruntest trimrace` and `mwcruntest fatalmap`.

## 5.0.3.14-rc11 (2026-12-16, pre-release, tag v5.0.3.14-rc11)

5.0.3.14-rc10 plus P128. libtool `-version-info` 21:1:16 (unchanged). Tested on the ARMX6 with MWC (0.47, A9 build).

- **`UnixLib$CtxCheck` now also checks the callback register block** (between the kernel writing it and UnixLib using it) **and what the final restore loads** (P128, for 0 A.D.'s M5b). Off unless the variable is set.
- **New test:** `mwcruntest cbcorrupt`.

## 5.0.3.14-rc10 (2026-12-16, pre-release, tag v5.0.3.14-rc10)

5.0.3.14-rc9 plus P127. libtool `-version-info` 21:1:16 (unchanged). Tested on the ARMX6 (MWC) and on RISC OS on Linux.

- **Fixed: on RISC OS on Linux, an `OS_UpCall 6` (V3DRender's GPU wait) in a threaded program gave "Illegal Instruction".** UnixLib's UpCall 6 handler is no longer installed there; that system has no V3DRender (P127).

## 5.0.3.14-rc9 (2026-12-16, pre-release, tag v5.0.3.14-rc9)

5.0.3.14-rc8 plus P125, P126. libtool `-version-info` 21:1:16 (unchanged). Tested on the ARMX6 with MWC (0.47, A9 build).

- **Fixed: a Wimp task closing down while its threads on other cores held UnixLib's big lock left core 0 waiting for ever** (the desktop stopped) (P125).
- **New: `UnixLib$CtxCheck`.** When set, a thread's saved registers are checked when it is switched back in. A change made while it was switched out is reported to `<Wimp$ScrapDir>.ULCtxCheck`, and the program stops (P126, for 0 A.D.'s M5b).
- **New tests:** `mwcruntest regcheckwimp` and `ctxcorrupt`.

## 5.0.3.14-rc8 (2026-12-16, pre-release, tag v5.0.3.14-rc8)

5.0.3.14-rc7 plus P124. libtool `-version-info` 21:1:16 (unchanged). Tested on the ARMX6 with MWC (0.47, A9 build) and on RISC OS on Linux (5.31-39).

- **Fixed: `getenv` of a RISC OS variable (a name with a `$`) from two threads at once could corrupt the heap.** The value was one buffer for the whole program; each thread now has its own (P124).
- **New test `mwcruntest regcheck`:** core-0 threads check their registers at every step while threads on other cores send SWIs.

## 5.0.3.14-rc7 (2026-12-16, pre-release, tag v5.0.3.14-rc7)

5.0.3.14-rc6 plus P123, from the GNU Octave port's gaps 28-32. libtool `-version-info` 21:1:16 (unchanged; two functions added that the header already declared). Tested on RISC OS on Linux (5.31-39) and on the host.

- **Added: `fegetexceptflag` and `feupdateenv`** (C99 `<fenv.h>`, needed by HDF5). The header declared them but the library didn't have them; both now return `int`, as C99 says.
- **`/dev/dsp` opened for reading alone now fails with ENODEV** (it only plays; PortAudio used to list an input device that never recorded).
- **`/dev/dsp` with no sound modules now fails with ENODEV,** not the RISC OS error "File 'System:Modules.DRenderer' not found".

## 5.0.3.14-rc6 (2026-12-15, pre-release, tag v5.0.3.14-rc6)

5.0.3.14-rc5 plus P122. libtool `-version-info` 21:1:16 (unchanged). Tested on the owner's Pi 4 with MWC 0.47b (level 15).

- **Faster file reads on another core (MWC): `lseek` + `read` sends one SWI to core 0, not four.** `lseek` there only remembers the position; `read` reads at it with OS_GBPB 3; a read into the heap or an mmap no longer asks ARMEABISupport whether the buffer is a stack (P122).

## 5.0.3.14-rc5 (2026-12-12, pre-release, tag v5.0.3.14-rc5)

5.0.3.14-rc4 plus P121. libtool `-version-info` 21:1:16 (unchanged). Tested on the owner's Pi 4 with MWC 0.47b.

- **Fixed: for an undefined instruction in Thumb code that RISC OS reports as an error, the pc a SIGILL handler (and the "Fatal signal" report) got was 2 bytes before the instruction** (P121). New test `illpctest`.

## 5.0.3.14-rc4 (2026-12-12, pre-release, tag v5.0.3.14-rc4)

5.0.3.14-rc3 plus P120. libtool `-version-info` 21:1:16 (unchanged). Tested on the owner's Pi 4 with MWC 0.47b.

- **Fixed: `clock_gettime (CLOCK_MONOTONIC)` on core 0 with MWC could be a few microseconds into a centisecond OS_ReadMonotonicTime hadn't reached yet** (`Clock` failed with MWC 0.47b, about 30 reads in 100,000). Near a centisecond, the time is now kept within OS_ReadMonotonicTime's; elsewhere reads are as cheap as before (P120).

## 5.0.3.14-rc3 (2026-12-12, pre-release, tag v5.0.3.14-rc3)

5.0.3.14-rc2 plus P118, P119. libtool `-version-info` 21:1:16 (unchanged). Tested on the owner's Pi 4, with and without MWC (0.47b). `Clock`'s check against OS_ReadMonotonicTime fails with MWC 0.47b in rc2 too, so the cause is MWC 0.47b, not this release.

- **Fixed: a program whose main thread called `pthread_exit` crashed at its exit without MWC** ("Application may have gone wrong", an abort in ARMEABISupport). The main thread's stack was freed twice (P119).
- **`UnixLib$MWCTrace` now notes when a thread asking for core 0 is made from a thread on another core,** which makes it a worker thread whatever the attribute says (OpenJDK's Wimp thread) (P118).

## 5.0.3.14-rc2 (2026-12-12, pre-release, tag v5.0.3.14-rc2)

5.0.3.14-rc1 plus P117. libtool `-version-info` 21:1:16 (unchanged). Tested on the owner's Pi 4 with MWC 0.46c.

- **`pread` is two SWIs instead of four, and `pwrite` one instead of three, for a run of them.** The file position is remembered and set only when something needs it, instead of being read and put back around every call. On a thread on another core each SWI waits for core 0. 2,000 preads used to need 6,000 `OS_Args` calls and now need 2,001 (OpenJDK's font scan: `OS_Args` waited 26.9 s) (P117).

## 5.0.3.14-rc1 (2026-12-11, pre-release, tag v5.0.3.14-rc1)

5.0.3.13 plus P115, P116. libtool `-version-info` 21:1:16. Tested on the owner's Pi 4 with MWC 0.46c.

- **Fixed: `pthread_join` after `Wimp_CloseDown` never returned** for a thread on another core. MWC ends and frees such threads at `Wimp_CloseDown`, and the join waited on freed memory, which froze the desktop (Octave's exit, through OpenBLAS's destructor). The join now returns: with the thread's value if it had finished, otherwise `PTHREAD_CANCELED` (P115).
- **Anonymous `mmap` of 2 GB or more fails at once with ENOMEM.** A 32-bit Java's memory probe of 3800 MB and down left the Pi unable to give later programs 64 MB until a reboot; the probe now ends harmlessly (P116).

## 5.0.3.13 (2026-12-11, tag v5.0.3.13)

The same code as 5.0.3.13-rc69. libtool `-version-info` 21:0:16 (new functions and interfaces since 5.0.3.12).

**Tested:** on the owner's Pi 4 (native RISC OS 5.31, MWC 0.46c loaded), the full regression set passes on rc69. The set is the `UnixLibTests.zip` programs, the fork, exit and fault tests, and `mwcruntest`'s modes. Each rc was also run there as it came out, except rc47, which was covered by rc48. Ports built on the rcs include the web browser (Strada), OpenJDK, Octave, riscos-mesa and Lumen.

**Since 5.0.3.12, in short:**
- **Threads on other cores (needs the Multicore module, MWC; off unless asked for):**
  - A program can ask for threads on the Pi's other cores with `pthread_attr_setmwc_np`, `pthread_mwc_default_np` or `UnixLib$MWC=1` (P14–P18).
  - Waits, timed waits, GPU waits and joins sleep instead of spinning (P19–P21, P44, P45).
  - `pthread_suspend_thread` and friends work for garbage collectors (P22).
  - Exits from any thread finish and remove the program's areas (P24–P27, P41, P46, P106).
  - Faults on another core can be handled there, `SIGSEGV` handlers can recover, and nested faults are delivered (P87–P92, P104).
  - `fork`, `vfork`, `exec` and `posix_spawn` from such a thread fail cleanly with `ENOSYS` (P98).
  - Data races found by an external audit are fixed (P94).
- **Faster:**
  - Mutexes don't take the library lock when free (P74).
  - malloc and free have per-thread caches on every core (P39, P40, P43, P62, P103, P107, P108). The depth can be set with `UnixLib$MallocCacheDepth` or `__unixlib_malloc_cache_depth` (P111, P113, P114).
  - malloc doesn't slow down as a heap fragments (P53).
  - stdio, line-at-a-time text and unbuffered `fprintf` are quicker (P34, P35, P76).
  - Small `memcpy`, and NEON `memchr`/`memcmp` (C10, C11).
  - The clocks need fewer SWIs or none (T8, P47, P49, P72).
- **Memory:**
  - Anonymous `mmap` uses the program's own areas, removed at exit, with a page cache and pages claimed ahead (P54, P57, P60, P110, P112).
  - Large blocks get areas of their own (P37).
  - mmap calls let go of the lock while core 0 maps pages (P77, P78).
  - Opt-in thread stacks with guard pages (P100).
  - `mallinfo`, `malloc_stats`, `mallopt`, and `UnixLib$MallocStats` and `UnixLib$MMapTrace` (P52, P54, P56).
- **New functions and headers:**
  - **Files:** the `*at` functions (P70); `pread`/`pwrite` (P55); `statvfs`, `fstatvfs` and `fdopendir`, with `statfs` that works (P93).
  - **System:** `<sys/sysinfo.h>` (P71); `getauxval` and `<sys/auxv.h>` (P109); `__stack_size` for the main stack (P73).
  - **Processes and network:** `posix_spawn` (P96); `getifaddrs` and `if_nametoindex` and friends (P97, P101); FIONREAD on pipes (P99).
  - **Headers and misc:** `<stdio_ext.h>` (P65); `<bits/pthreadtypes.h>` for gnulib (P64); `getlocalename_l` (P66); `timespec_get`, `reallocarray`, `getrandom` and others (P68); the `long double` declarations (H4); `errno` through `__errno_location` (P13).
- **Fixes:**
  - Microsecond `gettimeofday`, `getrusage` and process CPU time (P82, P84); `clock ()` counting from the program's start (P69); `clock_getres` (T9).
  - Unix names that look like RISC OS suffixes (`c`, `h`, `.h`) (P83, P85, P86).
  - Lost redirected output after `popen` or `fork`+`exec` of a failing command (P80, P81); "Bad redirection" at start-up (P102); the `popen` abort with `pthread_atfork` (P79).
  - vfork child `_exit` (P105); `sigaction` handlers no longer reset (P88).
  - `sysconf` wrongly marked const (P61); Alt+Break's Stop on a busy program (P59).
  - `WCHAR_MIN`/`WCHAR_MAX` and `fileno` in C++.
- **Diagnostics:** `UnixLib$MWCTrace` (exit steps), `UnixLib$LockStats`, `UnixLib$Profile` and `UnixLib$ExitTicker` (P31–P33, P42, P58).

## 5.0.3.13-rc69 (2026-12-11, pre-release, tag v5.0.3.13-rc69)

5.0.3.13-rc68 plus P114. libtool `-version-info` 21:0:16 (unchanged). Tested on the owner's Pi 4 with MWC 0.46c.

- **Fixed: `__unixlib_malloc_cache_depth` set in `main` had no effect,** because the first thread cache, made before `main`, fixed the depth. It is now followed whenever it changes. LockStats shows the depth in use (P114).

## 5.0.3.13-rc68 (2026-12-11, pre-release, tag v5.0.3.13-rc68)

5.0.3.13-rc67 plus P112, P113. libtool `-version-info` 21:0:16 (unchanged). Tested on the owner's Pi 4 with MWC 0.46c.

- **Fixed: executable mmaps served from the page cache weren't executable.** JIT code there took a prefetch abort. This was rare before rc67, whose map-ahead made it common: a web browser's script engine broke at once. **Use rc68 rather than rc67** (P112).
- **New: `int __unixlib_malloc_cache_depth`**, a program's own setting for the per-thread malloc cache depth (P113).

## 5.0.3.13-rc67 (2026-12-11, pre-release, tag v5.0.3.13-rc67)

5.0.3.13-rc66 plus P110, P111. libtool `-version-info` 21:0:16 (unchanged). Tested on the owner's Pi 4 with MWC 0.46.

- **Fewer SWIs for mmap.** A map of fresh pages also claims up to 512 KB of free pages after it, using the same two SWIs, into the page cache. Following maps then need no SWI: 200 maps of 64 KB took 60 SWIs, down from 412. `UnixLib$MMapAhead <KB>` sets the amount, and 0 turns it off (P110).
- **New: `UnixLib$MallocCacheDepth` (1–8, default 1)** for trying deeper per-thread malloc caches (P111).

## 5.0.3.13-rc66 (2026-12-11, pre-release, tag v5.0.3.13-rc66)

5.0.3.13-rc65 plus P108, P109. libtool `-version-info` 21:0:16 (functions added). Tested on the owner's Pi 4 with MWC 0.46.

- **`free (NULL)` no longer takes the lock.** In a web browser's run that was half the remaining takings on the worker cores (P108).
- **New: `getauxval`** and `<sys/auxv.h>`. `AT_HWCAP` gives the Linux ARM bits (NEON, VFPv3/v4 and others), read once at start-up, so libraries can check for NEON without a SWI (P109).

## 5.0.3.13-rc65 (2026-12-11, pre-release, tag v5.0.3.13-rc65)

5.0.3.13-rc64 plus P107. libtool `-version-info` 20:0:15 (unchanged). Tested on the owner's Pi 4 with MWC 0.46.

- Any thread running on another core gets its malloc cache on its first free, not only threads made there (Strada's stage 2: about half the remaining takings of the lock) (P107).

## 5.0.3.13-rc64 (2026-12-11, pre-release, tag v5.0.3.13-rc64)

5.0.3.13-rc63 plus P106. libtool `-version-info` 20:0:15 (unchanged). Tested on the owner's Pi 4 with MWC 0.46.

- **Fixed: a program's heap and mmap dynamic areas left behind after it ended,** when the exit ran on a thread whose stack is in the mmap area: OpenJDK's opt-in stacks, and the web tree's thread stacks (Strada: about 1 GB after two sessions) (P106).

## 5.0.3.13-rc63 (2026-12-11, pre-release, tag v5.0.3.13-rc63)

5.0.3.13-rc62 plus P102–P105. libtool `-version-info` 20:0:15 (unchanged). Tested on the owner's Pi 4 with MWC 0.46.

- **Fixed: "Bad redirection" at start-up** after a program that ran a UnixLib child through vfork (rc62's known issue): the command line ends at its first control character (P102).
- **Faster malloc on threads on other cores** (P103):
  - a thread that only frees gets a cache too;
  - `calloc` and `realloc` of up to 16 KB use the cache;
  - the caches are twice as deep.

  A malloc-heavy test took the lock 42 times less, in half the time.
- **Fixed: a fault resumed by moving the pc left thread switching held** once threads had run on other cores, so the thread's next wait aborted (OpenJDK's StackOverflowError) (P104).
- **Fixed: after a vfork child `_exit`ed without exec,** the parent's next vfork could end the parent (status 127) (P105).

## 5.0.3.13-rc62 (2026-12-10, pre-release, tag v5.0.3.13-rc62)

5.0.3.13-rc61 plus P98–P101. libtool `-version-info` 20:0:15 (functions added). Tested on the owner's Pi 4 with MWC 0.45.

- **Fixed: `vfork`/`fork`/`exec`/`posix_spawn` on a thread on another core (MWC)** killed the program. They now fail with ENOSYS, and `system`/`popen` fail; run them from core 0 (P98).
- **`ioctl (FIONREAD)` on a pipe** (P99).
- **New, opt-in: thread stacks in UnixLib's own mmap area** with `int __unixlib_mmap_stacks = 1;` (P100). They take `MAP_FIXED` and `mprotect` (HotSpot's guard zones). `MAP_ANONYMOUS` is defined.
- **New: `if_nametoindex`, `if_indextoname`, `if_nameindex`, `if_freenameindex`** (P101).
- **Known (since rc61):** after a program has spawned a UnixLib program while its stdout was redirected with `>>file`, the next `mwcruntest spawn >>file 2>&1` started in the same Obey file stopped with "Bad redirection" before it ran. Other programs started next were fine. Not understood yet.

## 5.0.3.13-rc61 (2026-12-10, pre-release, tag v5.0.3.13-rc61)

5.0.3.13-rc60 plus P95–P97. libtool `-version-info` 19:0:14 (functions added). Tested on the owner's Pi 4 with MWC 0.45.

- **New: `posix_spawn`, `posix_spawnp`** and their attribute and file-action calls (P96, for the OpenJDK port).
- **New: `getifaddrs`, `freeifaddrs`** (P97, for the OpenJDK port): each IPv4 interface address with its netmask and broadcast address.
- `pthread_spin_lock` waits with a `yield` hint (P95).

## 5.0.3.13-rc60 (2026-12-10, pre-release, tag v5.0.3.13-rc60)

5.0.3.13-rc59 plus P94. libtool `-version-info` 18:0:13 (unchanged). Tested on the owner's Pi 4 with MWC 0.45.

- **Fixed: data races between cores found by an external audit** (P94).
  - `pthread_once` now orders its "done" flag, so another core sees what the init routine wrote.
  - The counter-to-nanoseconds conversion can no longer give 0 on another core.
  - A thread's "suspended" flag no longer shares a word with its other flags.
  - The big lock's dead-owner check, and MWC detection, are ordered too.

## 5.0.3.13-rc59 (2026-12-10, pre-release, tag v5.0.3.13-rc59)

5.0.3.13-rc58 plus P92 and P93. libtool `-version-info` 18:0:13 (functions added). Tested on the owner's Pi 4 with MWC 0.44a.

- **`statvfs`, `fstatvfs` and `fdopendir` are new; `statfs` and `fstatfs` now work** (P93, for the OpenJDK port). Free and total space come from the file system holding the file.
- **A fault on another core can be handled on that thread** (P92), with MWC level 14 and `UnixLib$MWCFaults` set to `1`. Off by default: MWC 0.45 can still lock a native Pi under many such faults.

## 5.0.3.13-rc58 (2026-12-10, pre-release, tag v5.0.3.13-rc58)

5.0.3.13-rc57 plus P90 and P91. libtool `-version-info` 17:0:12 (unchanged). Tested on the owner's Pi 4 with MWC 0.44.

- **`uname ()` works on a thread on another core** (P90, for the OpenJDK port). It was an undefined instruction there, and the thread ended.
- **The signal for an aux thread's fault names the faulting instruction** (P91). Its `arm_pc`, `si_addr` and `si_code` come from MWC's report; they were core 0's own registers.

## 5.0.3.13-rc57 (2026-12-10, pre-release, tag v5.0.3.13-rc57)

5.0.3.13-rc56 plus P89. libtool `-version-info` 17:0:12 (unchanged). Tested on the owner's Pi 4 with MWC 0.44.

- **A fault inside a SIGSEGV/SIGILL handler is delivered again, nested** (P89, for the OpenJDK port). It ended the program with "recursion of signal SIGSEGV". The handler's own context is kept, and `siglongjmp` out of the inner handler works. Up to 16 levels; with SIG_DFL it ends as before.

## 5.0.3.13-rc56 (2026-12-10, pre-release, tag v5.0.3.13-rc56)

5.0.3.13-rc55 plus P87 and P88. libtool `-version-info` 17:0:12 (unchanged). Tested on the owner's Pi 4 with MWC 0.44.

- **A SIGSEGV/SIGILL handler can recover** (P87, for the OpenJDK port). Data/prefetch aborts and undefined instructions on core 0 were SIGEMT with no context and always ended the program. Now they are SIGSEGV/SIGILL with the faulting registers, `arm_pc` at the faulting instruction, `si_addr` and `si_code`; a handler that moves `arm_pc` carries on there.
- **A handler set with `sigaction` is no longer reset after it runs** (P88). Only with the new `SA_RESETHAND`; `signal ()` and `sigvec ()` set it and behave as before.

## 5.0.3.13-rc55 (2026-12-10, pre-release, tag v5.0.3.13-rc55)

5.0.3.13-rc54 plus P86. libtool `-version-info` 17:0:12 (unchanged). Tested on the owner's Pi 4 with MWC 0.44.

- **A Unix folder named like a suffix (`c`, `h`, …) can be listed** (P86, Octave's gap 17). `readdir`/`opendir` of it gave nothing, and its parent listed its files as `x.txt.c`. A folder of C sources (`c.foo`) is listed as before.

## 5.0.3.13-rc54 (2026-12-10, pre-release, tag v5.0.3.13-rc54)

5.0.3.13-rc53 plus P84 and P85. libtool `-version-info` 17:0:12 (unchanged). Tested on the owner's Pi 4 with MWC 0.44.

- **`gettimeofday` and `clock_gettime (CLOCK_REALTIME)` give microseconds on core 0 too** (P84, Octave's gap 20). They moved in centiseconds there. They still never go back and stay within a centisecond of RISC OS's clock.
- **Hidden files named like a suffix (`.h`, `.c`) work** (P85, Octave's gap 26). `fopen (".h", "w")` made a directory `h` and failed.

## 5.0.3.13-rc53 (2026-12-10, pre-release, tag v5.0.3.13-rc53)

5.0.3.13-rc52 plus P82 and P83. libtool `-version-info` 17:0:12 (unchanged). Tested on the owner's Pi 4 with MWC 0.44.

- **`getrusage` and `clock_gettime (CLOCK_PROCESS_CPUTIME_ID)` measure to the microsecond** (P82, Octave's gap 20). They counted centiseconds, and the second gave an error. `clock ()` is unchanged.
- **A Unix directory named after a suffix (`c`, `h`, …) can be made and used by a relative name** (P83, Octave's gap 17). `mkdir ("run/c")` made the RISC OS name `run/c` instead.

## 5.0.3.13-rc52 (2026-12-10, pre-release, tag v5.0.3.13-rc52)

5.0.3.13-rc51 plus P81. libtool `-version-info` 17:0:12 (unchanged). Tested on the owner's Pi 4 with MWC 0.44.

- **A redirected program's output is no longer lost after `fork` + `exec` of a command that fails** (P81, Octave's gap 24, the case P80 didn't cover). The parent never learned that the child's command had closed its output file.

## 5.0.3.13-rc51 (2026-12-10, pre-release, tag v5.0.3.13-rc51)

5.0.3.13-rc50 plus P80. libtool `-version-info` 17:0:12 (unchanged). Tested on the owner's Pi 4 with MWC 0.44.

- **A redirected program's output is no longer lost after a `popen` of a command that fails** (P80, Octave's gap 24). The program's stdout was pointed at the pipe's file, and its own output file stayed open after it exited.

## 5.0.3.13-rc50 (2026-12-10, pre-release, tag v5.0.3.13-rc50)

5.0.3.13-rc49 plus P79. libtool `-version-info` 17:0:12 (unchanged). Tested on the owner's Pi 4 with MWC 0.44.

- **`popen` no longer aborts when a `pthread_atfork` handler waits for a thread** (P79, Octave's gap 23: OpenBLAS's handler joins its workers). `pclose` of a write-mode pipe other than the newest now removes the right entry.

## 5.0.3.13-rc49 (2026-12-10, pre-release, tag v5.0.3.13-rc49)

5.0.3.13-rc48 plus P78. libtool `-version-info` 17:0:12 (unchanged). On the owner's Pi 4 with MWC 0.44, the mmap tests and `mwcruntest` give the same results as rc48.

- **Two threads changing the same pages at once are now safe** (P78, from Multicore's review of P77). While one thread waits for core 0 to map pages with UnixLib's big lock let go, the pages are marked busy, and another thread's `mprotect`, `munmap` or `MAP_FIXED` on them waits its turn.

## 5.0.3.13-rc48 (2026-12-09, pre-release, tag v5.0.3.13-rc48)

5.0.3.13-rc47 plus P76 and P77. libtool `-version-info` 17:0:12 (unchanged). On the owner's Pi 4 with MWC 0.44 loaded, the regression set gives the same results as rc47.

- **`fprintf` to an unbuffered stream such as stderr makes one write** (P76), not one per piece between conversions. From another core each write was an `OS_GBPB` sent to core 0: 4 threads logging 1,500 lines each took 1.1 s, against 2.7 s.
- **mmap, munmap, mprotect and mremap let go of the big lock while core 0 maps pages** (P77), when they're the calling thread's only hold, on another core. **`MAP_FIXED` over a mapping keeps its pages:** a decommit and recommit cost one SWI each instead of two, a read/write one over read/write pages none. 4 threads churning blocks: 2,064 SWIs against 5,304, 17% faster.

## 5.0.3.13-rc47 (2026-12-09, pre-release, tag v5.0.3.13-rc47)

5.0.3.13-rc46 plus P74 and P75. libtool `-version-info` 17:0:12 (unchanged). **Not tested on the Pi** (it isn't booting): built, `make check` (with a new host test of the mutex code on real threads) passes. Tested on the Pi afterwards (9 Dec, MWC 0.44): the same results as rc46, and mutexes 47 ns on core 0 and 45 on a worker (rc46: 60 and 123).

- **pthread mutexes no longer take the big lock** when they're free (P74). An uncontended lock and unlock is an atomic compare-and-swap and a store. With threads on other cores, the big lock had made them several times slower.
- **`mprotect` makes no SWI for pages whose access doesn't change**, and **`tzset`'s answer is kept for a second** (P75).

## 5.0.3.13-rc46 (2026-12-08, pre-release, tag v5.0.3.13-rc46)

5.0.3.13-rc45 plus P72 and P73. libtool `-version-info` 17:0:12 (unchanged). On the owner's Pi 4 with MWC 0.41 loaded, the full set gives the same results as rc45.

- **`clock_gettime (CLOCK_MONOTONIC)` on core 0 is about 3.4 times faster with MWC 0.41** (P72): 167 ns against 570. It reads the counter directly, as worker cores do.
- **A program can set its main stack size under EABI with `__stack_size`** (P73): at least 1MB (the default), at most 256MB. The signal handler stack is 64KB with a guard page.

## 5.0.3.13-rc45 (2026-12-08, pre-release, tag v5.0.3.13-rc45)

5.0.3.13-rc44 plus P69–P71, and GitHub's PR #4 (`.riscos-deps`: riscos-crossdev v1.14). libtool `-version-info` 17:0:12 (functions added). On the owner's Pi 4 with MWC 0.40 loaded, the full set gives the same results as rc44.

- **`clock ()` counts from the program's start** (P69), and so do `getrusage`'s `ru_utime` and `times ()`. They counted from the machine's start. The library's own timing is unchanged.
- **The `*at` functions** (P70): `openat`, `fstatat`, `faccessat`, `fchmodat`, `fchownat`, `mkdirat`, `unlinkat`, `renameat`, `readlinkat`, `symlinkat`, `utimensat`, `futimens`, with `AT_FDCWD` and the rest.
- **`<sys/sysinfo.h>`** (P71): `sysinfo`, `get_nprocs`, `get_nprocs_conf`, `get_phys_pages`, `get_avphys_pages`.

## 5.0.3.13-rc44 (2026-12-08, pre-release, tag v5.0.3.13-rc44)

5.0.3.13-rc43 plus P63–P68. libtool `-version-info` 16:0:11 (functions added). On the owner's Pi 4 with MWC 0.40 loaded, the full set gives the same results as rc43.

- **A worker's malloc and free do no more than before rc43** (P63). The thread lookup reads the MWC register once.
- **gnulib's `<pthread.h>` wrapper works** (P64). `<stdio.h>`, `<signal.h>`, `<errno.h>` and `<semaphore.h>` take `pthread_t` from the new `<bits/pthreadtypes.h>`, not from a part-way `<pthread.h>`.
- **`<stdio_ext.h>` in full** (P65): glibc's functions and musl's `__freadahead`, `__freadptr`, `__freadptrinc`, `__fseterr`.
- **`getlocalename_l`** (P66).
- **`mprotect` and `madvise` are no longer marked as stubs** in `<unixlib/stubs.h>` (P67).
- **New functions** (P68): `timespec_get`, `reallocarray`, `canonicalize_file_name`, `secure_getenv`, `mkostemp`, `getlogin_r`, `eaccess`, `euidaccess`, `getrandom`, `getentropy` (`<sys/random.h>`), and spin locks (`pthread_spin_*`).

## 5.0.3.13-rc43 (2026-12-07, pre-release, tag v5.0.3.13-rc43)

5.0.3.13-rc42 plus P62. libtool `-version-info` 15:0:10 (unchanged). On the owner's Pi 4 with MWC 0.40 loaded, the full set gives the same results as rc42.

- **malloc and free on core 0 (the main thread too) are 3 to 7 times faster** (P62). Threads there now get the per-thread cache that threads on other cores have had since rc28. 1,000,000 free/malloc pairs of small blocks on the main thread took 52 ms, against 383 ms.

## 5.0.3.13-rc42 (2026-12-07, pre-release, tag v5.0.3.13-rc42)

5.0.3.13-rc41 plus P61. libtool `-version-info` 15:0:10 (unchanged). A header change; the library's code is as in rc41.

- **Fixed: `sysconf` was declared `__attribute__ ((__const__))`** (P61). GCC could reuse an earlier answer, so `sysconf (_SC_NPROCESSORS_ONLN)` after `pthread_mwc_default_np (1)` could still say 1. Programs pick up the fix when they're rebuilt.

## 5.0.3.13-rc41 (2026-12-07, pre-release, tag v5.0.3.13-rc41)

5.0.3.13-rc40 plus P60. libtool `-version-info` 15:0:10 (unchanged). On the owner's Pi 4 with MWC 0.40 loaded, the tests give the same results as rc40.

- **A program can set its own limit for the mmap page cache** with `int __unixlib_mmap_cache_mb = <MB>;` (P60). `UnixLib$MMapCache` still overrides it.

## 5.0.3.13-rc40 (2026-12-07, pre-release, tag v5.0.3.13-rc40)

5.0.3.13-rc39 plus P59. libtool `-version-info` 15:0:10 (unchanged). On the owner's Pi 4 with MWC 0.40 loaded, the full set gives the same results as rc39.

- **Fixed: stopping a busy UnixLib program with Alt+Break's Stop crashed it or hung the desktop** (P59, from riscos-unixlib-web). It now ends as SIGKILL would. Its threads are stopped, and no atexit functions run and there is no stdio flush. The program's areas, files and sockets are still released, and shared file mappings are written back.

## 5.0.3.13-rc39 (2026-12-07, pre-release, tag v5.0.3.13-rc39)

5.0.3.13-rc38 plus P55 to P58, all from riscos-unixlib-web. libtool `-version-info` 15:0:10 (new interfaces). On the owner's Pi 4 with MWC 0.40 loaded, the full set gives the same results as rc38.

- **New: `pread`, `pwrite`, `pread64`, `pwrite64`** (P55). They're atomic between threads.
- **File mappings no longer leave an ARMEABISupport "mmap#0" area behind** (P57). A mapping of a file is read into the program's own area, and a shared writable one is written back by `munmap`, `msync` and the exit.
- **New: `UnixLib$MMapTrace`** traces the mmap calls (P56).
- **New: `UnixLib$Profile`** writes a sampling profile when the program ends (P58).

## 5.0.3.13-rc38 (2026-12-07, pre-release, tag v5.0.3.13-rc38)

5.0.3.13-rc37 plus P54. libtool `-version-info` 14:0:9 (new interfaces). On the owner's Pi 4 with MWC 0.40 loaded, the full set gives the same results as rc37.

- **Anonymous `mmap` uses areas of the program's own, removed at exit** (P54, from riscos-unixlib-web). Before, it used ARMEABISupport's "mmap#N" areas, which stayed until a restart. `*Set UnixLib$MMap armeabi` gives the old way.
- **malloc maps blocks of 64 KB and over in those areas,** so `free` gives their memory back to RISC OS (P54).
- **Freed pages are cached (32 MB, `UnixLib$MMapCache`) and reused with no SWI** (P54). 2,000 malloc/free pairs of 100 KB–2 MB on another core took 0.6 s, against 3.5 s without the cache.
- **New: `mallopt`,** with the `M_` constants in `<malloc.h>` (P54).

## 5.0.3.13-rc37 (2026-12-07, pre-release, tag v5.0.3.13-rc37)

5.0.3.13-rc36 plus P53. libtool `-version-info` 13:0:8 (unchanged). On the owner's Pi 4 with MWC 0.38 loaded, the full set gives the same results as rc36.

- **malloc no longer slows down as a long-running program's heap fragments** (P53). In each large bin, only the first chunk of each size is visited when keeping the bin in order and searching it, not every chunk. That's glibc's way. There are also 128 bins, not 96.
  - A heap with 20,000 free chunks of 1,000 sizes took 19 steps an insert and a search, against about 1,450.
  - Strada's Speedometer runs had reached 1,750.

## 5.0.3.13-rc36 (2026-12-07, pre-release, tag v5.0.3.13-rc36)

5.0.3.13-rc35 plus P52. libtool `-version-info` 13:0:8 (new interfaces). On the owner's Pi 4 with MWC 0.38 loaded, the full set gives the same results as rc35.

- **New: `mallinfo ()` and `malloc_stats ()`** (P52).
- **New: `UnixLib$MallocStats <file>`** writes a line about the heap every 5 seconds and at exit (P52). Each line covers the heap's areas and address space, what's in use and free, and the free chunks by kind. It also counts the work malloc did since the last line: large-bin sorting and search steps, fast-bin merges, failed growths and the last error RISC OS gave the heap.

## 5.0.3.13-rc35 (2026-12-06, pre-release, tag v5.0.3.13-rc35)

5.0.3.13-rc34 plus P50 and P51. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.38 loaded, the full set gives the same results as rc34.

- **Fixed: a timed condition wait on `CLOCK_MONOTONIC` could report a timeout a microsecond or so before its deadline** on core 0 under MWC 0.38 (P51).
- **The flags are cleared before MWC's futex SWIs,** so an error can't be misread whatever MWC version is loaded (P50).

## 5.0.3.13-rc34 (2026-12-06, pre-release, tag v5.0.3.13-rc34)

5.0.3.13-rc33 plus P46 to P49. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.36 loaded, the full set gives the same results as rc33.

- **Fixed: an exit made by a thread on another core could leave the program's heap and mmap areas behind,** if another thread began an exit at the same moment (P46).
- **The time of day** (`clock_gettime (CLOCK_REALTIME)`, `gettimeofday`, `time`) **on a thread on another core no longer costs a SWI on core 0 per read** (P47). 10,000 reads of each took 3 SWIs instead of 30,000.
- **With MWC on, the heap grows at least 1 MB at a time** (P48). That's fewer growths, each of which holds the library lock and waits for core 0.
- **The monotonic clock on another core** converts ticks without 64-bit divides (P49).

## 5.0.3.13-rc33 (2026-12-06, pre-release, tag v5.0.3.13-rc33)

5.0.3.13-rc32 plus P45. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.36 loaded, the full set gives the same results as rc32.

- **A thread on another core whose wait keeps failing to sleep no longer spins a core flat out** (P45). It yields, and after a while sleeps 1 ms at a time.
- **`UnixLib$LockStats`'s file now also records how those waits ended,** with the first error, if any.

## 5.0.3.13-rc32 (2026-12-06, pre-release, tag v5.0.3.13-rc32)

5.0.3.13-rc31 plus P44. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.36 loaded, the full set gives the same results as rc31.

- **`select` and `poll` with a timeout, on a thread on another core (MWC), no longer keep core 0 busy while they wait** (P44).
  - **The change:** they sleep on their own core between checks, from 1 ms up to 10 ms, never past the timeout.
  - **The gain:** a 300 ms wait went from about 13,800 SWIs carried out on core 0 to 25.

## 5.0.3.13-rc31 (2026-12-05, pre-release, tag v5.0.3.13-rc31)

5.0.3.13-rc30 plus P43. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.36 loaded, the full set gives the same results as rc30.

- **The malloc cache for threads on other cores is deeper, and moves blocks to and from the heap in batches** (P43).
  - **What changed:** up to 64 blocks per size, and at most 1 MB per thread. A free that finds its size full gives half back in one go, and a miss fetches half a size's worth.
  - **The gain:** 4 threads freeing in bursts went from 388 ms to 102 ms, with 14 times fewer takings of the library lock.

## 5.0.3.13-rc30 (2026-12-05, pre-release, tag v5.0.3.13-rc30)

5.0.3.13-rc29 plus P42. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.36 loaded, the full set gives the same results as rc29.

- **New, opt-in: `UnixLib$LockStats` set to a file name** writes, at exit, how often threads on other cores took UnixLib's big lock, from where in the program (the 40 busiest callers, as addresses), and how often they had to sleep for it (P42).
  - **It also writes the malloc cache's counts:** hits, misses, and frees not kept.
  - **Without the variable,** nothing changes.

## 5.0.3.13-rc29 (2026-12-05, pre-release, tag v5.0.3.13-rc29)

5.0.3.13-rc28 plus P40 and P41. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.36 loaded: `Stage2` (including 48 traced exit runs), `UpCall6`, `MWCModes` (with the new `mallocsv` cases), the fork and exit tests, `MWCRun`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

- **The per-thread malloc cache for threads on other cores now also keeps blocks of up to 16 KB** (P40), in size classes that match how vectors grow.
  - **The gain:** 4 threads allocating vector-like sizes went from 212 ms to 45 ms (the work alone takes 34 ms).
- **Fixed: a program could stop part-way through its exit,** with its files open (P41). This happened when an atexit handler closed the Wimp task and the thread ticker then switched to the program's Wimp pump thread.
  - **The fix:** the thread running `exit ()` is no longer preempted. Other threads still run when it waits.
  - **`UnixLib$ExitPin`** set to `0` keeps the old behaviour.

## 5.0.3.13-rc28 (2026-12-05, pre-release, tag v5.0.3.13-rc28)

5.0.3.13-rc27 plus P39. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.36 loaded: `Stage2`, `UpCall6`, `MWCModes` (with the new `tcache` case), the fork and exit tests, `MWCRun`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` give the same results as rc27.

- **Threads on other cores (MWC) now keep small freed blocks in a cache of their own** and reuse them without the library lock (P39).
  - **The gain:** 4 threads doing malloc/free with a little work between went from 197 ms to 39 ms (the work alone takes 34 ms).
  - **What's unchanged:** core-0 threads and programs without MWC.
  - **`UnixLib$MallocCache` set to `0`** turns it off.

## 5.0.3.13-rc27 (2026-12-05, pre-release, tag v5.0.3.13-rc27)

5.0.3.13-rc26 plus P37 and P38. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.35 loaded: `Stage2`, `UpCall6`, `MWCModes` (with the new `bigblock` cases), the fork and exit tests, `MWCRun`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` give the same results as rc26.
- **One sequence was left out:** `stg2test` with the trace on, after the dynamic-area runs. It sometimes hangs, on rc26 too, with MWC 0.35 (see P38).

- **Large malloc blocks (16 MB and up) get dynamic areas of their own** when the heap is in a dynamic area (P37).
  - **The fix:** a 128 MB block no longer needs room directly after the heap.
  - **The areas go away** with `free` or at exit.
  - **`UnixLib$MallocArea`** sets the threshold in MB; `0` turns it off.
- **With `UnixLib$MWCTrace` set, the exit trace now says whether the heap's areas were removed or kept for a forked child,** and how many large blocks were still allocated (P38).

## 5.0.3.13-rc26 (2026-12-05, pre-release, tag v5.0.3.13-rc26)

5.0.3.13-rc25 plus P35 and P36. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.34 loaded: `Stage2`, `UpCall6`, `MWCModes` (with the new `lines` and `mallocs` cases), the fork and exit tests, `MWCRun`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

- **Text files written a line at a time are much faster** (P35).
  - **A newline no longer flushes a fully buffered file stream.** Only line-buffered streams and stdin/stdout/stderr flush per line.
  - **The gain:** 20,000 `fprintf` lines went from 453–927 ms to 41–92 ms.
- **Threads on other cores that wait for the library lock spin for a few microseconds before sleeping** (P36).
  - **Futex sleeps under contended `malloc` drop about a hundredfold.**
  - **`malloc` is still serialized,** so 4 threads calling it together aren't faster.

## 5.0.3.13-rc25 (2026-12-05, pre-release, tag v5.0.3.13-rc25)

5.0.3.13-rc24 plus P34. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.30 loaded: `Stage2`, `UpCall6`, `MWCModes` (with the new `stdio` case), the fork and exit tests, `MWCRun`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

- **Faster file I/O through stdio, most of all on threads on other cores** (P34).
  - **`fread`** now refills its buffer for requests smaller than it, instead of reading each one from the file.
  - **File streams get 64 KB buffers instead of 4 KB.** `UnixLib$StdioBuf` sets another size.
  - **The gain:** reading a 1 MB file in 8-byte pieces from a thread on another core went from 262,156 calls to core 0 (6.9 s) to 44 (0.18 s); 4 KB pieces from 524 to 44.

## 5.0.3.13-rc24 (2026-12-04, pre-release, tag v5.0.3.13-rc24)

5.0.3.13-rc23 plus P33. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.30 loaded: `Stage2`, `UpCall6`, `MWCModes`, the fork and exit tests, `MWCRun`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

- **New, opt-in: with `UnixLib$ExitTicker` set to `0`, the thread ticker stops before a program's atexit handlers and destructors run,** instead of at the end of the exit (P33). This is an experiment for a lock during Strada's close. Without the variable nothing changes.

## 5.0.3.13-rc23 (2026-12-04, pre-release, tag v5.0.3.13-rc23)

5.0.3.13-rc22 plus P32. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.30 loaded: `Stage2`, `UpCall6`, `MWCModes`, the fork and exit tests, `MWCRun`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

- **With `UnixLib$MWCTrace` set, the exit trace now names each atexit handler, C++ static destructor and `.fini_array` entry before it runs** (P32). Each line also says which task wrote it. This is to find the handler that a program stops in as it closes.

## 5.0.3.13-rc22 (2026-12-04, pre-release, tag v5.0.3.13-rc22)

5.0.3.13-rc21 plus P31. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.26 loaded: `Stage2` (with the new `exitmap` case), `UpCall6`, `MWCModes`, the fork and exit tests, `MWCRun`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

- **With `UnixLib$MWCTrace` set, the exit trace now counts the `munmap` calls made during the exit, and names the first 16** (P31). This is to find what a program unmaps as it closes, for a lock seen in ARMEABISupport during Strada's close.

## 5.0.3.13-rc21 (2026-12-03, pre-release, tag v5.0.3.13-rc21)

5.0.3.13-rc20 plus P30. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.18 loaded: `UpCall6` (with the new `fwd` case), `Stage2`, `MWCModes`, the fork and exit tests, `MWCRun`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

- **With MWC 0.18 or later, UnixLib's UpCall 6 handler knows exactly when a GPU wait was forwarded from another core** (P30). It uses MWC's new "serving" word instead of looking at the other cores' threads.

## 5.0.3.13-rc20 (2026-12-03, pre-release, tag v5.0.3.13-rc20)

5.0.3.13-rc19 plus P29. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.16 loaded: `UpCall6`, `MWCModes`, `Stage2`, the fork and exit tests, `MWCRun`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

- **Hardened: a GPU wait forwarded from another core no longer touches core 0's threads** (P29). UnixLib's UpCall 6 handler now passes such a wait on before looking at anything. This is a likely contributor to a crash seen once in 0 A.D. with Mesa's GL thread on a worker core, though that crash isn't reproduced.

## 5.0.3.13-rc19 (2026-12-03, pre-release, tag v5.0.3.13-rc19)

5.0.3.13-rc18 plus P28. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.14 loaded: `MWCModes` (with the new `slotgrow` and `sockerr` cases), `Stage2`, the fork and exit tests, `MWCRun`, `UpCall6`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

- **Fixed: a thread on another core whose `malloc` grew the wimpslot faulted on the new memory** (P28). Seen with riscos-mesa's GL thread on a worker core. UnixLib now asks MWC to map the new memory for the worker cores straight away.

## 5.0.3.13-rc18 (2026-12-02, pre-release, tag v5.0.3.13-rc18)

5.0.3.13-rc17 plus P27. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.14 loaded: `Stage2`, the fork and exit tests, `MWCModes`, `MWCRun`, `UpCall6`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

- **Fixed: an exit could loop for ever if `exit ()` was reached again part-way through it** (P27). Seen in Strada's stage 2, where it held the machine. UnixLib's error, exception and OS_Exit handlers all call `exit`. Once the teardown has begun, such a call now ends the program at once, after removing the heap, the thread ticker and its filters if the first exit hadn't. With `UnixLib$MWCTrace` set, the trace names the caller.

## 5.0.3.13-rc17 (2026-12-02, pre-release, tag v5.0.3.13-rc17)

5.0.3.13-rc16 plus P26. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.13 loaded: `Stage2` (now also with the heap in a dynamic area), the fork and exit tests, `MWCModes`, `MWCRun`, `UpCall6`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

- **Fixed: a threaded program with its heap in a dynamic area could fault in `malloc` as it exited, then stop the machine** (P26, a regression in rc15 and rc16). Seen closing Strada. The last step of the exit used the heap after it was freed.

## 5.0.3.13-rc16 (2026-12-02, pre-release, tag v5.0.3.13-rc16)

5.0.3.13-rc15 plus P25. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.13 loaded: `Stage2`, the fork and exit tests, `MWCModes`, `MWCRun`, `UpCall6`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

- **Hardened: an exit no longer waits for or faults on what threads on other cores left** when they were stopped (P25).
  - A mutex one of them held is taken over.
  - A descriptor left with a handle that points nowhere is skipped as files are closed. This was Strada's web task's fault in `close` during its exit.

## 5.0.3.13-rc15 (2026-12-02, pre-release, tag v5.0.3.13-rc15)

5.0.3.13-rc14 plus P24. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.12 loaded: `Stage2` (with `exitfn`), the fork and exit tests (`ForkExec`, `ForkOnly`, `ForkThreads`, `ForkWorker`, `ExitJoin`, `EABIExit`), `MWCModes`, `MWCRun`, `UpCall6`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

- **Fixed: a threaded program could stop part-way through its exit, holding the machine** (P24). Seen with Strada's web process, whose exit was switched to another thread and never resumed. From the point where the threads on other cores are stopped, the exit now runs to its end on one thread. A fault during the exit now ends the program at once, instead of starting the teardown again.
- **With `UnixLib$MWCTrace` set,** each step of the exit is written to the trace file.

## 5.0.3.13-rc14 (2026-12-02, pre-release, tag v5.0.3.13-rc14)

5.0.3.13-rc13 plus P23. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.09 loaded: `UpCall6` (with a new shared-word case), `MWCModes`, `MWCRun`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

- **Fixed: with `*V3DRender sleep on`, two threads drawing through one GPU file could wait about 50 ms** for a frame that was already done (P23). Strada's GPU painting fell to 24 fps while scrolling. Such a thread now runs again as soon as another thread starts waiting on that file. UnixLib's safety net is also 2 cs instead of 5 cs.

## 5.0.3.13-rc13 (2026-12-02, pre-release, tag v5.0.3.13-rc13)

5.0.3.13-rc12 plus P22. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.09 loaded: `MWCModes` (now with `suspend`), `UpCall6`, `MWCRun`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

- **`pthread_suspend_thread`, `pthread_resume_thread` and `pthread_get_thread_registers` work for threads on other cores** (P22), with MWC 0.08 or later. This is for garbage collectors such as JavaScriptCore's. A thread is never left suspended while holding UnixLib's internal lock. Before, these gave ENOTSUP.
- **With MWC 0.09,** an `exit` or a signal from a thread on another core also sets MWC's forward word, so a pump thread waiting in `Wimp_Poll` on it wakes for those too.

## 5.0.3.13-rc12 (2026-12-01, pre-release, tag v5.0.3.13-rc12)

5.0.3.13-rc11 plus P21. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.06 loaded: `UpCall6` (new), `MWCRun`, `MWCModes`, `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

- **GPU waits let other threads run** (P21). With V3DRender 0.52's `*V3DRender sleep on` and riscos-mesa 27test11 or later, a thread waiting for the GPU gives way to the program's other threads until its work is done. UnixLib handles V3DRender's `OS_UpCall 6`. `UnixLib$UpCall6=0` turns this off.

## 5.0.3.13-rc11 (2026-12-01, pre-release, tag v5.0.3.13-rc11)

5.0.3.13-rc10 plus P20. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.06 loaded: `MWCRun`, `MWCModes` (now with `timedms`), `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

- **Short timed waits are accurate with MWC** (P20). Once a program has threads on other cores, a 1 ms `pthread_cond_timedwait` lasts about 1 ms (1.0 ms measured on the program's own core, 1.2 ms on another), not 10–20 ms.
- **Core 0 sleeps through timed waits** too, while the first deadline is more than a centisecond away. In rc10 a thread in a timed wait kept it spinning.

## 5.0.3.13-rc10 (2026-12-01, pre-release, tag v5.0.3.13-rc10)

5.0.3.13-rc9 plus P19. libtool `-version-info` 12:0:7 (unchanged). On the owner's Pi 4 with MWC 0.06 loaded: `MWCRun`, `MWCModes` (now with `core0`), `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

- **Core 0 sleeps while its threads wait for threads on other cores** (P19), with MWC 0.06 (interface level 5); before, it spun. A core-0 `pthread_join` of such a thread now waits too: making and joining a short one took 0.3–0.4 ms. With older MWC versions nothing changes.

## 5.0.3.13-rc9 (2026-12-01, pre-release, tag v5.0.3.13-rc9)

5.0.3.13-rc8 plus P18 and U2. libtool `-version-info` 12:0:7 (one new function). On the owner's Pi 4 with MWC 0.04 loaded: `MWCRun`, `MWCModes` (now with `optin`), `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

- **`pthread_mwc_default_np (1)`** (new): a program asks for all its threads to run on other cores, without the global `UnixLib$MWC` (P18).
- **`pthread_attr_setmwc_np (attr, 0)` now wins:** that thread stays on the program's own core even when the program or `UnixLib$MWC` asked for every thread (P18).
- **MWC 0.04's monitor** gets aux threads' names and their creators (P18).
- **Fixed:** the command line is copied at start-up. It could change before UnixLib read it, giving "Cannot open @ for I/O redirection" (U2).

## 5.0.3.13-rc8 (2026-12-01, pre-release, tag v5.0.3.13-rc8)

5.0.3.13-rc7 plus P17. libtool `-version-info` 11:0:6. On the owner's Pi 4 with MWC 0.02 loaded: `MWCRun` and `MWCModes` (new), `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

- **Gate 5: a thread asked for MWC now runs on another core (P17).** Ask with `pthread_attr_setmwc_np`, or `UnixLib$MWC=1`. It needs MWC 0.02 or later; without it, every thread runs on the program's own core as before.
  - **What works there:** mutexes, condition variables, semaphores, join and detach, `errno`, keys and `__thread`, malloc, stdio and files, the clock and sleeping.
  - **Exit, exec, `system ()` and faults** are handled on the program's own core.
  - **Measured:** 3 threads ran ×1.9 faster on the workers.
  - **Programs that don't ask are unchanged.**
- **Fixed:** a program whose main thread called `pthread_exit` could fail to exit when another thread ended it (it switched to the main thread's destroyed VFP context).
- New Pi tests `MWCRun` and `MWCModes`; `MWCStack` updated.

## 5.0.3.13-rc7 (2026-12-01, pre-release, tag v5.0.3.13-rc7)

5.0.3.13-rc6 plus P16. libtool `-version-info` 11:0:6. On the owner's Pi 4 with MWC 0.01 loaded: `MWCStack`, `MWCAsk`, `ErrnoLoc`, `LockKeys`, `Preempt` and `FirstTouch` pass.

- **A thread asked for MWC gets an `mmap` stack, mapped when it's made, with a `PROT_NONE` guard page (P16).** This replaces rc6's page-by-page commit.
  - **Faster:** `pthread_create` takes 0.12 ms instead of 0.59 ms on a Pi 4.
  - **Out of memory:** it now gives EAGAIN instead of a data abort.
  - **Still on one core:** threads still all run on the program's own core.
  - **Programs that don't ask are unchanged.**
- **Found:** two ARMEABISupport 1.08 `mmap` bugs, for Lee Noar. A protection fault in an `mmap` block crashes it unless the Reporter module is loaded, and a MAP that fails for memory leaks a dynamic area.

## 5.0.3.13-rc6 (2026-12-01, pre-release, tag v5.0.3.13-rc6)

5.0.3.13-rc5 plus P15. libtool `-version-info` 11:0:6. On the owner's Pi 4 with MWC 0.01 loaded: `MWCStack` (new), `MWCAsk`, `ErrnoLoc`, `LockKeys` and `Preempt` pass.

- **A thread asked for MWC gets its whole stack mapped when it is created (P15),** ready to run on another core. That is MWC's rule: every page must already be mapped.
  - **Threads still all run on the program's own core.**
  - **Programs that don't ask are unchanged.**
  - **Cost, for threads that ask:** the stack (1 MB by default) is in RAM from the start, and `pthread_create` takes about 0.6 ms longer on a Pi 4.
- New Pi test `MWCStack`.

## 5.0.3.13-rc5 (2026-12-01, pre-release, tag v5.0.3.13-rc5)

5.0.3.13-rc4 plus P14. libtool `-version-info` 11:0:6 (5.0.3.13's new interfaces). On the owner's Pi 4 with MWC 0.01 loaded: `MWCAsk` (new), `ErrnoLoc`, `LockKeys` and `Preempt` pass.

- **Programs can ask for threads to run on other cores under MWC (P14).** This is the Multicore project's module.
  - **How to ask:** `pthread_attr_setmwc_np (&attr, 1)` for one thread, or the system variable `UnixLib$MWC` set to 1 for every thread.
  - **Without MWC loaded,** both are ignored.
  - **In this release nothing uses the answer yet:** every thread still runs on the program's own core.
- New `make check` item and Pi test `MWCAsk`.

## 5.0.3.13-rc4 (2026-12-01, pre-release, tag v5.0.3.13-rc4)

5.0.3.13-rc3 plus P13. libtool `-version-info` 11:0:6 (a new interface). On the owner's Pi 4 (native RISC OS, ARMEABISupport 1.08): `ErrnoLoc` (new), `LockKeys`, `Clock`, `Strings`, `FirstTouch`, `Scan` and `Preempt` pass.

- **`errno` goes through `__errno_location ()`, as in glibc (P13).**
  - **Why:** preparation for MWC, which will run threads on the Pi's other cores. Nothing changes on a single core: it is still the one global `errno`, saved and restored per thread by the switcher.
  - **Compatibility:** programs and libraries built with older headers keep working (they use the global).
  - **Source changes, as with glibc:** `int errno = 0;`, a file-scope `&errno` initializer, a struct member called `errno` and `::errno` no longer compile; `extern int errno;` and `#undef errno` still do.
- **`pthread_self` goes through a new identity helper**, ready for MWC's per-thread register. It's unchanged until MWC is found.
- New `make check` item and Pi test `ErrnoLoc`.

## 5.0.3.13-rc3 (2026-11-30, pre-release, tag v5.0.3.13-rc3)

5.0.3.13-rc2 plus H4: headers only, the library is unchanged. libtool `-version-info` 10:2:5.

- **`long double` maths functions are declared (H4).** The library has always had `fabsl`, `sqrtl`, `powl`, `csqrtl` and the rest (aliases of the `double` ones), but `<math.h>` and `<complex.h>` hid them. Eigen and other C99/C++ code can now call them. `HUGE_VALL` is defined.
- **`WCHAR_MIN` and `WCHAR_MAX` are right:** 0 and 0xffffffff, since `wchar_t` is unsigned on ARM. They were -2^31 and 2^31-1, which broke Boost.
- **`fileno` isn't a macro in C++**, so `::fileno (f)` compiles (spdlog).
- **Reported by** the SolveSpace and CuraEngine ports. A port with its own `static long double fabsl` work-round must drop it (or define `NO_LONG_DOUBLE`).
- On the owner's Pi 4 (native RISC OS 5.30), a C and a C++ test program built with the new headers pass.

## 5.0.3.13-rc2 (2026-11-26, pre-release, tag v5.0.3.13-rc2)

5.0.3.13-rc1 plus C10, C11 and T9. libtool `-version-info` 10:2:5. On the owner's Pi 4 (native RISC OS 5.31): `Scan`, `FirstTouch`, `Clock`, `Strings`, `Search` and `LockKeys` pass.

- **Small copies are faster (C10).** `memcpy` and `memmove` of up to 32 bytes skip the general code: a 16-byte `memcpy` takes 7 ns instead of 39 on a Pi 4. Most copies are small (struct copies, GLib, string and buffer code), so every port gains a little.
- **`memchr` and `memcmp` on long blocks use NEON when the processor has it (C11).** 1000-byte `memchr` 497 → 217 ns, `memcmp` 1139 → 282 ns. Without NEON, and for short blocks, the code is as before.
- **`clock_getres (CLOCK_MONOTONIC)` gives the real resolution (T9).** 1000 ns on a Pi 4 (it said 10 ms). Reported by 0 A.D. `CLOCK_REALTIME` stays 10 ms.
- **Found on the Pi while testing:** the first build of C10 killed `FirstTouch`. A 16-byte NEON store running from a page into a stack page ARMEABISupport hadn't mapped yet can't be completed. C10 and C11 now load a byte of each page from ARM code first, as M3 does.
- **New Pi test `TouchRead` (information only):** the first load from a fresh stack page gets 0 from ARMEABISupport 1.08, though the page keeps its old contents. Noted for ARMEABISupport.
- **README:** porting notes on `-D_FILE_OFFSET_BITS=64` for files over 2 GB, and on the clocks' resolution.

## 5.0.3.13-rc1 (2026-11-26, pre-release, tag v5.0.3.13-rc1)

5.0.3.12 plus T8. libtool `-version-info` 10:2:5. On the owner's Pi 4 (native RISC OS 5.31), `Clock`, `TimedWait` and `LockKeys` pass.

- **`clock_gettime(CLOCK_MONOTONIC)` costs two SWIs instead of three for most reads, natively (T8).** Suggested by the web browser, where it was 2-4% of the web task's time.
  - **Cost:** a read takes 1.1 us instead of 1.6 on a Pi 4.
  - **When it still takes three:** about 1 read in 16, when the hardware counter has just reloaded, and always in a TaskWindow.
  - **Affects:** GLib's main loop, timed waits, `nanosleep` and `usleep` all read this clock.
  - Pi test `Clock` has a new check.

## 5.0.3.12 (2026-11-26, tag v5.0.3.12)

5.0.3.11 plus D2: padding only. libtool `-version-info` 10:1:5. On the owner's Pi 4 (native RISC OS 5.31, alignment exceptions on): `LockKeys`, `FirstTouch`, `Strings`, `Search`, `Clock` and `KeyDest` pass, and every test program passes `check-data-align.py`.

- **`.data` in UnixLib's assembler files is word aligned (D2).**
  - **The problem:** in `_exist.o`, `_riscosify.o`, `_profile.o`, `_signal.o`, `crt0.o` and `gcrt0.o` it could land at any byte. On a Pi with alignment exceptions on, a program whose link put it off a word boundary aborted in UnixLib's start-up, before `main`. Geofrey Baxendale reported it on the ROOL forum (Groove, YTDL).
  - **Who was at risk:** riscos-crossdev 1.13's toolchain already fixed this when building, but a port that linked the released 5.0.3.10 or 5.0.3.11 `libunixlib.a` directly could hit it.
  - **The fix:** a `.balign 4` after each bare `.data`. Code and data are unchanged.
  - **The check:** `make check` and `make release` now run riscos-crossdev's `check-data-align.py` on the library, `crt0.o` and `gcrt0.o`.

## 5.0.3.11 (2026-11-26, tag v5.0.3.11)

The same code as 5.0.3.11-rc10. libtool `-version-info` 10:0:5 (one new function, `mkdtemp`).

**Tested:**
- **Pi 4, native RISC OS 5.31:** every new test passes: `LSeek`, `RwLock`, `Suspend`, `SockPair`, `Once`, `TimedWait`, `FiniArray`, `Clock`, `KeyDest`, `Strings`, `Search`, `Procs`, `FirstTouch` and `LockKeys`.
- **RISC OS on Linux:** rc1-rc3 tested, both in QEMU and on the Pi.
- **Ports:**
  - riscos-gtk rebuilt all 34 libraries and 8 programs against rc10 and ran them on the Pi.
  - riscos-mesa ran 30 of 30 runs with no EMT trap (rc8).
  - V3DRender works.
  - TORCS loads, races and quits cleanly.
  - Strada merged rc8 into riscos-unixlib-web.

**Since 5.0.3.10, in short:**
- **Fixes:**
  - the heap race at thread exit (K13);
  - `memcpy`/`setjmp` deaths on a fresh page (M3);
  - `__thread`/`thread_local` shared between threads (P12);
  - `bcopy`'s direction (B2);
  - `pthread_suspend_thread` (P9), `pthread_rwlock_init` (P8), `pthread_once` deadlock (P3), timed condition waits (P4);
  - the `socketpair` hang (N3);
  - `sysconf`'s numbering (C2, with `UnixLib$Processors`, C7);
  - `scanf` length modifiers (C3), `fread`/`fwrite` (C4);
  - the DDEUtils prefix (C1);
  - `.fini_array` at exit (I1);
  - start-up SWI errors (R3);
  - signal reports (O2);
  - Thumb VFP context (Z2).
- **New:** `mkdtemp` (H3).
- **Faster:**
  - string compares and searches, 2-10 times (C5, C8);
  - `strtol` (C6), `strncpy` (C9);
  - `pthread_getspecific` and `thread_local` (P11), mutexes (P10);
  - the monotonic clock (T6).
- **Withdrawn:** T7.

## 5.0.3.11-rc10 (2026-11-26, pre-release, tag v5.0.3.11-rc10)

5.0.3.11-rc9 plus P12. libtool `-version-info` 10:0:5. On the owner's Pi 4 (native RISC OS 5.31): rc9's `Search`, `Strings` and `FirstTouch` pass; `LockKeys` passes with P12.

- **`__thread` and C++ `thread_local` variables are one per thread (P12).**
  - **Before:** in a statically linked program that creates threads, they were shared by all threads unless the program happened to call `pthread_cancel`. GCC's emulated TLS takes `pthread_cancel` being linked as the sign that threads are in use.
  - **Now:** creating threads links everything emulated TLS needs.
  - **Please retest threaded ports** that use `__thread` or `thread_local`.
  - libstdc++'s `std::mutex` was not affected.
- **Pi test `FirstTouch`:** a copy out of fresh pages is compared with the pages themselves. RISC OS doesn't clear pages, so the old check that they were zero was wrong.

## 5.0.3.11-rc9 (2026-11-25, pre-release, tag v5.0.3.11-rc9)

5.0.3.11-rc8 plus C9, P10 and P11. libtool `-version-info` 10:0:5. rc8 was confirmed by riscos-mesa (30 runs of 30 with no EMT trap) and by TORCS, which runs and quits cleanly.

- **Faster `pthread_mutex_lock` and `unlock` (P10).** Locking a free mutex and unlocking one held once with nobody waiting take a short path: a pair costs 68 instructions instead of 104.
- **Faster `pthread_getspecific`, and so C++ `thread_local` and `__thread` (P11).** It no longer holds thread switching off, and it remembers the last key it found: 14 instructions instead of 49-90.
- **Faster `strncpy` (C9).** A word at a time, with the padding done by one `memset`: 64 bytes in 211 instructions instead of 467. Exactly the same results.
- **New Pi test `LockKeys`.**

## 5.0.3.11-rc8 (2026-11-25, pre-release, tag v5.0.3.11-rc8)

5.0.3.11-rc7 plus M3 and B2. libtool `-version-info` 10:0:5. rc7's `Search` and `Strings` passed on the owner's Pi 4 (native RISC OS 5.31).

- **No more deaths when memcpy or setjmp is the first to touch a page (M3).**
  - **The symptom:** a program could die with "Unixlib detected that ARMEABISupport could not handle an abort" (EMT trap), or an abort in SVC mode. riscos-mesa saw it in about 1 run in 8, at its first shader compile.
  - **The cause:** ARMEABISupport (1.07+) maps stack pages on first touch, but can complete at most 60 bytes of the access that touched the page. memcpy of 64 bytes or more, and setjmp, store 64 bytes at once.
  - **The fix:** both now touch such pages with an ordinary load first.
  - Pi test `FirstTouch`.
- **`bcopy` copies the right way (B2).** In the EABI build it was another name for memcpy, so it copied from its second argument to its first.

## 5.0.3.11-rc7 (2026-11-25, pre-release, tag v5.0.3.11-rc7)

5.0.3.11-rc6 plus C8. libtool `-version-info` 10:0:5. rc6's `Clock`, `TimedWait` and `SockPair` passed on the owner's Pi 4 (native RISC OS 5.31).

- **Faster string searches (C8).**
  - `strstr` jumps from one copy of the needle's first byte to the next, instead of measuring the haystack and comparing at every byte: 6 to 10 times faster on a line of text. On the Pi 4, a search that finds nothing went from 1163 to 117 ns.
  - `strrchr` works a word at a time.
  - `strspn`, `strcspn` and `strpbrk` look each byte up in a map of the set once past the first 8 bytes.
  - `memmem` jumps from one copy of the first byte to the next.
  - Exactly the same results.
  - Pi test `Search`.

## 5.0.3.11-rc6 (2026-11-25, pre-release, tag v5.0.3.11-rc6)

5.0.3.11-rc5 without T7. libtool `-version-info` 10:0:5. rc5's `Procs` passed on the owner's Pi 4 (native RISC OS 5.31).

- **T7 withdrawn: `gettimeofday` and `clock_gettime (CLOCK_REALTIME)` read RISC OS's clock (OS_Word 14) on every call again,** as in 5.0.3.10 (centisecond resolution). rc3's version could disagree with `time ()` and file timestamps near a second boundary, saw a change to the clock up to a second late, and cost more per call. `CLOCK_MONOTONIC` keeps its microsecond resolution (T6). Pi test `RealTime` removed.

## 5.0.3.11-rc5 (2026-11-25, pre-release, tag v5.0.3.11-rc5)

5.0.3.11-rc4 plus C7. libtool `-version-info` 10:0:5. rc4 passed on the owner's Pi 4 (native RISC OS 5.31).

- **`UnixLib$Processors` (C7).** `sysconf`'s processor count stays 1, but a port that needs another answer (one that starts "processors - 1" worker threads, say) can set `UnixLib$Processors` (1 to 64) in its `!Run`. Pi test `Procs`.

## 5.0.3.11-rc4 (2026-11-25, pre-release, tag v5.0.3.11-rc4)

5.0.3.11-rc3 plus C5 and C6. libtool `-version-info` 10:0:5. rc3 passed on the owner's Pi 4 under RISC OS on Linux.

- **Faster string compares and searches (C5).** `strcmp`, `strncmp`, `memcmp`, `strchr` and `memchr` work a word at a time, and `strcasecmp`/`strncasecmp` skip equal bytes and words without converting case: 2-4 times fewer instructions on longer strings (`strcmp` of 64 equal bytes 393 -> 163, `strcasecmp` 724 -> 164). Exactly the same results. Pi test `Strings`.
- **Faster `strtol`, `strtoul`, `strtoll`, `strtoull` and `atoi` in base 10 (C6):** no division to work out the overflow limits (`strtol ("123456")` 373 -> 196 instructions). Exactly the same results.

## 5.0.3.11-rc3 (2026-11-25, pre-release, tag v5.0.3.11-rc3)

5.0.3.11-rc2 plus T6, T7 and K13. libtool `-version-info` 10:0:5. rc2 passed on the owner's Pi 4 (native RISC OS 5.31) and on RISC OS on Linux 1.0.0058 in QEMU.

- **A cheaper monotonic clock (T6).** `clock_gettime (CLOCK_MONOTONIC)`, `nanosleep` and the timed waits read the clock with one call to Linux's own clock under RISC OS on Linux (nanosecond resolution), and natively without the 64-bit divisions (1.7 µs a read on a Pi 4, was 3.9 µs). Pi test `Clock`.
- **A finer time of day (T7).** `gettimeofday` and `clock_gettime (CLOCK_REALTIME)` have the monotonic clock's resolution (was a centisecond) and no longer read OS_Word 14 every time; RISC OS's clock is checked once a second. Pi test `RealTime`.
- **Thread exit and the heap (K13).** A thread ending with thread-specific values set freed their records with thread switching on, so another thread in `malloc` or `free` at that moment could corrupt the heap. Found by the web browser. Pi test `KeyDest`.

## 5.0.3.11-rc2 (2026-11-22, pre-release, tag v5.0.3.11-rc2)

5.0.3.11-rc1 plus seven fixes first taken in 5.0.3.4-rc1 and withdrawn with it before they ran on RISC OS. They have run since 6 November in the web browser's copy of this library on a Pi 4, and were reviewed a third time against everything added since October. libtool `-version-info` 10:0:5. rc1's own changes passed on the owner's Pi 4 (native RISC OS 5.31) and on RISC OS on Linux 1.0.0058 in QEMU.

- **The DDEUtils prefix (C1):** with `*Prefix` set, UnixLib programs no longer hang at start-up.
- **Destructor functions run at exit (I1):** a program's `.fini_array` (C `__attribute__((destructor))`, libgcov's exit hook) now runs, after the atexit functions and C++ static destructors, as on other systems. Pi test `FiniArray`.
- **`pthread_once` (P3)** no longer holds one lock for every init routine, so `std::async` and similar no longer deadlock. Pi test `Once`.
- **`pthread_cond_timedwait` (P4):** deadlines on time (they ran up to a second late, or were wrong for CLOCK_MONOTONIC), safe across the clock's wrap, and a signal just before the deadline is no longer lost. An expired deadline still lets go of the mutex for a moment. Pi test `TimedWait`.
- **`sysconf` (C2):** `_SC_NPROCESSORS_ONLN` gives 1 (it gave 2048), `_SC_NPROCESSORS_CONF` is new, and `_SC_PHYS_PAGES` gives the RAM's pages (capped at 2 GB). Programs built with the old header keep the old answers.
- **`scanf` (C3):** `ll`, `hh`, `j`, `q`, `z`, `t` and `%Lf` store the right sizes.
- **`fread`/`fwrite` (C4)** continue correctly after a short transfer.

## 5.0.3.11-rc1 (2026-11-22, pre-release, tag v5.0.3.11-rc1)

5.0.3.10 plus seven fixes from riscos-unixlib-web, the web browser's private copy of this library, where they have run in the WebKit port on a Pi 4 for weeks. Not yet run on RISC OS as part of this library. libtool `-version-info` 10:0:5 (one new function).

- **`pthread_rwlock_init` no longer says EBUSY (P8)** for memory that held another lock; GLib aborted. Pi test `RwLock`.
- **`pthread_suspend_thread` really stops the thread (P9).** The scheduler ran suspended threads anyway. Pi test `Suspend`.
- **`mkdtemp` (H3),** from POSIX.1-2008.
- **`socketpair` works (N3).** It never did on RISC OS's Internet stack. It makes a loopback TCP pair, also for AF_UNIX. Pi test `SockPair`.
- **Fatal signal reports say more (O2):** the registers at a SIGILL, SIGSEGV or SIGBUS, and the RISC OS error (and the registers from RISC OS's exception dump) for SIGEMT and SIGFPE.
- **VFP at exit and exec (Z2):** the main thread's context is made active before the heap, which holds other threads' contexts, is removed.
- **Start-up (R3):** an error from ARMEABISupport's stack allocation is treated as no stack.

## 5.0.3.10 (2026-11-14, tag v5.0.3.10)

The same code as 5.0.3.10-rc1: 5.0.3.9 plus Q4. libtool `-version-info`
9:2:4. Tested on the owner's Pi 4 under RISC OS on Linux: TORCS, relinked
with rc1, loads its tracks without the stall.

## 5.0.3.10-rc1 (2026-11-14, pre-release, tag v5.0.3.10-rc1)

5.0.3.9 plus Q4. Not yet run on RISC OS. libtool `-version-info` 9:2:4.

- **A bad fd costs no SWI again (Q4).** Since 5.0.3.7, an fd call on a descriptor that isn't UnixLib's (`read`, `close`, `fcntl` and so on) asks ARMEABISupport, which costs a SWI; under RISC OS on Linux that is a trap. TORCS, trying a bad fd 13,500 times a second, stalled while loading a track. ARMEABISupport's fds are all numbered from 1000, so for a lower one UnixLib now returns EBADF straight away, as it did before. Results are unchanged.

## 5.0.3.9 (2026-11-11, tag v5.0.3.9)

The same code as 5.0.3.9-rc1: 5.0.3.8 plus M2. libtool `-version-info`
9:1:4. Tested on the owner's Pi (native RISC OS): Pi test `LSeek` passes,
every check ok.

## 5.0.3.9-rc1 (2026-11-11, pre-release, tag v5.0.3.9-rc1)

5.0.3.8 plus M2. Not yet run on RISC OS. libtool `-version-info` 9:1:4.

- **lseek past the end of a file no longer extends it (M2).** On RISC OS, setting a file pointer past the end extends the file with zeros at once; POSIX lseek doesn't change the file. SQLite reads at offset 24 of a new database, so the Web Browser's databases became 24 zero bytes and "not a database". The position is now remembered: a read there gives end of file, and a write fills the gap, as in POSIX. New Pi test `LSeek`.

## 5.0.3.8 (2026-11-11, tag v5.0.3.8)

5.0.3.8-rc1 plus Q3. libtool `-version-info` 9:0:4. Tested on a Pi 4
(native RISC OS 5.31): VFPPollTR and VFPPollTRThr (Thumb code calling
`__pthread_vfp_reclaim` after every Wimp_Poll and Wimp_StartTask) pass,
with their own VFP context every time and no repeated instruction; `Shm`
passes in full, including Q3's mappings.

- **mmap with PROT_NONE or PROT_READ no longer aborts on hardware (Q3).** With ARMEABISupport 1.08 on a real machine, UnixLib's zeroing of a `PROT_NONE` anonymous mapping aborted (the Web Browser's JavaScript JIT guard pages), and reading a file into a `PROT_READ` mapping would too. UnixLib now fills such mappings while they are writable and then gives them the protection asked for, recorded so that a read-only mapping is never written back. `mprotect` of a bad address now returns -1 with errno EINVAL. Pi test `Shm` checks both kinds of mapping.

## 5.0.3.8-rc1 (2026-11-11, pre-release, tag v5.0.3.8-rc1)

5.0.3.7 plus Z1. Not yet run on RISC OS. libtool `-version-info` 9:0:4
(one new function).

- **Floating point after Wimp_Poll in Thumb programs (Z1).** On native RISC OS, the Wimp hands a task its VFP context back lazily, and VFPSupport then restarts the first VFP instruction 2 bytes early if it is Thumb code (a VFPSupport bug). Pi test VFPPoll showed it: ARM builds always found their own context; the Thumb build re-executed the instruction before its first VFP instruction after almost every poll. The Web Browser's Strada (Thumb-2) stopped with "Illegal Instruction" there. New function `__pthread_vfp_reclaim()` (`<unixlib/local.h>`): a Thumb program calls it straight after Wimp_Poll, Wimp_PollIdle or Wimp_StartTask returns, and the context is active before any floating point. ARM programs don't need it. New Pi tests VFPPoll (and Thumb, threaded, and reclaim variants).

## 5.0.3.7 (2026-11-10, tag v5.0.3.7)

The same code as 5.0.3.7-rc4: 5.0.3.6 plus Q1, Q2, K12 and J1 (see the rc
entries below). libtool `-version-info` 8:3:3; PThreadTicker 0.04. Tested
on RISC OS on Linux: `Shm` passes with ARMEABISupport 1.08, and mixed
linking passes riscos-crossdev's 12 MixTest checks with ARMEABISupport
1.05 and 1.08; riscos-gtk's Geany runs mixed-linked against 26 shared
libraries. On native RISC OS 5, MixTest passes and the mixed-linked
L3afpad runs, both while Iris was running.

## 5.0.3.7-rc4 (2026-11-08, pre-release, tag v5.0.3.7-rc4)

5.0.3.7-rc3 plus J1. Not yet run on RISC OS. libtool `-version-info`
8:3:3 (no new functions).

- **Mixed linking (J1).** A program can now be linked dynamically, with its other libraries as shared objects loaded by SOManager, while UnixLib stays linked into it from `libunixlib.a` (riscos-crossdev's "mixed" programs). The library recognises such a program (the linker defines `_DYNAMIC`) and then starts its heap after the shared libraries' data, runs their constructors, and tells SOManager when the program ends. Signal handlers and thread switching also work while the program is in library code. Ordinary static programs behave exactly as before. From riscos-crossdev's prototype, which passed 10 tests on RISC OS on Linux.
- **The shared library can be built, checked, installed and packaged** (build tooling only; the library is unchanged). With a GCCSDK toolchain that has shared library support: `make shared` builds `libunixlib.so.5` and checks that it exports everything GCCSDK's `libunixlib.so.5.0.0` does (same names, types and data sizes), `make install-shared` installs it so programs link dynamically against it, `make shared-tests` builds tests linked dynamically, and `make shared-release TAG=...` makes the `UnixLibShared` package for a release. See docs/MAINTAINING.md.

## 5.0.3.7-rc3 (2026-11-08, pre-release, tag v5.0.3.7-rc3)

5.0.3.7-rc2 plus K12. The library is the same as rc2; only the
PThreadTicker module changes. libtool `-version-info` 8:3:3.

- **PThreadTicker 0.04 (K12).** Its "in use" error now has its own number, &823900, from the error block ROOL allocated to PThreadTicker (it was 0). Nothing else changes; programs that use 0.03 use 0.04.

## 5.0.3.7-rc2 (2026-11-06, pre-release, tag v5.0.3.7-rc2)

5.0.3.7-rc1 plus Q2. Not yet run on RISC OS. libtool `-version-info`
8:3:3.

- **`fstat` and `fsync` of shared memory work with ARMEABISupport 1.08 (Q2).** 1.08 has no file information for shared memory and its fsync is for files, so in rc1 `fstat` of a `shm_open` fd failed with EINVAL (found by ROL-Testbed with Iris 1.039). `fstat` now reports a regular file with the size this program gave `ftruncate`; `fsync` returns 0. ARMEABISupport 1.05: unchanged.
- A diagnostic build option, `-D__UNIXLIB_FDOP_TRACE=1`, logs every failing ARMEABISupport fd call to stderr with its caller. Releases don't use it.
- `build/build-unixlib.sh` can build the shared library too (`SHARED=yes`, with a toolchain that has shared library support). The release's `libunixlib.a` is built as before; a test `libunixlib.so.5` for Iris is offered separately.

## 5.0.3.7-rc1 (2026-11-06, pre-release, tag v5.0.3.7-rc1)

5.0.3.6 plus Q1. Not yet run on RISC OS. libtool `-version-info` 8:3:3
(no new functions).

- **Shared memory works with ARMEABISupport 1.08, and with 1.05 as before (Q1).** ARMEABISupport 1.07 and later number their fds from 1000 and work on them with a new SWI, so with 1.08 a `shm_open` fd failed `close`, `dup`, `ftruncate` and `mmap`. UnixLib now finds out which ARMEABISupport is loaded and uses either interface. With 1.07 and later, its fds also work with `read`, `write`, `lseek`, `fstat`, `fsync`, `fcntl` (close-on-exec, advisory locks) and `dup2`, and `open` takes a new `O_SHAREDFILE` flag for files shared through ARMEABISupport (an ordinary open with 1.05). From Lee Noar's GCCSDK UnixLib change, reimplemented for both versions, with fixes. Also, for every version: `isatty` of a bad fd returns 0 (it was -1), and `mmap` with `MAP_ANON` ignores `fd`. New emulator test (both versions) and Pi test `Shm`.

## 5.0.3.6 (2026-11-03, tag v5.0.3.6)

The same code as 5.0.3.6-rc1: 5.0.3.5 plus P7. libtool `-version-info`
8:2:3. On native RISC OS 5.31 (Pi), `Sem` passes: a 200 ms
`sem_timedwait` times out while another thread runs, a post wakes it at
about 100 ms, a thread waiting in `sem_wait` takes no processor time,
100000 waits and posts take 363 ms, and a signal handler's post ends a
wait with every thread waiting.

## 5.0.3.6-rc1 (2026-11-03, pre-release, tag v5.0.3.6-rc1)

5.0.3.5 plus P7, from riscos-mesa. Not yet run on RISC OS. libtool
`-version-info` 8:2:3 (`sem_timedwait` was already in the library, as a
stub).

- **Semaphores work properly (P7).** `sem_timedwait` was a stub that always failed with ENOSYS (SDL's timer thread never slept); `sem_wait` never blocked, polling instead and leaking a little memory on every call; and a `sem_post` from a signal handler stopped the program. Waiters now sleep until posted (checking every 10 cs for posts from signal handlers and for cancellation), `sem_timedwait` follows POSIX to the centisecond, and `sem_post` is safe in a handler. `sem_timedwait` is now declared in `<semaphore.h>`. No layout changes. Found by riscos-mesa. New host test and Pi test `Sem`.

## 5.0.3.5 (2026-11-03, tag v5.0.3.5)

The same code as 5.0.3.5-rc1: 5.0.3.4 plus M1. libtool `-version-info`
8:1:3. On a Pi 4 (RISC OS 5) in the desktop, `Rename` passes. riscos-gtk
confirmed it on RISC OS 5.31-6 (the RISC OS for Linux test bed): its test
program renames a Text `folderlist.xml`, and Claws Mail linked with rc1
saves its folder list, both of which failed with 5.0.3.4.

## 5.0.3.5-rc1 (2026-11-03, pre-release, tag v5.0.3.5-rc1)

5.0.3.4 plus M1, from the GTK port. Not yet run on RISC OS. libtool
`-version-info` 8:1:3 (no interface changes).

- **`rename()` works on a file whose type isn't the one its extension implies (M1).** In the desktop, renaming a Text `folderlist.xml` gave "No such file or directory", because MimeMap maps `.xml` to &F80 and `rename()` compared that with the file's real type; Claws Mail couldn't save its folder list. Directories with such an extension couldn't be renamed either. Now only a type the name states (`,xyz`) is checked, as `stat()` and `open()` do, and such a file keeps its own type. Renames that worked before give the same result. Found by riscos-gtk. New host test, and new Pi test `Rename`.
- The GitHub builds use riscos-crossdev 1.8.2 (`.riscos-deps`, from the daily workflow's pull request #1). No library change.

## 5.0.3.4 (2026-11-02, tag v5.0.3.4)

The same code as 5.0.3.4-rc5: 5.0.3.3 plus O1, T5, G1, U1, P6 and H2
(see the rc entries below). libtool `-version-info` 8:0:3. On a Pi 4
(RISC OS 5) with rc5, `Preempt` (with and without PThreadTicker),
`ITimer`, `Fault`, `Ticker`, `TickerEarly`, `TickerStartTask`,
`ForkThreads`, `Sched`, `ExitJoin` and `EventFD` all pass. G1, U1, P6 and
H2 are checked by the host and ABI tests; they have no Pi tests of their
own.

One unexplained event: the first `Preempt` run (which passed) was
followed by Pinboard's backdrop conversion failing with "Attempt to use
badly nested error handler". It didn't happen again in four more runs
(rc5 with and without PThreadTicker, rc5 without floating point in the
threads, and the same test linked with 5.0.3.3). Reports welcome.

## 5.0.3.4-rc5 (2026-11-02, pre-release, tag v5.0.3.4-rc5)

rc4 plus H2, from the GTK port. Not yet run on RISC OS. libtool
`-version-info` 8:0:3 (header change only).

- **`strnlen`, `strndup`, `stpcpy` and `stpncpy` are declared without `_GNU_SOURCE` (H2).** They are POSIX.1-2008 functions, but `string.h` declared them only for `_GNU_SOURCE`, so Gnumeric's plug-ins failed with an implicit declaration of `strnlen`. As in glibc, they're now declared by default and for `_POSIX_C_SOURCE 200809L` or `_XOPEN_SOURCE 700`. Strict C, older POSIX modes and C++ see the same header as before, and the library itself is unchanged. Found by riscos-gtk. New ABI check.

## 5.0.3.4-rc4 (2026-10-20, pre-release, tag v5.0.3.4-rc4)

rc3 plus P6, from riscos-reeledit. Not yet run on RISC OS. libtool
`-version-info` 8:0:3 (interfaces added).

- **`pthread_attr_setscope`, `pthread_attr_setinheritsched` and `pthread_attr_setschedpolicy` (P6),** with their get functions and the `PTHREAD_SCOPE_*` and `PTHREAD_*_SCHED` constants. MLT didn't compile without them. UnixLib's threads have one scope and no scheduling policies, so the set functions accept POSIX's values and change nothing (process scope gives `ENOTSUP`, as with glibc). Requested by riscos-reeledit. New ABI check.

## 5.0.3.4-rc3 (2026-10-18, pre-release, tag v5.0.3.4-rc3)

rc2 plus G1 and U1, from the GTK port. Not yet run on RISC OS. libtool
`-version-info` 7:2:2 (no interface changes).

- **`getgrgid_r`, `getgrnam_r`, `getpwuid_r` and `getpwnam_r` follow POSIX (G1).** On failure, or with no such entry, they returned -1 and left `*result` unset. GLib reads `*result`, so with no `/etc/group` (always, on RISC OS) every group lookup read an uninitialised pointer: Gnumeric's File > Properties showed rubbish. `*result` is now NULL unless an entry is returned; "not found" is 0, and errors are error numbers (`ERANGE` when the buffer is too small). Also: `getpwnam_r` no longer overwrites the name it found when `/etc/passwd` exists. Found by riscos-gtk. New host test.
- **A name starting with several slashes works (U1).** `///RAM::RamDisc0.$/Textfile.txt` (Claws Mail, from a `file:///` URI) became `$.RAM__RamDisc0/_.Textfile/txt`. Any run of leading slashes now means one, as on Unix. Found by riscos-gtk. New host test.

## 5.0.3.4-rc2 (2026-10-17, pre-release, tag v5.0.3.4-rc2)

Not yet run on RISC OS. Nothing from the withdrawn 5.0.3.4-rc1 is in it:
the library is 5.0.3.3 plus O1 and T5. libtool `-version-info` 7:2:2 (no
interface changes).

- **Threads and signals work on RISC OS for Linux (O1).** On the Linux port of RISC OS, which runs RISC OS in a Linux user-mode process, a UnixLib program hung the first time a second thread ran, and on any fault. The thread switcher and signal code now do their mode changes and USR-register work through the routines the port's HAL provides, when it has them. On other machines nothing changes: the old instructions run after one extra test. EABI build only. From the ROL-Testbed project; peer-reviewed (the review found and fixed a start-up bug the patch had in the shared-library build). New Pi tests `Preempt` and `Fault`.
- **Sub-second interval timers repeat (T5).** An `setitimer` interval under a second fired once and then not for about 17 minutes: the repeat delay took microseconds as centiseconds. Found by the ROL-Testbed project. New emulator test and Pi test `ITimer`.
- **Builds on GitHub in the riscos-crossdev container image** (the
  version pinned in `.riscos-deps`, now 1.8.1): library, checks and
  `UnixLibTests.zip` from a clean checkout (`ci/build.sh`), on every push.
  A daily workflow opens a pull request when riscos-crossdev makes a new
  release, built and checked with it. From riscos-crossdev's CI chain;
  docs/MAINTAINING.md "Building on GitHub". The library is unchanged.
- The Makefile uses the image's toolchain (`$RISCOS_TOOLCHAIN`) when
  `GCCSDK_ENV` isn't set.

## 5.0.3.4-rc1 (2026-10-11, pre-release, withdrawn)

Withdrawn the same day, before it ran on RISC OS; the tree is back to
5.0.3.3 (commit `a5c2382`). It carried ten fixes adopted from Rob Heaton's
riscos-gcc16 UnixLib (C1, K11, A4, I1, P3, P4, P5, C2, C3, C4). A user
reported that programs built with that library made running programs
abort one after another until the machine locked up, so none of the
changes taken from it ship here until that is understood. Its tag stays
in the history. 5.0.3.3 remains the current release.

## 5.0.3.3 (2026-10-06, tag v5.0.3.3)

The same code as 5.0.3.3-rc1: the fixes from the 2026-10-04 code audit
(Y1, K10, N2, A3, S12, W5, X2; see below), each peer-reviewed in two
rounds. On a Pi 4 (RISC OS 5) with rc1, `ForkWorker`, `EventFD` (with the
cancel part), `ToneStdio` and `ToneStdioDR` all pass and behaved as
expected.

## 5.0.3.3-rc1 (2026-10-04, pre-release, tag v5.0.3.3-rc1)

Fixes from the 2026-10-04 code audit, each peer-reviewed (two rounds).
Not yet run on RISC OS. libtool `-version-info` 7:1:2 (no interface
changes).

- **Waiting for another thread inside `write()`/`read()` and stdio.**
  - A blocking `/dev/dsp` write through stdio (`fwrite`, `fflush`) stopped a threaded program with "pthread_yield called with context switching disabled". The hold was nested 2 deep and only one level was released.
  - The `/dev/midi` wait for a full MIDISynth never let other threads run.
  - A blocking eventfd read couldn't be cancelled. A blocking eventfd write through `fwrite` had the same fatal yield.
  - One helper, `__pthread_held_wait`, now does these waits: it releases only the call's own hold, and doesn't yield when the hold is nested or in a signal handler.
  - The DigitalRenderer write wait now gives up after 2 s, like the SharedSoundBuffer one.
  - Found by the 2026-10-04 audit. MODIFICATIONS.md Y1.
- **fork() in a threaded EABI program (K10):**
  - Only the forking thread exists in the child, as in POSIX. The parent's other threads ran there on the parent's own stacks, and one that finished in the child had its stack freed from under the parent.
  - The stack copy fork keeps for the parent is now taken after the atfork prepare handlers and after the ticker stops.
  - The child drops its "free my stack" flag first.
  - New Pi test `ForkWorker`.
  - Found by the 2026-10-04 audit.
- **The services database (N2):**
  - `getservbyname_r` and friends no longer reset the program's `strtok` state.
  - `getservent()` no longer returns the first entry for ever (it closed the file after every call), and a lookup during a `getservent()` walk no longer restarts it.
  - `getservent_r` returns `ENOENT` at the end and the same entry again after `ERANGE`, as glibc does.
  - A blank or broken line in the services file no longer crashes the parser.
  - Found by the 2026-10-04 audit.
- **`/dev/dsp` on DigitalRenderer (S12):**
  - `SETFRAGMENT` now has limits: exponent 7–16, 2 buffers to about 2 s. The usual "no limit" request asked for 32,767 buffers.
  - `GETBLKSIZE` doubles for 16-bit samples, not mu-law.
  - Found by the 2026-10-04 audit.
- **`swprintf` and `wcsftime` (W5):**
  - `%ls` and `%lc` arguments were garbled (their UTF-8 bytes, one character each); they now work.
  - Format characters above U+00FF are accepted.
  - `swprintf` terminates the buffer on errors.
  - `wcsftime` no longer fails with a huge `maxsize`.
  - Width and precision for `%ls` still count bytes.
  - Found by the 2026-10-04 audit.
- **Exit codes 128–255 (X2):**
  - `exit` kept only 0–127, so `exit (128)` reported success and `exit (200)` 72, while `_exit` kept all 8 bits.
  - Both now give a UnixLib parent's `waitpid` the low 8 bits, as POSIX has it.
  - RISC OS (Sys$ReturnCode) gets at most 127, because there bit 7 means the program died by a signal.
  - Found by the 2026-10-04 audit and its peer review.
- **Heap (A3):** one small gap after the heap no longer caps every later heap area at the gap's size. Before, a 1 MB gap stopped malloc at about the first area + 63 MB. An older RISC OS isn't asked for more SWIs than before. Found by the 2026-10-04 audit; emulator scenarios added.
- **New and extended RISC OS tests:**
  - `ToneStdio` and `ToneStdioDR`: `/dev/dsp` through `fwrite` with a thread running.
  - `EventFD` now also cancels a blocked read.
  - (`ForkWorker` is listed under K10.)
- **Doc correction (E1):** `write()` does hold thread switching off, so rc1's counter race wasn't real for `read()`/`write()`. Only `select()`'s unprotected read was.

## 5.0.3.2 (2026-10-04, tag v5.0.3.2)

The same code as 5.0.3.2-rc2. Changes since 5.0.3.1, all found by the GTK
port (details in the rc sections below and MODIFICATIONS.md):

- **`LLONG_MIN` is a negative `long long`** (it was an `unsigned long long`
  constant; harfbuzz failed to compile). H1.
- **`getservbyname_r`, `getservbyport_r`, `getservent_r` exist** (declared
  but missing; GLib's compile-only check passed and the link failed). N1.
- **eventfd works between threads:** the counter is updated with thread
  switching held off, and a blocking read no longer stops the program with
  "pthread_yield called with context switching disabled". E1.
- libtool `-version-info` 7:0:2.

Run on a Pi 4 (RISC OS 5) with rc2: `EventFD` passes; riscos-gtk's
GTKTest 0.5 (GLib 2.80 main loop, thread pool and eventfd wake-up, GIO
workers; fontconfig, FreeType, harfbuzz, pango, cairo, gdk-pixbuf) passes
glibtest 29/29 three runs in a row and rendertest 22/22. The GTK
dependency stack builds with its LLONG_MIN and getservbyname_r workarounds
removed.

## 5.0.3.2-rc2 (2026-10-03, pre-release, tag v5.0.3.2-rc2)

- **A blocking eventfd read works with threads running.** On the Pi,
  rc1's `EventFD` stopped with "EMT - pthread_yield called with context
  switching disabled": `read()` holds thread switching off for the whole
  call and the eventfd read waited with `pthread_yield ()`. It always did
  (GCCSDK's code too), so GLib's blocking reads would have stopped the
  same way. The wait now releases `read()`'s hold around the yield and
  keeps its return address. The same for a blocking `writev()`.
  MODIFICATIONS.md E1. `EventFD` passes on a Pi 4 with rc2, the blocking
  read woken by another thread.
- RISC OS test `PageMove` (the ARMEABISupport 1.08 reproducer) prints
  REPRODUCED on a Pi 4 with ARMEABISupport 1.08.

## 5.0.3.2-rc1 (2026-10-03, pre-release, tag v5.0.3.2-rc1)

Fixes reported by the GTK port. Not yet run on RISC OS.

- libtool `-version-info` 7:0:2 (interfaces added); the shared library's
  major version stays 5.

- **Not changed: `<dlfcn.h>`.** `dlopen` and friends come from GCCSDK's
  `libdl` (the shared-library loader's, with ENOSYS stubs in its
  `libdl.a`), not from UnixLib, so the header stays. `RTLD_NOLOAD` isn't
  added: that `libdl` would load the library anyway.

- **eventfd's counter is updated with thread switching held off.** A
  `write()` and a `read()` (or two writes) in different threads could
  interleave between loading and storing the 64-bit counter, losing an
  increment or giving the same count to two readers. `select()` also reads
  it under the hold, so it can't see half an update. Found by the GTK port
  (GLib's wakeups). MODIFICATIONS.md E1. New RISC OS test `EventFD`.

- **`getservbyname_r`, `getservbyport_r`, `getservent_r` exist.** They
  were declared in `<netdb.h>` but missing from the library, so a
  configure check that only compiles (GLib) passed and the link failed.
  Found by the GTK port. MODIFICATIONS.md N1.

- **`LLONG_MIN` is a negative `long long`.** It was written as
  `0x8000000000000000LL`, which is an `unsigned long long`, so it compared
  as a large positive number and C++ rejected it in constant expressions
  (harfbuzz). Found by the GTK port. MODIFICATIONS.md H1.

## 5.0.3.1 (2026-10-01, tag v5.0.3.1)

The same code as 5.0.3.1-rc9. Changes since 5.0.3, in short (details in
the rc sections below and MODIFICATIONS.md):

- **Heap past 128 MB** in several dynamic areas, one block bigger than an
  area included; no `mmap` fallback for a dynamic-area heap; all the
  areas are removed at exit (A1, A2). OpenTTD loads 4096x4096 maps.
- **`fork()` works in EABI programs** (the child's exit freed, or tried to
  free, the parent's stack; the parent's stack is kept across the fork)
  (K8). **`_exit (n)` exits with code n** (it took a wait status) (X2).
- **Threads run in a Wimp program that polls often** (the ticker was
  stopped and restarted in every `Wimp_Poll`, so the threads of a program
  polling faster than every 2 cs never ran) (K9). **PThreadTicker 0.03**
  (interface version 2). The pthread RMA block is 640 bytes.
- A fork/vfork child's exit no longer tears down the parent's thread
  ticker, sound stream or MIDI connection; `exec` detaches from
  PThreadTicker; PThreadTicker 0.02 counts users with IRQs off (K5-K7).
- Sound: `/dev/dsp` opened twice, `SOUND_PCM_READ_*`, DigitalRenderer
  takeover, `SETFRAGMENT`, `GETOPTR`; `/dev/midi` when MIDISynth is full
  (S6-S11).
- `sleep`/`usleep`/`nanosleep` with long times and in critical sections,
  `CLOCK_MONOTONIC` across threads, `wcsto*`, `isw*_l`, `swprintf`/
  `wcsftime` formats, `glob()` with large-file `stat`, `mmap64` past 2GB,
  `read()` into another thread's stack, SWI wrapper register lists.
- Riscos-unixlib is described everywhere as an unofficial fork of
  GCCSDK's UnixLib; AI (Anthropic's Claude) has been used as a coding
  assistant.

**Run on RISC OS** (Pi 4, rc4-rc9): BigHeap, HeapCheck, HeapProbe,
ForkOnly, ForkThreads, ForkExec, ExitJoin, FsyncRO, Sched, Ticker,
TickerEarly, TickerStartTask (with and without PThreadTicker 0.03), and
OpenTTD with a 4096x4096 map. **Not run on RISC OS:** the sound tests
(Tone*, Mix, ExitBug, ExitBugSSB, MIDI), so the sound changes (S6-S11)
are checked by the host tests only; `mmap64` past 2GB.

## 5.0.3.1-rc9 (2026-10-01, pre-release, tag v5.0.3.1-rc9)

- **Threads run in a Wimp program that polls often.** The Wimp filters
  stopped the thread ticker in `Wimp_Poll` and restarted it afterwards,
  which began a new 2 cs period each time, so a program polling more
  often than that (SDL programs do) never switched threads: `Ticker` on
  the Pi counted both threads 0. Now the ticker keeps running; a tick
  while the program is in `Wimp_Poll` is held, and the post-filter
  switches threads as `Wimp_Poll` returns. MODIFICATIONS.md K9,
  docs/THREAD-TICKER.md.
- PThreadTicker 0.03 (interface version 2) with the new routines.
  UnixLib 5.0.3.1 uses only 0.03 and earlier UnixLib only 0.01/0.02;
  otherwise a program runs its own copy. The pthread RMA block is 640
  bytes (was 472).
- `UnixLib$TickerStats` lines have `post_switches`.
- RISC OS tests: `Ticker` reports FAIL if a thread never ran.

- Pi 4 with rc8: `ForkOnly`, `ForkThreads` and `ForkExec` PASS (K8, X2);
  `ExitJoin` (X1), `FsyncRO` (F1) and `Sched` (P1, P2) PASS.

## 5.0.3.1-rc8 (2026-10-01, pre-release, tag v5.0.3.1-rc8)

- RISC OS tests: every Obey file first prints the release it was built
  from (`UnixLibTests 5.0.3.1-rc8: ForkOnly`), so a run shows which build
  was tested. The library is unchanged from rc7.

## 5.0.3.1-rc7 (2026-10-01, pre-release, tag v5.0.3.1-rc7)

- **`_exit (n)` exits with code n.** It used to take a wait status, so
  `_exit (1)` looked to the parent like death by signal 1 (and `system()`
  and `popen()` children whose exec failed did this). Found by `ForkOnly`
  on the Pi with rc6, which otherwise worked: no abort, the parent came
  back. MODIFICATIONS.md X2.
- Pi 4 with rc6: `ForkExec` PASS; `ForkOnly` and `ForkThreads` no longer
  abort.

## 5.0.3.1-rc6 (2026-10-01, pre-release, tag v5.0.3.1-rc6)

- **fork() works on EABI.** A fork child's exit aborted in ARMEABISupport
  (rc5 gave SharedUnixLibrary a null stack handle to free; before that it
  freed the parent's stack). The child now drops the ARMEABI flag instead,
  so SharedUnixLibrary frees nothing. fork also keeps a copy of the stack
  in use and puts it back in the parent, since SharedUnixLibrary's copy
  of the parent covers application space only. Found by `ForkOnly` and
  `ForkThreads` on the Pi. MODIFICATIONS.md K8 (rewritten: commands run
  by `system()`/`popen()` were never affected).
- RISC OS tests: `ForkOnly` also checks that a child using the stack
  after returning from fork's caller leaves the parent's stack alone.

## 5.0.3.1-rc5 (2026-10-01, pre-release, tag v5.0.3.1-rc5)

- **A fork/vfork child's exit no longer frees its parent's stack** (EABI).
  SharedUnixLibrary frees the stack named in an exiting process's
  structure, and a child's structure is a copy of its parent's, so the
  child's exit (after a fork, a failed exec, or a command run by
  `system()`/`popen()`) freed the parent's stack and the parent aborted
  later. Found by the new `ForkExec` test on the Pi. MODIFICATIONS.md K8.
- RISC OS tests: `ForkExec` no longer expects an exec of a missing file to
  fail inside the child (on RISC OS it runs as a command, which fails, so
  the child exits non-zero); fork moved to the new `ForkOnly` (no threads)
  and `ForkThreads`.

- Pi 4: `*RMKill PThreadTicker` is refused while a UnixLib program uses
  the module, which settles the review's disputed point (OS_Module 18's
  R4 is the private word's contents).
- RISC OS tests: `ForkExec` (`fxtest`): fork, vfork + a failing exec, and
  system() from a program with two busy threads; the threads must keep
  running, and with the module loaded, its count must not change and
  RMKill must be refused.

- Pi 4 result for 5.0.3.1-rc4: `BigHeap` PASS (two full 128 MB areas and
  a third, then one 200 MB block across them), `HeapCheck` PASS. OpenTTD
  relinked with rc4 loads a 4096x4096 map.

## 5.0.3.1-rc4 (2026-10-01, pre-release, tag v5.0.3.1-rc4)

- **One heap block can be bigger than 128 MB.** The heap's new dynamic
  areas are made directly after each other (RISC OS 5 puts an area at
  the base asked for: `HeapProbe` on a Pi 4), so the heap stays one range
  of addresses and malloc sees one heap. If the space after an area is
  taken, the heap goes on in an area elsewhere and continues end to end
  from there. Reviewed by two models; fixes from that are in
  MODIFICATIONS.md (A2). `tests/emu/heap_test.py` rewritten (37 checks).
- RISC OS tests: `BigHeap` also allocates one 200 MB block.

- RISC OS tests: `HeapCheck` no longer counts its own heap area (it has
  the same name), which made it report FAIL after a good `BigHeap` run.
  Pi 4 result for rc3: `BigHeap` PASS, 320 MB in three areas; one
  128 MB + 64 KB block refused (RISC OS caps that area at 128 MB too).
- RISC OS tests: `HeapProbe` (`daprobe`), a probe for a heap block over
  128 MB: tries a dynamic area placed right after another, and physical
  memory pool areas of 256 MB to 1 GB. Removes every area it makes.

## 5.0.3.1-rc3 (2026-10-01, pre-release, tag v5.0.3.1-rc3)

A heap past 128 MB, for the OpenTTD port. **Not yet run on RISC OS.**

- **A heap past 128 MB.** RISC OS 5 gives every new dynamic area a
  maximum of 128 MB, whatever is asked for, so a heap in one dynamic area
  stopped at 128 MB with memory free (OpenTTD). When the heap's area is
  full, malloc now carries on in a new area named after the first
  (`OpenTTD Heap 2`, `3`…), and all of them are removed at exit and
  `exec`. With a heap in dynamic areas malloc no longer falls back to
  `mmap`, which left ARMEABISupport `mmap#N` areas behind (and the
  allocation still failed). One allocation still has to fit in one area;
  a request bigger than an area's usual maximum gets an area of its own
  if RISC OS allows it. New emulator test `tests/emu/heap_test.py`.

## 5.0.3.1-rc2 (2026-10-01, pre-release, tag v5.0.3.1-rc2)

The rest of the problems found by the 2026-10-01 review. **Not yet run on
RISC OS.** The library's exported symbols are the same as 5.0.3.1-rc1's
apart from one internal function (`__mmap_offset32`).

- **`nanosleep`, `sleep`, `usleep`:** long sleeps are made in chunks
  `ualarm` can express (above about 71 minutes it overflowed and the sleep
  ended early, after which `nanosleep` busy-waited for the rest);
  `nanosleep` sleeps again if a sleep ends early without a signal; waiting
  no longer aborts the program when called with thread switching held off;
  `usleep` with 1000000 or more now fails with `EINVAL` instead of setting
  `errno` and sleeping anyway.

- **`CLOCK_MONOTONIC`:** the last value returned (64 bits) is read and
  updated with thread switching held off, so another thread can't see half
  an update and make the clock jump ahead and stick.

- **`wcstol` and the rest of `wcsto*`:** numbers longer than 127
  characters are converted in full (they were cut short).

- **`iswalpha_l` and the other `isw*_l`/`tow*_l` functions:** characters
  outside 0-255 return 0 (or are returned unchanged) instead of reading
  past the end of the ctype tables, as the non-locale versions already did.

- **`read()` into a stack buffer:** a buffer in another thread's stack is
  mapped in before the read even when that stack lies below the calling
  thread's stack pointer (it was skipped). This costs one SWI per `read()`
  of a RISC OS file for buffers that were skipped before.

- **`/dev/dsp`:** `SNDCTL_DSP_SETFRAGMENT` checks the size before using it
  (a size exponent above 31 was undefined) and keeps fragments to at most
  half the 2 s limit (a bigger one made `GETOSPACE` report 0 fragments for
  ever); `GETOPTR` after `SNDCTL_DSP_RESET` counts from zero instead of
  returning a huge block count; the 8 KB conversion buffer is allocated on
  first use instead of being in every program's static data.
- **`/dev/midi`:** when MIDISynth is full, a write that sent nothing no
  longer returns 0 (which write-all loops retry for ever): `O_NONBLOCK`
  writes fail with `EAGAIN`, blocking ones wait up to 2 s for room, then
  fail with `EIO`. Closing `/dev/midi` resets MIDI hardware only if the
  program sent something.

- **Thread ticker:** `exec` detaches from the PThreadTicker module (a
  program that `exec`'d stayed counted, so the module couldn't be killed
  until a reboot). The `busy` flag that keeps the ticker re-check out of
  start/stop is a count, so a nested call can't clear it early.
- **PThreadTicker 0.02:** the count of programs using the module is
  updated with interrupts off (`OS_IntOff`), so two programs starting or
  quitting at once in TaskWindows can't lose a count. Same interface;
  works with every UnixLib that uses the module.

- **`mmap64`** maps file offsets from 2GB up to 4GB-1 on EABI (it gave
  `EOVERFLOW` above 2GB-1); `munmap`/`msync` write back to the right place
  for them. `mmap` with a negative offset fails with `EINVAL` (it mapped
  from the wrong place). Compiled and checked by reading, not yet run.

- **SWI wrappers:** those that gave R0 as an input only, although an X SWI
  returns its error pointer there, now mark it as changed (`common/env.c`,
  eleven Socket calls, SharedCLibrary `getservbyname`/`getservbyport`);
  the DigitalRenderer calls that pass a sample buffer list `"memory"`.
  Latent: no wrong code was found from either. MODIFICATIONS.md R1 no
  longer says every wrapper was checked (the 18 in `DRender.h` weren't).

- libtool `-version-info` 6:0:1 (interfaces were added since the
  import; the shared library's major version stays 5).
- Docs: `2026:` markers added where seven files lacked them;
  `docs/TODO.md` renumbered and the fixed items removed; test counts in
  `tests/README.md` updated.

- README and MODIFICATIONS.md say that AI (Anthropic's Claude) has been
  used as a coding assistant; MODIFICATIONS.md has entries W3, W4, T3, T4,
  S10, S11, K6 and K7 for the fixes above.

## 5.0.3.1-rc1 (2026-10-01, pre-release, tag v5.0.3.1-rc1)

Fixes for problems in 5.0.3 (and earlier) found by an independent review
of all the changes (2026-10-01). **Not yet run on RISC OS**, so released as
a pre-release (followed by 5.0.3.1-rc2; once the Pi tests pass, 5.0.3.1
is tagged final).
The library's exported symbols are the same as 5.0.3's apart from one
internal function (`__pthread_ticker_owner`).

- Numbered as UnixLib 5.0.3.1 (`configure.ac`, `doc/UnixLib/Help`).

- **Thread ticker: a fork/vfork child's exit no longer tears down the
  parent's ticker.** `_exit()` in the child (e.g. after a failed `exec`)
  freed the parent's pthread RMA block and detached it from PThreadTicker;
  the parent then restarted its ticker on the freed block, which now holds
  running code and counters. Only the process that set the ticker up
  (`__pthread_ticker_owner`) frees it now.
- **Sound: a fork/vfork child's exit no longer closes the parent's
  SharedSoundBuffer stream or MIDISynth connection, or stops its
  DigitalRenderer session.**
- **`/dev/dsp` opened a second time no longer breaks the first
  descriptor** (it closed its stream, reset its settings, and closing it
  switched the first to DigitalRenderer; SDL's device probing does this).
  Further opens share the first one's stream and settings.
- **`SOUND_PCM_READ_RATE` no longer sets the rate to 4000 Hz**
  (`READ_CHANNELS` and `READ_BITS` had the same problem): they are told
  apart from SPEED/CHANNELS/SETFMT by the full request now, in both of
  `<sys/soundcard.h>`'s encodings (with or without `<sys/ioctl.h>` first).
  `GETTRIGGER` likewise.
- **DigitalRenderer takeover:** a program whose DigitalRenderer session
  another program took over no longer stops that program's sound when it
  exits, and doesn't take it back on every write either (it streams into
  the new owner's session, as before). The owner's pid is kept in the
  system variable `UnixLib$DSPOwner`; programs built with older UnixLibs
  don't set it, and can't be told apart.
- **`swprintf` and `wcsftime` refuse formats with characters above 0xFF**
  (EILSEQ / 0). Characters such as U+FF25 were narrowed to `%` and started
  conversions with no argument behind them.
- **`glob()` with `GLOB_ALTDIRFUNC` in programs built with
  `_FILE_OFFSET_BITS=64`** no longer overruns a stack buffer by 8 bytes
  (new in 5.0.2: the program's `gl_stat` fills the larger struct stat).
- Docs: README, `doc/UnixLib/Help`, MODIFICATIONS, the PThreadTicker
  ReadMe and MAINTAINING say that riscos-unixlib is an **unofficial fork**
  of GCCSDK's UnixLib, not a GCCSDK release; `configure.ac`'s bug-report
  address is this repo's issues page.
- Tests: host tests for the sound, wide-character and ticker fixes (dsp
  156 checks, midi 24, ticker 38, new `tests/host/wchar` 8); the previous
  code fails them. The sound tests now use UnixLib's `<sys/soundcard.h>`
  (they used the PC's). Not covered: `__pthread_prog_fini` itself (only
  the ticker functions it calls are), and `glob()` (checked by its stack
  frame size only).
- The fixes were reviewed again (Opus and Sonnet). That review found a
  regression in the first version (`SNDCTL_DSP_PROFILE` special case broke
  `GETODELAY` for programs including `<sys/ioctl.h>` first), two
  DigitalRenderer programs fighting over it, and a vfork case; fixed.

## 5.0.3 (2026-09-30, tag v5.0.3)

Fixes found by Warzone 2100 (on another user's Pi 4) and riscos-plex. The
library's exported symbols are the same as 5.0.2's, and only 6 objects'
machine code changed. Checked with the emulator test (`tests/emu/swi_test.py`,
which fails on 5.0.2) and `make check`; not yet run on the machine where
Warzone crashed.

- Numbered as UnixLib 5.0.3 (`configure.ac`, `doc/UnixLib/Help`).

- **Build paths no longer end up in `libunixlib.a`** (riscos-plex). The
  debug information in the 5.0.2 library recorded the directory it was
  built in (and the toolchain's header directory under the builder's home
  directory), and programs linked with it and shipped as ELF, or kept as
  `_g` debug builds, carried them too. `build/build-unixlib.sh` now maps
  them to `/riscos-unixlib` and `/gccsdk-env` (`-fdebug-prefix-map`) and
  stops if the library or the module still contains a path from the
  build machine; `make release` checks every release file the same way.
  The machine code is identical; only the debug information changes.
  AIF programs (`!RunImage`) never had them: elf2aif leaves out debug
  sections.

- **`read()` into a stack buffer whose pages hadn't been used yet could
  kill the program** ("Fatal signal received: EMT trap"; Warzone 2100 with
  fontconfig on one Pi 4). ARMEABISupport maps a stack's pages in when
  they're first touched, but a SWI (OS_GBPB) writing to such a page
  aborts in SVC mode. `read()` on a RISC OS file now reads one byte of
  each page of the part of the buffer that is in a stack first
  (`ARMEABISupport_StackOp` 2 and 3 say whether it is, and the stack's
  bounds). Buffers outside a stack aren't touched; nothing is written.
  GCCSDK's fontconfig port had worked around the same thing.

- **`ctime`, `ctime_r`, `asctime` and `asctime_r` returned a bad
  pointer** (Warzone 2100: crash in `strlen` at start-up on one Pi 4).
  The inline wrapper for Territory_ConvertDateAndTime in `time/stdtime.c`
  didn't say the SWI changes R2 ("bytes left in the buffer"), so GCC
  returned that instead of the buffer: 39 (&27) with the static buffer,
  1 with a caller's 26-byte buffer. Fixed, and every inline SWI wrapper
  was checked against the PRM:
  - `OS_GBPB` read/write (`internal/os.h`): R2 is an output (address after
    the last byte);
  - `OS_GetEnv` (SharedCLibrary build, `stdio/err.c`): R1 and R2 are
    outputs;
  - SharedCLibrary `gethostbyname`: R0 and R1 are outputs, and it returns
    NULL on failure (it returned whatever was in R1);
  - wrappers that pass pointers (file names, buffers, the Socket SWIs)
    now say the SWI reads or writes memory ("memory" clobber).
  None changes an interface: the library exports exactly the same
  symbols, and only 6 objects' code changed (`stdtime.o`, `dev.o`, and
  register allocation in `rename.o`, `tty.o`, `vfork.o`, `symlink.o`).

- Docs: MODIFICATIONS.md lists every difference from GCCSDK UnixLib
  (file inventory, and for each change the problem, evidence, reasons,
  effect and how it was checked).

## 5.0.2 (2026-09-29, tag v5.0.2)

**Tested on RISC OS:** the `LargeFile` test on a Pi (SDFS): a 3GB file,
seeking, sizes and data past 2GB with the POSIX and stdio calls, EOVERFLOW
at 4GB and EFBIG at 5GB, all ok, PASS. The pre-release v5.0.2-rc1
(2026-09-28) had the same library.

### Since 5.0.2-rc1

- Pi tests: the programs `largefile`, `exitjoin` and `fsyncro` had the same
  names as their Obey files apart from case, which is the same name on RISC
  OS, so unzipping overwrote one with the other (the LargeFile test crashed
  with "undefined instruction at &8034"). Renamed `lfstest`, `ejtest` and
  `fsrotest`; `tests/riscos/build.sh` now stops on such clashes. Only
  UnixLibTests.zip changes, not the library.

### Since 5.0.1

- Numbered as UnixLib 5.0.2 (`configure.ac`, `doc/UnixLib/Help`).

- **Files over 2GB** (up to 4GB-1, the RISC OS limit) for programs built
  with `-D_FILE_OFFSET_BITS=64` or using the `*64` calls: `struct stat64`
  has a 64-bit `st_size` (new functions `__unixlib_stat64`/`fstat64`/
  `lstat64`; the old `stat64` symbols keep the old layout for libraries
  built with older headers, such as libstdc++), `lseek64` and the stdio
  64-bit calls reach 4GB-1, new `truncate64`/`ftruncate64` and `mmap64`,
  and `fsetpos64` works (it used the pointer instead of the position).
  Nothing changes for programs built without `_FILE_OFFSET_BITS=64`.
  docs/LARGE-FILES.md. Checks: `tests/abi/check.sh` (layouts and
  symbols, in `make check`), Pi test `LargeFile` (passed on a Pi).

- Docs: where to get SharedSoundBuffer and StreamManager (README,
  docs/SOUND.md, the test ReadMe): `ssb.zip` from Andrew Sellors' RDPClient
  page, and John Duffell's own site on the Internet Archive for details.

## 5.0.1 (2026-09-28, tag v5.0.1)

Release files also include `PThreadTicker-0.01.zip` for RISC OS users.

**Tested on RISC OS:** Warzone 2100 (2.3.9-2test1) linked with 0.1.1-rc1,
with the PThreadTicker module, on a Pi: 17 minutes of play with other
tasks running, no crashes; the TickerStats line confirmed the cause
(docs/THREAD-TICKER.md). Not yet run on RISC OS: a program without the
module (the RMA copy; the same code Warzone riscos16/17 ran), refusing
`*RMKill` while in use, and the programs in UnixLibTests.zip.

### Since 0.1.1-rc1

- Numbered as UnixLib 5.0.1 (`configure.ac`, `doc/UnixLib/Help`).

- The `UnixLib$TickerStats` line gives the program's leaf name (it was
  the full path cut to 47 characters) and a Wimp version of 0 when there
  is no task (it printed whatever was in R1).

## 0.1.1-rc1 (2026-09-27, pre-release, tag v0.1.1-rc1)

Pre-release of 5.0.1, not tested on RISC OS; everything below is in 5.0.1.

### Library

- **Thread ticker can run from a module, PThreadTicker** (new
  `module/pthticker.s`, `incl-local/internal/ticker.s`, new
  `pthread/ticker.c`), from Warzone 2100's request to find the root cause
  and stop running code out of an RMA data block. The ticker handler and
  the Wimp filters are one set of routines, assembled into the module and
  into UnixLib. When the module is loaded UnixLib runs its routines (found
  with OS_Module 18 and an interface table; no SWIs, nothing to allocate);
  otherwise it runs its own copy from the RMA block, as below. The module
  refuses to be killed while programs use it. The filters now follow the
  task handle: read afresh when the ticker starts and every ~1.3 s while it
  runs (threads created before `Wimp_Initialise`, like SDL's, left the
  ticker unfiltered for good), and removed with the handle they were
  registered for. SharedUnixLibrary is unchanged (a first version put the
  routines in a SUL "1.17"; withdrawn, SUL belongs to GCCSDK). Details:
  docs/THREAD-TICKER.md. **Needs the Pi tests** `Ticker`, `TickerEarly`,
  `TickerStartTask`, with and without the module.
- **`UnixLib$TickerStats`**: set it to a file name and every UnixLib
  program appends a line of thread ticker counters to it at exit (ticks,
  ticks that found another task paged in, filter calls, task handles), to
  find out on a real machine why the ticker ran in other tasks.
- **Thread ticker handler runs from RMA** (`pthread/_context.s`,
  `pthinit.c`, `incl-local/pthread.h`, `asm_dec.s`), from the Warzone 2100
  port (riscos14). A program with more than one thread installs an
  OS_CallEvery handler to switch threads. It lived in the program's memory,
  so when the ticker fired while another task was paged in, *that* task
  crashed ("Internal error: abort on instruction fetch" in Organizer, while
  Warzone was running). The handler only ever used its RMA block and SWIs,
  so it is now copied there at start-up and runs from there; in another
  task it sees that task's upcall handler and returns. Compile-time checks
  keep the C and assembler descriptions of the RMA block in step.
  **Needs the Pi tests `Ticker` / `TickerEarly`.** Every threaded program
  (OpenTTD, anything using SDL threads) should be relinked with it.
- **Mixed old and new objects can't happen silently any more.** The ticker
  change grew the pthread RMA block in `asm_dec.s`, and UnixLib's makefile
  didn't rebuild assembler files when it changed: Warzone's incremental
  build kept an old `_syslib.o` claiming 120 bytes, the handler was copied
  past the end, and the Pi hung hard. Now assembler files depend on the
  shared assembler definitions, `__pthread_prog_init` stops with a clear
  error if the claimed size doesn't match, and `tools/check-lib.sh` checks
  a library or program (run by every build here). Warzone riscos16/17, built
  consistently, run on a Pi 4 with the ticker active and no aborts in other
  tasks.

- **`sched_get_priority_min` / `sched_get_priority_max`** added
  (`sched/sched_prio.c`, `<sched.h>`), from riscos-mesa: OpenAL Soft found
  `pthread_setschedparam`, enabled its priority code and failed to link.
  Every known policy has the single priority 0 (the scheduler ignores
  priorities).
- **`pthread_setschedparam`** refused every policy (a `||` that should have
  been `&&`). Now SCHED_OTHER/0 is accepted, SCHED_FIFO/RR/SPORADIC give
  ENOTSUP, anything else EINVAL. New threads start as SCHED_OTHER/0; before,
  `pthread_getschedparam` returned uninitialised memory. Pi test: `Sched`.

### Repo (nothing changes in the library)

- `tools/make-release.sh` / `make release TAG=...`: clean build, all
  checks, and the release files (library, patches, tests, the module zip
  with a ReadMe and licence, SHA256SUMS) in `out/release/<tag>/`.
- `tools/check-lib.sh` / `make check-lib FILES=...` (see above). The
  pthread RMA block is now 472 bytes.
- Tests: `tests/host/ticker` (C, fake SWIs) and `tests/emu/ticker_test.py`
  (the built PThreadTicker module and UnixLib's ticker code in the Unicorn
  ARM emulator; skipped without a build or `pip install unicorn`). Pi test
  `TickerStartTask`; the Ticker tests set `UnixLib$TickerStats`;
  UnixLibTests.zip carries the module and `LoadTicker`.

- `build/fetch-sources.sh` fetches and checks GCCSDK and the GCC source
  (pins in `build/sources.conf`); `build-unixlib.sh` uses them by default.
- `tools/elf2aif`: the large-image elf2aif, copied from riscos-openttd.
- `make check` (`tests/check.sh`): host tests, patches match the history and
  apply to GCCSDK, scripts parse. Runs on GitHub Actions. `Makefile` with
  shortcuts. `tools/make-patches.sh` generates `patches/`.
- Host test fakes shared in `tests/host/fake`; `tests/README.md`.
- `docs/MAINTAINING.md`: layout, how to change and release, traps.
- The RISC OS test programs are AIF files (the ELF ones had problems on the
  Pi).

## 0.1.0 (2026-09-26, tag v0.1.0 = `22511f2`)

The first version: everything below, in three parts.

### Fixes from the Warzone 2100 port

Handoff from Warzone 2100 (riscos7), found on the Pi.

- **fsync on read-only files** (`unix/sync.c`): returned -1/EBADF; now 0, as
  glibc does. PhysFS calls fsync before close and gave up on failure, so
  read-only files were never closed ("Error closing config: Bad file
  descriptor", then "This file is already open" on every save).
- **fdatasync()** added (same as fsync).
- **Joining a thread at exit** (`stdlib/atexit.c`): `__cxa_finalize` blocked
  thread switching for the whole walk, so an atexit handler or C++
  destructor that waited for a thread (SDL_WaitThread → pthread_join →
  pthread_yield) hit `__pthread_fatal_error`: "Fatal signal received:
  Aborted" on quit. Switching is now blocked only while the list is read.
- **Unaligned access** (EMT trap in Warzone's map loader): not a UnixLib bug;
  RISC OS faults unaligned loads. Documented in the README porting notes.
- Tests: `ExitJoin` and `FsyncRO` in `UnixLibTests.zip` (renamed from
  UnixLibSound.zip). **Not yet run on RISC OS.**

### Sound

Asked for on the ROOL forum: SharedSoundBuffer output for UnixLib's OSS
device (it makes a big difference to ffplay), and a fix for "every time a
program quits the sound gets reset, even if no audio is used".

- **Exit bug fixed** (`sound/dsp.c`): `_exit()` calls
  `__dsp_exit()` in every program, and it deactivated DigitalRenderer
  whether or not the program had played anything, cutting off whichever
  program was playing. Now only the program that activated DigitalRenderer
  deactivates it. Opening `/dev/dsp` and ioctls no longer stop or
  reconfigure another program's DigitalRenderer session either; settings
  apply when the program first writes.
- **Default format** is 16-bit as intended (the open passed 2 = A-law).
- **SharedSoundBuffer / StreamManager output** for `/dev/dsp` when the modules
  are loaded (SharedSound 1.07+, StreamManager 0.03+, SharedSoundBuffer
  0.07+). Mixes with other programs; any rate 4–96 kHz. Converts S16 LE/BE,
  U8, S8, µ-law, mono/stereo to S16LE stereo. OSS ioctls: SPEED, SETFMT,
  STEREO, CHANNELS, GETFMTS, GETBLKSIZE, SETFRAGMENT, GETOSPACE, GETODELAY,
  GETOPTR, SYNC, POST, RESET, GETCAPS, GET/SETTRIGGER. About 190 ms queued by
  default (the DigitalRenderer path queued about 5 s). Blocking and
  O_NONBLOCK writes. `close()` plays out what's queued. `UnixLib$DSP` =
  `DigitalRenderer` or `SharedSound` picks one.
- **`/dev/midi`** (new `sound/midi.c`, device `DEV_MIDI`): raw MIDI out to a
  MIDISynth module (proposed SWIs in `docs/MIDISYNTH-MODULE.md`) or the MIDI
  module (`MIDI_TxByte`). Notes are turned off on close and at exit.
- Host tests: `tests/host/dsp` (124 checks), `tests/host/midi` (20 checks).
  RISC OS test programs: `tests/riscos` (UnixLibTests.zip). **Not yet run on
  RISC OS.**

### The ports' changes, merged (the first commits)

Merges every UnixLib change made by the RISC OS ports so far. Base: GCCSDK
`64c6f81` (jhamby/riscos-gccsdk), imported unchanged.

#### From the OpenTTD port (riscos-openttd `patches/unixlib`, used since 14.1-riscos1)

- **Wide characters** (`wchar/wmissing.c`, `wchar/wctype.c`): real versions of
  the functions that were "Not implemented" + `abort()`: `wctype`,
  `wctype_l`, `iswctype`, `iswctype_l`, `iswupper`, `iswlower`, `iswblank`
  (and `_l`), `wcscoll`, `wcsxfrm` (and `_l`), `wcscasecmp`, `wcsncasecmp`
  (and `_l`), `wcstol`, `wcstoul`, `wcstoll`, `wcstoull`, `wcstod`,
  `wcstof`, `wcstold`, `swprintf` (no `%ls`), `wcsftime`, `putwc`, `getwc`,
  `ungetwc`. 8-bit/Latin-1, matching UnixLib's ctype tables. The `isw*`
  functions in `wctype.c` return 0 above 255 instead of reading past the
  tables. Fixes C++ programs dying at start with "wctype: Not implemented"
  (libstdc++ `std::locale`). Confirmed on the Pi by OpenTTD and Warzone 2100.
- **High resolution monotonic clock** (`time/clk_gettime.c`):
  `CLOCK_MONOTONIC` = monotonic centiseconds + HAL counter position within
  the centisecond. Checks the counter reloads once per centisecond, else
  falls back. Never goes backwards. Removed a regular stutter in OpenTTD.
- **nanosleep** (`signal/sleep.c`): whole centiseconds via the old sleep, the
  rest waited out on the new clock with `pthread_yield()`. `EINVAL` is now
  returned (it used to set errno and carry on). `rem` is set when
  interrupted.
- **malloc** (`stdlib/alloc.c`): `DEFAULT_MMAP_MAX 0` on EABI. Large blocks
  come from the heap dynamic area instead of leaking `mmap#N` areas.

#### From the SDL2 / riscos-mesa work

No UnixLib source changes: the SDL overlay works around UnixLib (its own
Wimp_PollIdle delay, its own sound driver). The UnixLib problems it found are
recorded in [docs/TODO.md](docs/TODO.md) for a later release.

#### Repo

- `patches/unixlib-riscos.diff`: the whole change set for a GCCSDK checkout.
- `build/build-unixlib.sh`: rebuild just `libunixlib.a` for an installed
  toolchain (reproduces the Warzone toolchain's library exactly).
