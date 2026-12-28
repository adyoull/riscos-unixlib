/* 2026 (P21): OS_UpCall 6 for GPU waits: let another thread run while
   one waits for the GPU.  Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   V3DRender 0.52 (with *V3DRender sleep on) makes OS_UpCall 6, r1 = a
   poll word in its RMA, when a GPU wait would block.  This handler,
   claimed on UpCallV while the thread ticker runs, claims it (r0 = 0)
   when another of this program's core-0 threads could run.  V3DRender
   then ends the wait with EINTR and libdrm asks again.  As the SWI
   returns, the callback runs the switcher, which leaves this thread out
   until the word is non-zero (set by V3DRender when a job finishes, the
   wait's deadline passes or the file closes) or UPCALL_LIMIT_CS passes.
   Agreed with V3DRender (MESA/handoffs/2026-12-01-v3drender-unixlib-
   upcall-sleep-shape-agreed.md).

   The handler itself (_upcall6.s) is copied into RMA, because UpCallV is
   called whichever task is paged in; it calls __ul_upcall6_wait only when
   this program is.  Not claimed (one thread, nothing else to run, a
   critical section, a SWI forwarded from another core, or
   UnixLib$UpCall6 = 0): V3DRender waits as before.  */

#define __UL_RAW_RUNNING_THREAD 1

#include <stddef.h>
#include <string.h>
#include <swis.h>
#include <time.h>
#include <pthread.h>

#include <internal/os.h>
#include <internal/unix.h>
#include <internal/mwc.h>

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__) && !defined(PIC)

/* A safety net: the word should come first.  2 cs, not 5 (P23): a wake
   can still be lost when another wait on the same file clears the word
   without an UpCall (its work was already done).  */
#define UPCALL_LIMIT_CS 2

#ifndef OS_SynchroniseCodeAreas
#define OS_SynchroniseCodeAreas 0x6E
#endif
#define UpCallV 0x1D
#define UP6_SUL_ADDR 0
#define UP6_SUL_R12  1
#define UP6_FN       2
#define UP6_FN_WORD  3
#define UP6_CALLS    4
#define UP6_CLAIMS   5
#define UP6_CODE     6		/* (words) */

extern const unsigned int __ul_upcall6_stub[], __ul_upcall6_stub_end[];

static unsigned int *up6;	/* the RMA copy, while claimed */
static int up6_env = -1;	/* UnixLib$UpCall6: 0 turns it off */
static unsigned int up6_calls, up6_claims;	/* from copies freed */

/* Called by the RMA handler: SVC mode, IRQs on, this program paged in,
   inside the SWI that made the UpCall.  1: claim (another thread runs).  */
int
__ul_upcall6_wait (volatile unsigned int *word)
{
  struct ul_global *g = &__ul_global;
  struct __pthread_callevery_block *b = g->pthread_callevery_rma;
  pthread_t self = __pthread_running_thread;

  /* 2026 (P29): first, a SWI forwarded from another core.  MWC serves it
     in a transient callback on core 0, which can run whenever core 0
     returns to user mode, including in the middle of UnixLib's own
     user-mode thread code (pthread_yield, a condition wait), where the
     thread list and __pthread_running_thread may be half changed.  Such
     a wait isn't a core-0 thread's to give up, and nothing here should be
     touched for it: not even the P23 loop below (Multicore's suggestion,
     after 0 A.D.'s crash at V3DM$GLQueue 64, 3 Dec).  */
  if (__ul_mwc_forwarding () || (self != NULL && __ul_mwc_is_idle (self)))
    return 0;

  /* P23: V3DRender clears a file's poll word at the start of each wait,
     and threads using one file share it.  So a new UpCall on WORD means
     it was just cleared, perhaps after a job set it for a thread already
     left out on it: let those run again, to look at their fences (found
     by Strada: its compositor's waits lasted until the safety net, about
     50 ms, while Skia's tile painter waited on the same file).  */
  /* (Not while switching is held off: during an exit (P24) the thread
     list may already be freed with the heap.)  */
  if (g->pthread_system_running && b != NULL && !b->pthread_worksemaphore)
    for (pthread_t t = __pthread_thread_list; t; t = t->next)
      if (t != self && t->upcall_word == word)
	t->upcall_word = NULL;

  if (!g->pthread_system_running || g->pthread_num_running_threads <= 1
      || b == NULL || b->pthread_worksemaphore || b->pthread_callback_semaphore
      || self == NULL || self->state != STATE_RUNNING || self->suspended
      || ((unsigned int) word & 3) != 0 || *word != 0)
    return 0;
  self->upcall_word = NULL;
  /* Only worth it if another thread here can run now.  */
  int other = 0;
  for (pthread_t t = __pthread_thread_list; t && !other; t = t->next)
    if (t != self && t->state == STATE_RUNNING && !t->suspended
	&& t->upcall_word == NULL && !__ul_mwc_is_idle (t))
      other = 1;
  if (!other)
    return 0;
  unsigned int now;
  if (_swix (OS_ReadMonotonicTime, _OUT(0), &now) != NULL)
    return 0;
  self->upcall_until = (clock_t) (now + UPCALL_LIMIT_CS);
  self->upcall_word = word;
  return 1;
}

