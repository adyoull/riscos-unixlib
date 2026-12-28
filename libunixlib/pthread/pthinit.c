/* Pthread initialisation.
   Written by Martin Piper and Alex Waugh.
   Copyright (c) 2002-2008, 2010, 2015, 2019 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

/* 2026 (P17): this file sets __pthread_running_thread.  */
#define __UL_RAW_RUNNING_THREAD 1

#include <stdlib.h>
#include <pthread.h>
#include <malloc.h>
#include <swis.h>
#include <string.h>

#include <internal/swiparams.h>
#include <internal/os.h>
#include <internal/unix.h>

static struct __pthread_thread mainthread;
#if !defined(__SOFTFP__) && defined(__VFP_FP__)
/* 2026 (Z2, from riscos-unixlib-web W18): the main thread's VFP context
   (on its stack, not in the heap), kept here so that it can be found after the heap has gone.  */
static int main_vfpcontext;
#endif

/* 2026 (Z2, from riscos-unixlib-web W18): before the heap's dynamic area
   is removed (exit, exec).  Other threads' contexts are in the heap; VFPSupport may save into a
   context's memory at any time while it's active (the PRMs: a context
   must be inactive before its memory is reused).  Not "no context" (0):
   the C code that still runs after this is built for VFP and may use it.
   sul_exit switches it off at the very end.  */
/* 2026 (P17): the main thread's context, and a note that the scheduler
   has destroyed it (the main thread called pthread_exit and was cleaned
   up).  */
static int main_vfp_gone;

int
__pthread_main_vfpcontext (void)
{
#if !defined(__SOFTFP__) && defined(__VFP_FP__)
  return main_vfpcontext;
#else
  return 0;
#endif
}

int
__pthread_is_main_thread (pthread_t thread)
{
  return thread == &mainthread;
}

void
__pthread_main_vfp_gone (void)
{
  main_vfp_gone = 1;
}

void
__pthread_vfp_main_context (void)
{
#if !defined(__SOFTFP__) && defined(__VFP_FP__)
  /* 2026 (P17): if the main thread has gone, a new context outside the
     heap instead (static: application space, which lasts until the end).  */
  static double exit_ctx[160];
  if (main_vfp_gone)
    {
      int size, ctx;
      if (_swix (VFPSupport_CheckContext, _INR (0, 1) | _OUT (0), 0x3,
		 __ul_global.vfp_regcount, &size) == NULL
	  && size <= (int) sizeof (exit_ctx)
	  && _swix (VFPSupport_CreateContext, _INR (0, 3) | _OUT (0), 0x3,
		    __ul_global.vfp_regcount, exit_ctx, 0, &ctx) == NULL)
	_swix (VFPSupport_ChangeContext, _INR (0, 1), ctx, 0);
      return;
    }
  if (main_vfpcontext != 0)
    _swix (VFPSupport_ChangeContext, _INR (0, 1), main_vfpcontext, 0);
#endif
}

/* 2026: the RMA block's layout is also in incl-local/internal/asm_dec.s
   (PTHREAD_CALLEVERY_RMA_*); the ticker code copy must be where the
   assembler expects it.  */
#define OFFSET(f) __builtin_offsetof (struct __pthread_callevery_block, f)
_Static_assert (OFFSET (ticks) == 120, "ticks: keep in step with asm_dec.s");
_Static_assert (OFFSET (flags) == 148, "flags: keep in step with asm_dec.s");
_Static_assert (OFFSET (polling) == 152, "polling: keep in step with asm_dec.s");
_Static_assert (OFFSET (post_switches) == 160,
		"post_switches: keep in step with asm_dec.s");
_Static_assert (OFFSET (ticker_code) == 164,
		"ticker_code: keep in step with asm_dec.s");
_Static_assert (OFFSET (guard_ready) == 640,
		"guard_ready: keep in step with asm_dec.s");
_Static_assert (OFFSET (guard_code) == 660,
		"guard_code: keep in step with asm_dec.s");
