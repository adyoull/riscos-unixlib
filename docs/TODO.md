# UnixLib: known problems, not fixed yet

Found by the OpenTTD, Warzone 2100 and riscos-mesa (SDL2) work. Each one is
worked around in the program or SDL today. Ordered by how much they hurt.

## 1. Sleeping in a Wimp task freezes the desktop

- **Where:** `signal/sleep.c`, `sleep_int()`. When the program is a Wimp task
  or in a TaskWindow (`__get_taskhandle() != 0`) it does
  `while (clock () < before) pthread_yield ();` — it never calls Wimp_Poll,
  so no other task runs for the whole sleep. The new sub-centisecond tail of
  `nanosleep` busy-waits the same way.
- **Affects:** `sleep`, `usleep`, `nanosleep`, so also C++
  `std::this_thread::sleep_for` and anything built on them.
- **Workarounds today:** the SDL overlay's `SDL_Delay` calls its own
  `RISCOS_WimpDelay` (Wimp_PollIdle) on the main thread. **OpenTTD still
  paces with `sleep_for`**, so its window stops other tasks while it waits
  (noted as open in the riscos-mesa START-HERE).
- **Proposed fix:** a hook. UnixLib gets
  `void __riscos_set_sleep_hook (int (*fn) (clock_t cs, void *ctx), void *ctx)`;
  `sleep_int` calls it (when set, on the main thread, as a Wimp task) instead
  of the busy loop. The SDL RISC OS driver registers a function that does
  Wimp_PollIdle and keeps handling its own Wimp events. Without a hook,
  behaviour stays as now. UnixLib itself must not call Wimp_Poll: it doesn't
  own the program's event loop.

## 2. `/dev/dsp` waits by spinning when its queue is full

- **Where:** `sound/dsp.c`: a blocking write with a full queue loops on
  `pthread_yield()` (both the SharedSoundBuffer and DigitalRenderer paths).
  Other threads run, other Wimp tasks don't (in a Wimp task).
- **Better since the sound work:** `O_NONBLOCK` writes now return a short
  count / `EAGAIN` on the SharedSoundBuffer path, and `SNDCTL_DSP_GETOSPACE`
  is accurate, so a program can write only what fits.
- **Fix:** the sleep hook from #1.

## 3. `>` redirection crashes at start-up in a TaskWindow

- Seen with riscos-mesa's `glbench > file` on the Pi: a crash inside
  `__riscosify` during start-up command line redirection. Not investigated;
  glbench grew a `-o file` option instead.
- **Next step:** reproduce with a tiny program (`int main(){puts("x");}` run
  as `prog > file` in a TaskWindow) and get the crash address.

## 4. `popen()` / `system()` are RISC OS commands

- `popen("which x")` becomes `*which x` → "File 'which' not found" (Warzone
  2100's crash handler set-up). Expected behaviour for UnixLib, but easy to
  trip over. Ports avoid them; the riscos-mesa porting guide warns about it.
- Could be improved by a tiny built-in `which` (search `Run$Path` / the
  path given)? Probably not worth it.

## 5. Missing functions (worked around in Mesa)

`dlopen`, `open_memstream`, `pthread_mutex_timedlock`, pthread barriers,
`pthread_getcpuclockid`, ELF TLS (`__aeabi_read_tp`). `open_memstream` and
`pthread_mutex_timedlock` would be small, self-contained additions.

(`sched_get_priority_min`/`max` were on this list via riscos-mesa's OpenAL
port; added in 5.0.1. The scheduler still has no real-time policies:
`pthread_setschedparam` refuses them with ENOTSUP.)

## 6. Small things in the merged code

- The keyboard: SDL's key-up detection polls `OS_Byte 121`; not a UnixLib
  issue, listed in the SDL notes.
- (Fixed in 5.0.3.1-rc2: the missing 0–255 guard in `wchar/wctype_l.c`,
  and the unlocked `hr_last_ns` in `__ul_monotonic_ns`.)

## 7. Sound: not done yet

- `/dev/dsp` recording (no input).
- `/dev/sequencer` / `/dev/music` (OSS event interface with timing). Only
  raw `/dev/midi` exists.
- `/dev/mixer` (volume): could map to `SharedSoundBuffer_Volume`.
- The MIDISynth module itself (riscos-midisynth project; spec in
  `docs/MIDISYNTH-MODULE.md`).
- `SharedSoundBuffer_Flush` is not used (its arguments aren't documented
  here); `SNDCTL_DSP_RESET` closes the stream and the next write reopens it.
- GCCSDK's GCC 4.7.4 UnixLib (used by PackMan programs such as ffplay) needs
  the same change upstream; see README "Which programs get the changes".

## 8. Thread ticker: loose ends

The ticker ran while other tasks were paged in (Warzone 2100). The code is
now safe wherever it fires (the PThreadTicker module runs it, or an RMA
copy without the module) and the likely causes are fixed; see
[THREAD-TICKER.md](THREAD-TICKER.md). Still to do:

- Root cause confirmed on the Pi (threads before `Wimp_Initialise`,
  THREAD-TICKER.md). Not yet run: a program without the module
  (`via=RMA`), `*RMKill PThreadTicker` refusing while in use, and the
  Ticker tests in UnixLibTests.zip.
- **Register the name** "PThreadTicker" with RISC OS Open (an allocation,
  not a code submission) before a wide release.
- A program that dies without reaching `_exit` stays attached to the
  module, which then can't be killed until a restart. A clean-up (e.g. the
  module dropping blocks whose program has gone) would need a way to tell;
  not needed so far.
- Paging outside `Wimp_Poll` (e.g. the program's own `Wimp_StartTask`) will
  still make the ticker fire in other tasks. It was not harmless: while the
  slot is out but the program's handlers are still in, the tick asks for a
  callback, and `__h_cback` ran without its program (Strada, ARMX6, 25 Dec
  2026: the desktop died). Since P183 (5.0.3.19) the callback handler is a
  guard in the RMA block that checks for the program first. **The other
  handlers (error, escape, event, exit) have no such guard;** none has been
  seen to need one.
- The interval-timer handlers in `signal/_signal.s` (`__h_sigalrm_init` and
  friends) are also OS_CallEvery handlers in application space.
  `setitimer` refuses to run in a Wimp task (ENOSYS), which avoids the
  problem there; a program that sets one before `Wimp_Initialise` would be
  exposed. The module could run those too if it ever matters.

## 9. SWIs writing into untouched stack pages

- **Where:** anything that passes a caller's buffer to a SWI that writes
  into it. ARMEABISupport maps a stack page in when USR mode first touches
  it; a SWI writing to a page nobody has touched yet aborts in SVC mode.
- **Done:** `read()` on RISC OS files (`unix/dev.c`, `touch_stack_pages`,
  2026-09-29; Warzone 2100's fontconfig crash).
- **Not done:** Socket reads (`recv`, `recvfrom`, `read` on a socket),
  OS_File loads, `readlink`, and UnixLib's own large stack buffers given to
  SWIs (e.g. `OS_FSControl 37` into a `_POSIX_PATH_MAX` buffer). The same
  helper could be used there, or `touch_stack_pages` could move to a
  shared place.
- **Better:** ARMEABISupport handling SVC-mode faults on stack pages
  (GCCSDK's fontconfig patch mentions using OS_AbortTrap for that). Then
  this workaround could go, and the minimum ARMEABISupport version could be
  raised instead.
