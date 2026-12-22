/* Thread ticker: starting and stopping it, the Wimp filters, statistics.
   Copyright (c) 2026 UnixLib Developers.

   2026: this was assembler in _context.s.  Background, the reasons for the
   design and how to read the statistics: docs/THREAD-TICKER.md.

   With more than one thread, an OS_CallEvery ticker sets a callback every
   2 cs to switch threads.  In a Wimp task, Wimp filters note when the
   program is in Wimp_Poll: a tick then doesn't set the callback, and the
   post-filter switches threads as Wimp_Poll returns (2026, 5.0.3.1: they
   used to stop and restart the ticker, which starved the threads of a
   program polling more often than every 2 cs).
   The ticker routines themselves (internal/ticker.s) run from the
   PThreadTicker module when it is loaded (module/pthticker.s) or from a
   copy in the RMA block: never from the program, which isn't paged in
   when the ticker fires in another task.

   If the system variable UnixLib$TickerStats names a file, a line of
   counters is appended to it when the program exits.  */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <swis.h>

#include <pthread.h>
#include <internal/os.h>
#include <internal/unix.h>

/* The PThreadTicker module's interface table, after its header.  */
#define TICKER_MODULE "PThreadTicker"
#define TICKER_MAGIC 0x6B545450		/* "PTTk" */
struct ticker_interface
{
  unsigned magic, version, entries;
  unsigned handler, start, stop, prefilter, postfilter, attach, detach;
};

/* _context.s: the routines to copy, where they are in the copy (start,
   stop, pre-filter, post-filter), and a way to call one.  */
extern const unsigned __pthread_ticker_offsets[4];
extern void __pthread_ticker_call (void *__block, const void *__routine);

/* The routines in use: the module's or the RMA copy's.  */
static const void *start_routine, *stop_routine, *pre_filter, *post_filter;
static void *module_ws;		/* The module's workspace, if used.  */
static const void *detach_routine;
static int filters_for;		/* Task the filters are registered for.  */
static volatile int busy;	/* In __pthread_start/stop_ticker: a count,
				   so a nested call (start inside stop, say)
				   doesn't clear it for the outer one.  */

/* For the statistics.  */
static int startup_handle, startup_version;
static int first_start_handle = -1;
static unsigned starts, filter_moves, filter_errors;

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
#include <internal/mwc.h>

/* 2026 (P132, for 0 A.D. on the ARMX6): with UnixLib$TickerSolo set (not
   "0") before the program starts, and threads on other cores (MWC), the
   ticker doesn't run while only one of the program's threads is on core
   0 (MWC's idle thread not counted): there is nothing to time-slice, and
   0 A.D.'s main thread was being switched out to the idle thread and
   back 50 times a second.  Core-0 threads then change only when one
   blocks or yields (the idle thread's work, an aux thread's fault or
   signal, waits for one that does).  The ticker starts again when a
   second core-0 thread is made.  Off by default.  */
static int solo_env = -1;
static int solo_held;		/* the ticker is off for this reason */
static unsigned solo_stops;

static int
solo_wanted (void)
{
  if (solo_env < 0)
    {
      char v[4];
      int len = 0;
      solo_env = _swix (OS_ReadVarVal, _INR(0,4) | _OUT(2),
			"UnixLib$TickerSolo", v, sizeof (v) - 1, 0, 3,
			&len) == NULL && len >= 1 && v[0] != '0';
    }
  return solo_env;
}

/* Whether at most one thread other than EXCEPT (and the idle thread) is
   on core 0 and hasn't ended.  */
static int
solo_now (pthread_t except)
{
  if (!__ul_mwc_on || !solo_wanted ())
    return 0;
  int n = 0;
  for (pthread_t t = __pthread_thread_list; t != NULL; t = t->next)
    if (t != except && t->state != STATE_IDLE && !__ul_mwc_is_idle (t))
      n++;
  return n <= 1;
}

static void solo_hold (void);
#endif

/* Task handle and Wimp version (Wimp_ReadSysInfo 5), 0 when not in the
   desktop or not a Wimp task.  */