/* The switcher (USR mode, in the callback): whether THREAD is still to be
   left out for a GPU wait.  Clears the wait once it's over.  */
int
__ul_upcall6_waiting (pthread_t thread)
{
  volatile unsigned int *w = thread->upcall_word;
  if (w == NULL)
    return 0;
  if (*w == 0
      && (int) ((unsigned long) __ul_clock_os ()
		- (unsigned long) thread->upcall_until) < 0)
    return 1;
  thread->upcall_word = NULL;
  return 0;
}

/* Claim UpCallV (with the ticker, while there's more than one thread).  */
void
__ul_upcall6_on (void)
{
  if (up6 != NULL)
    return;
  if (up6_env < 0)
    {
      char buf[4];
      int len = 0;
      up6_env = 1;
      if (_swix (OS_ReadVarVal, _INR(0,4) | _OUT(2), "UnixLib$UpCall6", buf,
		 sizeof (buf) - 1, 0, 3, &len) == NULL
	  && len == 1 && buf[0] == '0')
	up6_env = 0;
    }
  if (!up6_env)
    return;
  /* 2026 (P127, from Multicore, 16 Dec): not on RISC OS for Linux (its
     HAL's PSR operations are in use, __ul_global.pvops): the handler's
     MRS and MSR can't run there (an OS_UpCall 6 gave "Illegal
     Instruction" in SVC mode, in the RMA copy), and it has no V3DRender
     to make these UpCalls anyway.  */
  if (__ul_global.pvops != NULL)
    return;

  size_t size = (const char *) __ul_upcall6_stub_end
		- (const char *) __ul_upcall6_stub;
  unsigned int *blk;
  if (_swix (OS_Module, _IN(0) | _IN(3) | _OUT(2), 6, size, &blk) != NULL)
    return;
  memcpy (blk, __ul_upcall6_stub, size);
  blk[UP6_SUL_ADDR] = (unsigned int) __ul_global.upcall_handler_addr;
  blk[UP6_SUL_R12] = (unsigned int) __ul_global.upcall_handler_r12;
  blk[UP6_FN] = (unsigned int) __ul_upcall6_wait;
  blk[UP6_FN_WORD] = *(const unsigned int *) __ul_upcall6_wait;
  blk[UP6_CALLS] = 0;
  blk[UP6_CLAIMS] = 0;
  _swix (OS_SynchroniseCodeAreas, _INR(0,2), 1, blk,
	 (char *) blk + size - 1);
  if (_swix (OS_Claim, _INR(0,2), UpCallV, blk + UP6_CODE, blk) != NULL)
    {
      _swix (OS_Module, _IN(0) | _IN(2), 7, blk);
      return;
    }
  up6 = blk;
}

/* Release it (the ticker stops: exit, exec, vfork, one thread left).  */
void
__ul_upcall6_off (void)
{
  unsigned int *blk = up6;
  if (blk == NULL)
    return;
  _swix (OS_Release, _INR(0,2), UpCallV, blk + UP6_CODE, blk);
  up6 = NULL;
  up6_calls += blk[UP6_CALLS];
  up6_claims += blk[UP6_CLAIMS];
  _swix (OS_Module, _IN(0) | _IN(2), 7, blk);
}

/* For tests: reason-6 UpCalls seen for this program, and claimed.  */
void
__ul_upcall6_counts (unsigned int *calls, unsigned int *claims)
{
  unsigned int *blk = up6;
  *calls = up6_calls + (blk ? blk[UP6_CALLS] : 0);
  *claims = up6_claims + (blk ? blk[UP6_CLAIMS] : 0);
}

#else

int __ul_upcall6_waiting (pthread_t thread) { (void) thread; return 0; }
void __ul_upcall6_on (void) { }
void __ul_upcall6_off (void) { }
void __ul_upcall6_counts (unsigned int *calls, unsigned int *claims)
{
  *calls = *claims = 0;
}

#endif