_Static_assert (sizeof (struct __pthread_callevery_block) == 800,
		"__pthread_callevery_block: keep in step with asm_dec.s");
#undef OFFSET

static const char filter_name[] = "UnixLib pthread";

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
/* 2026 (P183, from Strada): put the guard (_context.s) in the RMA block and
   make it the callback handler, in front of __h_cback.  __env_unixlib does
   the same from now on, as guard_ready is set.  */
static void
guard_callbacks (void)
{
  extern const char __ul_cback_guard[], __ul_cback_guard_end[];
  extern void __h_cback (void);
  struct __pthread_callevery_block *b = __ul_global.pthread_callevery_rma;
  char *code = (char *) b->guard_code;
  size_t len = __ul_cback_guard_end - __ul_cback_guard;

  b->guard_global = (void *) &__ul_global.pthread_callevery_rma;
  b->guard_handler = (const void *) __h_cback;
  b->guard_pvops = __ul_global.pvops;
  memcpy (code, __ul_cback_guard, len);
  _swix (OS_SynchroniseCodeAreas, _INR (0, 2), 1, code, code + len - 1);
  b->guard_ready = 1;
  _swix (OS_ChangeEnvironment, _INR (0, 3), 7, code, b, b);
}
#endif

/* The block size sys/_syslib.s claimed from the RMA (see there).  */
extern const unsigned int __pthread_callevery_block_size;

static void
__get_main_stack (struct __pthread_thread *thread)
{
#if __UNIXLIB_CHUNKED_STACK
  register unsigned int sl __asm__ ("r10");

  thread->stack = (stack_t)(sl - 536);
  thread->stack_size = PTHREAD_STACK_MIN;
#else
  void *fp = __builtin_frame_address (0);
  stack_t stack;
  unsigned stack_base;
  unsigned guard_size;

  _swix(ARMEABISupport_StackOp, _INR(0,1)|_OUT(1), ARMEABISUPPORT_STACKOP_GET_STACK, fp, &thread->stack);

  _swix(ARMEABISupport_StackOp, _INR(0,1)|_OUT(1), ARMEABISUPPORT_STACKOP_GET_BOUNDS, thread->stack, &stack_base);
  _swix(ARMEABISupport_StackOp, _INR(0,1)|_OUTR(1,2), ARMEABISUPPORT_STACKOP_GET_SIZE, thread->stack, &thread->stack_size, &guard_size);
#endif
}

/* 2026: make the running thread's VFP context active now (not lazily).
   For a program to call straight after Wimp_Poll, Wimp_PollIdle or
   Wimp_StartTask returns, before any floating point, if that code may be
   Thumb code.  The Wimp gives a task its context back when it resumes
   it, lazily: the first VFP instruction traps to VFPSupport, which makes
   the context active and restarts the instruction at lr - 4.  That is
   right for ARM code, but for Thumb code lr is the instruction + 2, so it
   restarts 2 bytes early: the halfword before is executed again (on a
   Pi 4 with RISC OS 5.31, Pi test VFPPoll's Thumb build repeated a store,
   and the Web Browser's Strada stopped with Illegal Instruction).  This
   function is ARM code, so activating the context here is safe.  It
   costs one SWI; with no threads started it uses the main context.  */
void
__pthread_vfp_reclaim (void)
{
#if !defined(__SOFTFP__) && defined(__VFP_FP__)
  pthread_t self = __pthread_running_thread;
  if (self != NULL && self->saved_context != NULL)
    {
      int context = self->saved_context->vfpcontext & ~1;
      if (context != 0)
	_swix (VFPSupport_ChangeContext, _INR (0, 1), context, 0);
    }
#endif
}