void
__pthread_ticker_read_task (int *handle, int *version)
{
  int desktop = 0;

  *handle = *version = 0;
  if (_swix (Wimp_ReadSysInfo, _IN(0) | _OUT(0), 3, &desktop) || !desktop)
    return;
  if (_swix (Wimp_ReadSysInfo, _IN(0) | _OUTR(0,1), 5, handle, version)
      || *handle == 0)
    *handle = *version = 0;	/* R1 is undefined when not a task.  */
}

static inline struct __pthread_callevery_block *
block (void)
{
  return __ul_global.pthread_callevery_rma;
}

/* The PThreadTicker module's interface, or NULL if it isn't loaded or
   is not one we know.  */
static const struct ticker_interface *
find_module (const char **base, void **ws)
{
  const struct ticker_interface *t;

  if (_swix (OS_Module, _INR(0,1) | _OUTR(3,4), 18, TICKER_MODULE, base, ws)
      || *base == NULL || *ws == NULL)
    return NULL;
  t = (const struct ticker_interface *) (*base + 0x34);
  /* 2026 (5.0.3.1): interface version 2 (module 0.03) has the routines
     that keep the ticker running in Wimp_Poll, and uses the block's
     'polling' fields; version 1 (0.02) stops it there, which starves the
     threads of a program that polls often.  So use only version 2, else
     our own copy.  (UnixLib before 5.0.3.1 uses only version 1, so it
     ignores the new module and uses its copy.)  */
  if (t->magic != TICKER_MAGIC || t->version != 2 || t->entries < 7)
    return NULL;
  return t;
}

/* 2026: the process that claimed the RMA block and attached to the
   module (SUL's pid, unique while the process exists).  A fork()/vfork()
   child has a copy of, or shares, these variables, but the block and the
   attachment belong to the parent.  */
static pid_t owner_pid;

/* Non-zero in the process that set the ticker up, zero in a fork()/vfork()
   child of it.  Also non-zero if __pthread_ticker_init never ran (a fatal
   error early in __pthread_prog_init): then the block is this process's
   and should still be freed, as before.  */
int
__pthread_ticker_owner (void)
{
  return owner_pid == 0 || getpid () == owner_pid;
}

/* Called once by __pthread_prog_init: use the PThreadTicker module's
   routines if it is loaded, else copy them into the RMA block.  */
void
__pthread_ticker_init (void)
{
  struct __pthread_callevery_block *b = block ();
  const struct ticker_interface *t;
  const char *base;
  void *ws;

  owner_pid = getpid ();

  __pthread_ticker_read_task (&startup_handle, &startup_version);

  if ((t = find_module (&base, &ws)) != NULL)
    {
      b->flags |= 1;
      start_routine = base + t->start;
      stop_routine = base + t->stop;
      pre_filter = base + t->prefilter;
      post_filter = base + t->postfilter;
      detach_routine = base + t->detach;
      module_ws = ws;
      /* The module won't be killed while we're attached.  */
      __pthread_ticker_call (ws, base + t->attach);
    }
  else
    {
      char *code = (char *) b->ticker_code;
      size_t len = __pthread_call_every_code_end - __pthread_call_every_code;

      memcpy (code, __pthread_call_every_code, len);
      _swix (OS_SynchroniseCodeAreas, _INR(0,2), 1, code, code + len - 1);
      start_routine = code + __pthread_ticker_offsets[0];
      stop_routine = code + __pthread_ticker_offsets[1];
      pre_filter = code + __pthread_ticker_offsets[2];
      post_filter = code + __pthread_ticker_offsets[3];
    }
}

static void
ticker_on (struct __pthread_callevery_block *b)
{
  __pthread_ticker_call (b, start_routine);
}

static void
ticker_off (struct __pthread_callevery_block *b)
{
  __pthread_ticker_call (b, stop_routine);
}

/* Register the filters for task HANDLE (0: none), removing them from the
   task they were registered for.  Before 2026 the handle was read once at
   start-up (before Wimp_Initialise) and only re-read while it was 0, and
   the filters were registered only when a thread was created.  */
