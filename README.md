# riscos-unixlib

> **This is an unofficial fork of GCCSDK's UnixLib.** It is not made,
> released or supported by the GCCSDK developers. Its version numbers
> (5.0.1, 5.0.2, ...) continue from the GCCSDK UnixLib 5.0 it is based on,
> but they are this fork's releases, not GCCSDK's. Please report problems
> with it [here](https://github.com/adyoull/riscos-unixlib/issues), not to
> GCCSDK. The official UnixLib is part of GCCSDK:
> <http://gccsdk.riscos.info/>.

UnixLib (the C library of the GCCSDK GCC 10 `arm-riscos-gnueabihf` toolchain)
with the fixes made while porting programs to RISC OS: OpenTTD 14.1,
Warzone 2100 2.3.9 and the riscos-mesa SDL2 work. One place for all UnixLib
changes, so every port links against the same library.

AI (Anthropic's Claude) has been used as a coding assistant on this fork.

**Version: UnixLib 5.0.3.23 (pre-release 5.0.3.23-rc1).** Base: UnixLib 5.0, `gcc4/recipe/files/gcc/libunixlib`
from [jhamby/riscos-gccsdk](https://github.com/jhamby/riscos-gccsdk) at
`64c6f81` (2023-08-11). The first commit is that copy, unchanged; every change
after it is a separate commit.

## What's changed

| Area | Files | Change |
|---|---|---|
| Wide characters | `wchar/wmissing.c`, `wchar/wctype.c` | `wctype`, `iswctype`, `wcscoll`, `wcsxfrm`, `wcs(n)casecmp`, `wcsto*`, `swprintf`, `wcsftime`, `putwc`/`getwc`/`ungetwc`… were stubs that printed "Not implemented" and aborted. libstdc++'s `std::locale` set-up calls `wctype()`, so **any C++ program using iostreams or locales stopped at start-up**. Now simple 8-bit (Latin-1) versions. |
| Clock | `time/clk_gettime.c` | `CLOCK_MONOTONIC` is interpolated inside the centisecond with the HAL counter (`OS_Hardware` 19/20/21), so `std::chrono::steady_clock` and SDL timing are sub-microsecond instead of 10 ms steps. Falls back to centiseconds if the HAL values look wrong. New internal `__ul_monotonic_ns()`. |
| Sleeping | `signal/sleep.c` | `nanosleep` sleeps to sub-centisecond accuracy using the new clock; a bad `timespec` now returns `EINVAL`. |
| Memory | `stdlib/alloc.c` | On EABI, large `malloc`s no longer use `mmap` (each mapping was an ARMEABISupport `mmap#N` dynamic area that was left behind after exit). They come from the heap dynamic area. |
| Heap past 128 MB | `sys/brk.c`, `stdlib/alloc.c` | RISC OS 5 gives each new dynamic area at most 128 MB, so a heap in one area stopped there. When the heap's area is full it now carries on in another made directly after it (`<name> 2`, `3`…), so the heap stays one range and a single block can be bigger than 128 MB. All the areas are removed at exit, and malloc no longer falls back to `mmap` (which left `mmap#N` areas behind). |
| Sound: exit bug | `sound/dsp.c` | Every UnixLib program's exit stopped DigitalRenderer, so quitting *any* UnixLib program cut off another program's sound. Now only the program that played stops it. Opening `/dev/dsp` or changing its settings no longer resets another program's sound either. |
| Sound: mixing | `sound/dsp.c` | `/dev/dsp` plays through **SharedSoundBuffer / StreamManager** when they're loaded: mixed with other programs' sound, any rate resampled. All common OSS formats (16-bit LE/BE, 8-bit signed/unsigned, µ-law, mono/stereo) and the usual ioctls. Falls back to DigitalRenderer. |
| Sound: default format | `sound/dsp.c` | The default format was A-law by mistake (16-bit was intended). |
| fsync | `unix/sync.c` | `fsync()` on a read-only file returns 0 instead of `EBADF` (PhysFS never closed such files); new `fdatasync()`. |
| Exit | `stdlib/atexit.c` | atexit handlers and C++ destructors run with thread switching allowed, so joining a thread in one (SDL_WaitThread) no longer aborts the program as it quits. |
| Threads | `pthread/ticker.c`, `internal/ticker.s`, `module/pthticker.s` | The thread-switching ticker runs from the new **PThreadTicker** module when it's loaded, or from RMA without it, so it can't crash another task that happens to be paged in when it fires (seen with Warzone 2100 and Organizer). Its Wimp filters follow the task handle, including threads started before `Wimp_Initialise`. Threads also run in a program that calls `Wimp_Poll` very often (before 5.0.3.1 they got no time). `UnixLib$TickerStats` logs what it did. `sysconf` reports one processor; a port that needs another answer sets `UnixLib$Processors` (1 to 64) in its `!Run`. See [docs/THREAD-TICKER.md](docs/THREAD-TICKER.md). |
| Large files | `sys/stat.h`, `unix/stat64.c`, `unix/ul_lseek.c`, `stdio/fseeko.c`… | With `-D_FILE_OFFSET_BITS=64`, files up to 4GB-1 (the RISC OS limit): 64-bit `st_size`, `lseek`/`fseeko`/`ftello` past 2GB, `ftruncate64`, `mmap64`. Programs built without it are unchanged, and libraries built with older headers keep working. See [docs/LARGE-FILES.md](docs/LARGE-FILES.md). |
| MIDI | `sound/midi.c` | New **`/dev/midi`**: raw MIDI bytes go to a MIDISynth module (proposed, see [docs/MIDISYNTH-MODULE.md](docs/MIDISYNTH-MODULE.md)) or the RISC OS MIDI module. |

Every difference from GCCSDK UnixLib, with the evidence and reasons: [MODIFICATIONS.md](MODIFICATIONS.md). History: [CHANGELOG.md](CHANGELOG.md). Sound details:
[docs/SOUND.md](docs/SOUND.md). Known UnixLib problems
found by the ports but **not fixed yet**: [docs/TODO.md](docs/TODO.md).

Used by: riscos-openttd (14.1-riscos1 onwards), riscos-warzone2100
(riscos2 onwards). riscos-mesa's own libraries don't need it, but programs
linked with them usually do (`build/TOOLCHAIN.md` there says so).

## Using it

### Patch a GCCSDK checkout before building the toolchain

`patches/unixlib-riscos.diff` is the whole change set against a GCCSDK
checkout (paths `gcc4/recipe/files/gcc/libunixlib/...`):

```sh
patch -d riscos-gccsdk -p1 < patches/unixlib-riscos.diff
```

Use `patch`, not `git apply`: run inside another git repo, `git apply`
silently skips paths outside that repo.

It is the same change as riscos-openttd's
`patches/unixlib/unixlib-riscos-openttd.diff` (only the `index` lines
differ), so either file works.

### Rebuild only libunixlib.a for an installed toolchain

No need to rebuild GCC. With the cross compiler installed in
`GCCSDK_ENV` (default `~/gccsdk/env`; see docs/MAINTAINING.md "Toolchain"):

```sh
make sources      # GCCSDK + GCC source into build/src, checked
make install      # build libunixlib.a, copy it + headers into GCCSDK_ENV
```

- Needs `autoconf2.69`, automake 1.11 (`aclocal-1.11`, `automake-1.11`),
  perl and a host gcc. About 40 s on 2 cores.
- Default `CFLAGS` are `-g -O2 -fstack-clash-protection` (the flags the
  OpenTTD and Warzone toolchains use).
- Output: `build/work/build/.libs/libunixlib.a`. Only the static library is
  built; the ports link `-static`. Then relink your program.
- `make check` runs the host tests and patch checks (no cross compiler
  needed); `make help` lists the rest.

Check: a library built this way from this repo (before the sound work) was
identical (`.text`, `.data`, `.rodata` of all 894 objects) to the
`libunixlib.a` in riscos-warzone2100's `gccsdk-gcc10.2-x86_64-linux-env.tgz`
toolchain.

### Working on it

Read [docs/MAINTAINING.md](docs/MAINTAINING.md) first: layout, how to make
and release a change, and the traps found so far. Tests:
[tests/README.md](tests/README.md).

### Which programs get the changes

UnixLib is linked into each program. A program only gets these fixes when
it is **relinked** against this library (static builds, like the OpenTTD and
Warzone ports), or, for programs using the shared `libunixlib.so` from
`!SharedLibs`, when a new shared library is installed. Most PackMan programs
(ffplay, for example) are built with GCCSDK's GCC 4.7.4 and use *that*
toolchain's shared UnixLib, so they need the change taken into GCCSDK
(`patches/unixlib-sound.diff` is the sound part on its own, for that) and a
new `!SharedLibs` UnixLib release.

### Prebuilt

Releases carry `libunixlib.a` (static, `arm-riscos-gnueabihf`, built as
above; drop it into `<env>/arm-riscos-gnueabihf/lib/` and relink), the
patches, the RISC OS test programs, and `PThreadTicker-<version>.zip`, the
module for RISC OS users (see its ReadMe).

## Porting notes (UnixLib behaviour ported programs trip over)

- **Unaligned reads fault.** RISC OS 5 has alignment exceptions on, so an
  `ldrh`/`ldr` from an odd address aborts ("abort on data transfer",
  reported by UnixLib as SIGEMT, "EMT trap"). Linux on ARM hides this. It
  bites code that walks a byte buffer with a stride that isn't a multiple of
  the member alignment, e.g. casting a file buffer to
  `struct { uint16_t a; uint8_t b; }` and stepping 3 bytes. Fix: mark such
  file-format structs `__attribute__((packed))` (GCC then uses byte loads),
  or `memcpy` into an aligned variable. UnixLib can't fix this for you.
- `popen()` / `system()` run a `*command`, not a Unix shell: `popen("which
  x")` gives "File 'which' not found". Avoid them in ports.
- `getenv("Name$Var")` reads RISC OS system variables.
- `fsync()` before `close()` is fine now, and `fdatasync()` exists.
- Files over 2GB: build with `-D_FILE_OFFSET_BITS=64` and use `fseeko`/
  `ftello`; files can then be up to 4GB-1 (docs/LARGE-FILES.md). Without
  it `off_t` is 32 bits and everything past 2GB is out of reach (0 A.D.'s
  3.26GB data archive was unreadable until it was built this way).
- Clocks: `CLOCK_MONOTONIC` has about microsecond resolution (the HAL
  counter; nanoseconds under RISC OS on Linux), and `clock_getres` says so
  from 5.0.3.13. `CLOCK_REALTIME`, `gettimeofday` and `time` follow RISC
  OS's clock, which moves in centiseconds. Time intervals with
  `CLOCK_MONOTONIC`.
- 32 bits: `long` and `size_t` are 32 bits, so code written on 64-bit
  machines often fails to compile at `std::min(x + 1UL, n)` and similar
  (`unsigned long` against `size_t`, here `unsigned int`); use `size_t`
  literals or casts (CuraEngine's TreeSupport.cpp had one).
- `long double` is `double`. From 5.0.3.13 `fabsl` and the other `l`
  functions are declared; drop any `static long double fabsl` work-round.
- Wide characters: `wchar_t` is 32-bit unsigned; `wprintf`, `fwprintf`,
  `swscanf`, `fgetws`/`fputws` and the other wide stdio functions are
  declared but not in the library (`swprintf` is).
- Threads on other cores (MWC 0.02 or later, from 5.0.3.13-rc8): ask with
  `pthread_attr_setmwc_np (&attr, 1)` for a thread, call
  `pthread_mwc_default_np (1)` early in `main` for every thread the program
  makes (rc9), or set `UnixLib$MWC` to 1 for every program started while
  it's set. With MWC 0.06 or later, the program's own core sleeps while
  its threads wait for these (rc10), and timed waits are accurate to
  about a millisecond or better once such a thread exists (rc11). `pthread_mwc_workers_np ()` says how
  many other cores there are (5.0.3.19). `pthread_attr_setmwc_np (&attr, 0)` keeps a thread on the
  program's own core whatever else asked (rc9): useful for threads that
  call many SWIs (sockets, sound). Give the program a fixed
  WimpSlot and reserve its heap up front, so its memory rarely changes
  size; give worker threads a modest stack with `pthread_attr_setstacksize`
  (it's in RAM for the thread's life; 1 MB by default). Such threads get
  no signals (one they raise goes to the program's own core), can't be
  cancelled asynchronously, and must call SWIs from ARM code, X forms. From rc13
  (MWC 0.08 or later) `pthread_suspend_thread` and
  `pthread_get_thread_registers` work on them too.
- GPU waits (rc12): with V3DRender 0.52 or later and `*V3DRender sleep on`,
  a thread waiting for the GPU lets the program's other threads run. It
  needs a riscos-mesa with libdrm's EINTR retry (27test11 or later).
  `UnixLib$UpCall6` set to 0 turns it off.
- Thread priorities and real-time policies aren't supported:
  `sched_get_priority_min`/`max` return 0 and `pthread_setschedparam` refuses
  SCHED_FIFO/SCHED_RR with ENOTSUP.
- There is no `dlopen`, `open_memstream`, `pthread_mutex_timedlock`,
  pthread barriers or `pthread_getcpuclockid`; no ELF TLS
  (`__aeabi_read_tp`).
- Threaded programs: optionally ship the PThreadTicker module (`PThrTicker`,
  built with the library) and load it from `!Run`; without it the thread
  ticker runs from RMA.
- In a Wimp task, `sleep`/`usleep`/`nanosleep` busy-wait without calling
  Wimp_Poll, so the desktop freezes for the whole sleep (see TODO).
- Sound: open `/dev/dsp` and write; with SharedSoundBuffer loaded several
  programs can play at once. `UnixLib$DSP` = `DigitalRenderer` forces the
  old output. MIDI: write raw bytes to `/dev/midi`. SharedSound is part of
  RISC OS; SharedSoundBuffer and StreamManager come from `ssb.zip`:
  download it from Andrew Sellors' RDPClient page,
  <https://orac.co.uk/software/rdpclient/rdpclient.html> (merge its
  `!System` into yours). John Duffell's own site (now on the Internet
  Archive) has more details:
  <https://web.archive.org/web/20110920080106/http://www.duffell.riscos.me.uk/>.

## Licence

UnixLib is © UnixLib Developers and others under the licences in
[libunixlib/COPYING](libunixlib/COPYING) (mainly BSD-style, with some
LGPL/GPL-with-exception parts). The changes here are Copyright (c) 2026
Andrew Youll (and David Sharp, for the parts that name him), and are offered
under the same terms as the files they change.