/* Called once, at program initialisation.  */
void
__pthread_prog_init (void)
{
  struct ul_global *gbl = &__ul_global;
#ifdef PTHREAD_DEBUG
  debug_printf ("-- __pthread_prog_init: Program initialisation\n");
#endif

  /* Create a node for the main program.  Calling this function with a
     valid argument means that we must setup 'saved_context' ourselves.  */
  __pthread_running_thread = __pthread_new_node (&mainthread);
  if (__pthread_running_thread == NULL)
    __unixlib_fatal ("pthreads initialisation error: out of memory");

  /* 2026 (P58): a profile, if UnixLib$Profile asks for one (context.c).  */
  __pthread_prof_init ();

  mainthread.saved_context =
    malloc_unlocked (gbl->malloc_state,
		     sizeof (struct __pthread_saved_context));
  if (mainthread.saved_context == NULL)
    __unixlib_fatal ("pthreads initialisation error: out of memory");
  mainthread.saved_context->ul_sumset = 0;	/* (P126) */
  {
    extern void __ul_ctx_check_init (void);
    __ul_ctx_check_init ();	/* (P128) before the first callback */
  }

#if !defined(__SOFTFP__) && defined(__VFP_FP__)
  /* Store the ID of the VFP context that was created earlier on */
  _swi(VFPSupport_ActiveContext, _OUT(0), &mainthread.saved_context->vfpcontext);
  main_vfpcontext = mainthread.saved_context->vfpcontext;
  /* Set the bottom bit to flag that it wasn't malloc'd */
  mainthread.saved_context->vfpcontext |= 1;
#endif

  mainthread.magic = PTHREAD_MAGIC;
  __get_main_stack (&mainthread);

  /* 2026: _syslib.s claims the RMA block with the assembler's idea of its
     size.  An incremental build once kept an old _syslib.o (assembler files
     had no dependency on asm_dec.s), the block was too small and copying
     the ticker code below overran it.  */
  if (__pthread_callevery_block_size
      != sizeof (struct __pthread_callevery_block))
    __unixlib_fatal ("UnixLib was built from mismatched objects "
		     "(pthread RMA block size); rebuild it from clean");

  strcpy (gbl->pthread_callevery_rma->filter_name, filter_name);

  /* The ticker routines run from SharedUnixLibrary or the RMA block
     (pthread/ticker.c).  */
  __pthread_ticker_init ();
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  guard_callbacks ();
#endif

  __pthread_thread_list = __pthread_running_thread;
  gbl->pthread_num_running_threads = 1;
}

/* Called once, at program finalisation.  */
void attribute_hidden
__pthread_prog_fini (void)
{
  struct ul_global *gbl = &__ul_global;
#ifdef PTHREAD_DEBUG
  debug_printf ("-- __pthread_prog_fini: Program finalisation\n");
#endif

  /* 2026: in a fork()/vfork() child (its _exit, e.g. after a failed exec),
     leave the parent's things alone.  The child used to free the parent's
     RMA block and detach it from PThreadTicker; the parent then restarted
     its ticker on the freed block (__fork_post), which now holds running
     code and counters.  The parent stopped its ticker before the child
     ran and restarts it afterwards; if the child started it, stop it.  */
  if (!__pthread_ticker_owner ())
    {
      if (gbl->pthread_system_running)
	__pthread_stop_ticker ();
      gbl->pthread_system_running = 0;
      return;
    }

  /* 2026 (P27): once.  An exit that faulted part-way calls this again
     (__exit_status), perhaps after it had already run, when the RMA block
     below is already freed.  */
  static int done;
  if (done)
    return;
  done = 1;

  /* 2026: before the ticker is stopped (UnixLib$TickerStats).  */
  __pthread_ticker_write_stats ();
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  {
    extern void __ul_lock_stats_write (void);
    __ul_lock_stats_write ();	/* (P42) */
  }
#endif

  /* pthread timers must be stopped */
  if (gbl->pthread_system_running)
    {
      __pthread_stop_ticker ();
      gbl->pthread_system_running = 0;
    }
  __pthread_ticker_fini ();

  /* Free the RMA block that was allocated in __pthread_prog_init */
  int regs[10];
  
  regs[0] = 7;
  regs[2] = (int) gbl->pthread_callevery_rma;
  __os_swi (OS_Module, regs);
}