static void
set_filters (struct __pthread_callevery_block *b, int handle)
{
  if (handle == filters_for)
    return;

  if (filters_for != 0)
    {
      _swix (Filter_DeRegisterPreFilter, _INR(0,3), b->filter_name,
	     pre_filter, b, filters_for);
      _swix (Filter_DeRegisterPostFilter, _INR(0,4), b->filter_name,
	     post_filter, b, filters_for, 0);
      filters_for = 0;
    }

  if (handle != 0)
    {
      if (_swix (Filter_RegisterPreFilter, _INR(0,3), b->filter_name,
		 pre_filter, b, handle))
	filter_errors++;
      else if (_swix (Filter_RegisterPostFilter, _INR(0,4), b->filter_name,
		      post_filter, b, handle, 0))
	{
	  filter_errors++;
	  _swix (Filter_DeRegisterPreFilter, _INR(0,3), b->filter_name,
		 pre_filter, b, handle);
	}
      else
	{
	  filters_for = handle;
	  b->filter_handle = handle;
	  filter_moves++;
	}
    }
}

/* The task handle now; also updates the cached one.  */
static int
current_task (void)
{
  int handle, version;

  __pthread_ticker_read_task (&handle, &version);
  if (handle != 0)
    __ul_global.taskhandle = handle;
  return handle;
}

/* Start the ticker if there's more than one thread.  */
void
__pthread_start_ticker (void)
{
  struct ul_global *gbl = &__ul_global;
  struct __pthread_callevery_block *b = block ();

  if (!gbl->pthread_system_running || gbl->pthread_num_running_threads <= 1)
    return;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  if (solo_now (NULL))		/* (P132) */
    {
      solo_hold ();
      return;
    }
  solo_held = 0;
#endif

  busy++;
  set_filters (b, current_task ());
  ticker_on (b);
  __ul_upcall6_on ();		/* (P21) */
  if (first_start_handle == -1)
    first_start_handle = filters_for;
  starts++;
  busy--;
}

/* Stop the ticker and remove the filters.  */
void
__pthread_stop_ticker (void)
{
  struct __pthread_callevery_block *b = block ();

  if (!__ul_global.pthread_system_running)
    return;

  busy++;
  __ul_upcall6_off ();		/* (P21) */
  set_filters (b, 0);
  ticker_off (b);
  busy--;
}

/* Called now and then by the context switcher (USR mode, in the
   callback): if the program has become a Wimp task, or its task handle
   has changed, since the filters were registered, move them.  Threads
   started before Wimp_Initialise (an SDL timer or audio thread, say) used
   to leave the ticker running with no filters at all.  */
static unsigned int rc_calls, rc_early;	/* for __pthread_ticker_debug */

void
__pthread_ticker_recheck (void)
{
  struct ul_global *gbl = &__ul_global;

  rc_calls++;
  if (busy || !gbl->pthread_system_running
      || gbl->pthread_num_running_threads <= 1)
    {
      rc_early++;
      return;
    }
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* (P132) The idle thread is made before MWC is on: the first switches
     after that find the ticker running for one core-0 thread.  The
     filters would start it again (post-filter), so they go too.  */
  if (solo_held || solo_now (NULL))
    {
      if (!solo_held)
	solo_hold ();
      return;
    }
#endif
  set_filters (block (), current_task ());
}

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
/* (P132) Stop the ticker and remove the filters, for UnixLib$TickerSolo.  */
static void
solo_hold (void)
{
  if (!solo_held)
    solo_stops++;
  solo_held = 1;
  __pthread_stop_ticker ();
}

/* (P132) From pthread_exit, as LEAVING (a core-0 thread) ends while
   threads on other cores run: the ticker stops if one core-0 thread is
   left.  */
void
__pthread_ticker_solo_check (pthread_t leaving)
{
  if (!busy && __ul_global.pthread_system_running && solo_now (leaving))
    solo_hold ();
}

/* (P132) For tests: ticker calls so far, whether the ticker runs, and
   whether UnixLib$TickerSolo is holding it off.  */
unsigned int
__pthread_ticker_state (int *running, int *held)
{
  struct __pthread_callevery_block *b = block ();
  *running = b != NULL && b->ticker_started;
  *held = solo_held;
  return b != NULL ? b->ticks : 0;
}
#endif

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
/* (P161, for tests) Callbacks the handler was entered for, those it
   returned from at once (the pc wasn't the program's), those the
   switcher skipped (a critical region), the last pc of the second kind,
   and for the last skipped one the semaphore, the callback semaphore and
   the pc (signal/_signal.s, pthread/_context.s).  */
unsigned int __ul_cb_stats[8];
static unsigned int hold_callbacks;	/* (P161) switches made at a release */

/* (P161) For tests (mwcruntest tickersolo, cbgap): the ticker's counters
   and state, 22 words: ticks, foreign ticks, pre-filter calls,
   post-filter calls, post-filter switches, polling, pending, the work
   semaphore, the callback semaphore, ticker started, context switches,
   rechecks, rechecks that returned early, (bit 0) solo held and (bits
   8-31) the task the filters are for, __ul_cb_stats[0-6], and the
   switches made at a release of the hold.  */
void
__pthread_ticker_debug (unsigned int *v)
{
  extern unsigned int __pthread_switches;
  const struct __pthread_callevery_block *b = block ();
  for (int i = 0; i < 22; i++)
    v[i] = 0;
  if (b != NULL)
    {
      v[0] = b->ticks;
      v[1] = b->foreign_ticks;
      v[2] = b->pre_calls;
      v[3] = b->post_calls;
      v[4] = b->post_switches;
      v[5] = b->polling;
      v[6] = b->pending;
      v[7] = (unsigned int) b->pthread_worksemaphore;
      v[8] = (unsigned int) b->pthread_callback_semaphore;
      v[9] = b->ticker_started;
    }
  v[10] = __pthread_switches;
  v[11] = rc_calls;
  v[12] = rc_early;
  v[13] = (unsigned int) solo_held | ((unsigned int) filters_for << 8);
  for (int i = 0; i < 7; i++)
    v[14 + i] = __ul_cb_stats[i];
  v[21] = hold_callbacks;
}
#endif

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
/* 2026 (P161): the ticker skips a tick's callback while the hold is taken
   (the switcher's semaphore, which most of UnixLib takes briefly), and
   nothing asked for it again: a core-0 thread that spends most of its
   time in held code (clock_gettime's HAL path, malloc, stdio) was
   switched out only by the ticks that happened to land outside, so the
   other core-0 threads could wait a second for a turn (found from
   TickerSolo's test on the Pi, 21 Dec: 20-40 callbacks for 200 ticks).

   The ticks counter as the last switch, or release, saw it.  When the
   outermost hold is let go of (_ints.s, mwcrun.c) in user mode on core
   0 and the counter has moved, a tick came meanwhile (or one whose
   callback was otherwise not taken): switch now, as the tick would have
   (pthread_yield, as __pthread_unprotect_unsafe does for a callback
   missed while held).  At worst that is one early switch a tick.  Not
   OS_SetCallBack: on the ARMX6 the callback it asks for came at a later
   SWI's return, often inside the next hold, and was skipped again.  */
unsigned int __ul_hold_ticks;

void
__ul_hold_released (void)
{
  struct __pthread_callevery_block *b = block ();
  if (b == NULL)
    return;
  unsigned int t = b->ticks;
  if (t == __ul_hold_ticks)
    return;
  if (!__ul_global.pthread_system_running || !b->ticker_started)
    {
      __ul_hold_ticks = t;	/* no more ticks: don't ask at every release */
      return;
    }
  if (b->polling || b->pthread_callback_semaphore
      || b->pthread_worksemaphore || busy
      /* (P168) On the signal handler stack, which the switcher uses.  */
      || __ul_global.executing_signalhandler)
    return;
  /* User mode with IRQs on: not from a SWI handler, a callback or the
     signal set-up, which take the hold in SVC mode.  */
  unsigned int cpsr;
  __asm__ volatile ("mrs %0, cpsr" : "=r" (cpsr));
  if ((cpsr & 0x9F) != 0x10)
    return;
  /* (P170) Only now: a refused release leaves the tick to the next one, or
     to __signal_resume.  */
  __ul_hold_ticks = t;
  hold_callbacks++;
  pthread_yield ();
}

/* The same, from the C slow paths (mwcrun.c), on core 0.  */
void
__ul_hold_released_check (void)
{
  const struct __pthread_callevery_block *b = block ();
  if (b != NULL && b->ticks != __ul_hold_ticks)
    __ul_hold_released ();
}
#endif

/* Called by __pthread_prog_fini once the ticker is stopped and the filters
   removed, before the RMA block is freed: let the module go.  */
void
__pthread_ticker_fini (void)
{
  /* Not in a fork()/vfork() child: the attachment is the parent's.  */
  if (module_ws != NULL && __pthread_ticker_owner ())
    {
      __pthread_ticker_call (module_ws, detach_routine);
      module_ws = NULL;
    }
}

/* Append one line to the file named by UnixLib$TickerStats.  Called by
   __pthread_prog_fini, before the RMA block is freed.  Uses the file
   SWIs, not stdio: this runs very late in exit.  */
void
__pthread_ticker_write_stats (void)
{
  const struct __pthread_callevery_block *b
    = __ul_global.pthread_callevery_rma;
  /* 2026 (P26): not getenv (): it mallocs (even when the variable is
     unset), and this runs from the exit after the heap is freed
     (__dynamic_area_exit): Strada's close faulted in malloc_unlocked,
     then sat in SVC with its filters still pointing at its code.  */
  static char file[256];
  static char line[400];
  int flen = 0;
  char prog[48];
  const char *cmd = NULL;
  int handle = 0, version = 0, fh = 0, ext = 0, created = 0, n, i;

  if (b == NULL || !__pthread_ticker_owner ())
    return;
  if (_swix (OS_ReadVarVal, _INR(0,4) | _OUT(2), "UnixLib$TickerStats",
	     file, sizeof (file) - 1, 0, 3, &flen) != NULL
      || flen <= 0 || flen >= (int) sizeof (file))
    return;
  file[flen] = '\0';

  /* The program name: the leaf of the first word of the command line
     (the whole path was cut short: "...!Warzone2100.warzone210").  */
  prog[0] = '\0';
  if (!_swix (OS_GetEnv, _OUT(0), &cmd) && cmd != NULL)
    {
      const char *leaf = cmd;

      for (i = 0; cmd[i] > ' '; i++)
	if (cmd[i] == '.' || cmd[i] == ':')
	  leaf = cmd + i + 1;
      for (i = 0; i < (int) sizeof (prog) - 1 && leaf[i] > ' '; i++)
	prog[i] = leaf[i];
      prog[i] = '\0';
    }

  __pthread_ticker_read_task (&handle, &version);
  n = snprintf (line, sizeof (line),
		"%s ticks=%u foreign=%u last_foreign=%p/%p pre=%u post=%u"
		" filters_for=%#x startup=%#x/%d cached=%#x now=%#x/%d"
		" first_start=%#x starts=%u filter_moves=%u filter_errors=%u"
		" post_switches=%u via=%s\n",
		prog, b->ticks, b->foreign_ticks, b->foreign_handler,
		b->foreign_r12, b->pre_calls, b->post_calls,
		b->filter_handle, startup_handle, startup_version,
		__ul_global.taskhandle, handle, version,
		first_start_handle == -1 ? 0 : first_start_handle, starts,
		filter_moves, filter_errors, b->post_switches,
		(b->flags & 1) ? "module" : "RMA");
  if (n <= 0)
    return;
  if (n >= (int) sizeof (line))
    n = sizeof (line) - 1;

  /* Open for update (no path, error if absent), else create.  */
  if (_swix (OS_Find, _INR(0,1) | _OUT(0), 0xC7, file, &fh) || fh == 0)
    {
      if (_swix (OS_Find, _INR(0,1) | _OUT(0), 0x83, file, &fh) || fh == 0)
	return;
      created = 1;
    }
  if (!_swix (OS_Args, _INR(0,1) | _OUT(2), 2, fh, &ext))
    _swix (OS_Args, _INR(0,2), 1, fh, ext);
  _swix (OS_GBPB, _INR(0,3), 2, fh, line, n);
  _swix (OS_Find, _INR(0,1), 0, fh);
  if (created)
    _swix (OS_File, _INR(0,2), 18, file, 0xFFF);	/* Text */
}
