/* Context switching/scheduling.
   Written by Martin Piper and Alex Waugh.
   Copyright (c) 2002-2010 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

/* 2026 (P17): this file sets __pthread_running_thread.  */
#define __UL_RAW_RUNNING_THREAD 1

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <time.h>
#include <pthread.h>
#include <malloc.h>
#include <swis.h>

#include <internal/os.h>
#include <internal/unix.h>
#include <internal/swiparams.h>
#include <internal/mwc.h>

/* #define PTHREAD_DEBUG
#define PTHREAD_DEBUG_CONTEXT

#define DEBUG
#include <sys/debug.h> */

pthread_t __pthread_thread_list = NULL; /* Linked list of all threads */
/* 2026: context switches made (the ticker's recheck is every 64th; read
   by __pthread_ticker_debug for tests).  */
unsigned int __pthread_switches;
pthread_t __pthread_running_thread = NULL; /* Currently running thread */

/* De-allocates an idle node from the list.  */
static void
__pthread_cleanup_idle (pthread_t node)
{
  struct ul_global *gbl = &__ul_global;
  if (node == NULL)
    return;

  if (node->state != STATE_IDLE)
    __pthread_fatal_error ("-- __pthread_cleanup_idle: Not an idle thread!");

#ifdef PTHREAD_DEBUG
  debug_printf ("-- __pthread_cleanup_idle: Marking as STATE_UNALLOCED idle thread node %08x from linked list\n", node);
#endif
  node->state = STATE_UNALLOCED;

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P62): a core-0 thread's malloc cache goes back to the heap
     (an aux thread's goes in aux_free, pthread/mwcrun.c).  The thread has
     ended, so nothing else uses it.  */
  __ul_tcache_release_unlocked (node);
#endif

  if (node->saved_context)
    {
#if !defined(__SOFTFP__) && defined(__VFP_FP__)
      int context = node->saved_context->vfpcontext;
      /* Paranoia - just in case the context is active */
      _swix(VFPSupport_DestroyContext, _INR(0, 1), context & ~1, 0);
      /* 2026 (P17): the main thread's (it called pthread_exit): exit,
	 from the thread that ends the program, mustn't switch back to it
	 (it used to, and failed over and over: found with MWC, where the
	 idle thread ends such a program).  */
      if ((context & ~1) == __pthread_main_vfpcontext ())
	__pthread_main_vfp_gone ();
      /* Free the memory if it wasn't stack allocated */
      if (!(context & 1))
        free_unlocked (gbl->malloc_state, (void *)context);
#endif
      free_unlocked (gbl->malloc_state, node->saved_context);
      node->saved_context = NULL;
    }

  if (node->stack)
    {
#if __UNIXLIB_CHUNKED_STACK
      __free_stack_chain (node->stack);
#else
      /* 2026 (P119): not the main thread's stack (its node has the main
	 stack's handle, pthinit.c __get_main_stack): SharedUnixLibrary
	 frees that one at the program's exit (PROC_STACK).  A program
	 whose main thread called pthread_exit had it freed here first, and
	 the exit freed it again: an abort in ARMEABISupport at the end
	 (mwcruntest exitmain without MWC, 12 Dec).  It stays until the
	 exit, as the main stack always did.  */
      struct __sul_process *sp = gbl->sulproc;
      if (sp == NULL || (void *) node->stack != sp->stack_handle)
	_swix(ARMEABISupport_StackOp, _INR(0,1), ARMEABISUPPORT_STACKOP_FREE, node->stack);
#endif
      node->stack = NULL;
    }
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P16): a thread for another core's mmap stack (only a SWI, so
     safe here in the scheduler).  */
  __ul_mwc_free_stack (node);
#endif

  /* Free the node if it is detached.  If it is not detached, then we
     cannot do anything until another thread joins with it.  */
  if (node->detachstate == PTHREAD_CREATE_DETACHED)
    {
      node->magic = 0; /* Invalidate magic number */
      free_unlocked (gbl->malloc_state, node);
    }
#ifdef PTHREAD_DEBUG
  debug_printf ("-- __pthread_cleanup_idle: complete\n");
#endif
}

/* 2026 (P58, from riscos-unixlib-web W27, W40, W43): a sampling profile,
   for finding where a program's time goes on a real machine.  Off unless the system variable
   UnixLib$Profile is set when the program starts; its value is the
   start of a file name, and "<value><pid>" is written when the program
   ends, however it ends (W43; here from __exit_status, unix/unix.c,
   while the heap is still there).  Only threads on core 0 are sampled
   (MWC's aux threads aren't switched by the ticker), and a program
   with one thread has no switches to sample.

   Each time the thread ticker's callback switches threads (every
   centisecond or so that the program is running in user mode with more
   than one thread), the interrupted thread's pc and lr are counted, with
   the time since the last sample as the weight.  A callback waits for
   the program to come back to user mode, so the whole of a long SWI (a
   file, a name lookup, Wimp_Poll and every other task's turn) lands on
   the one sample after it, whose pc is the return from that SWI.

   The file: "ref <address of __pthread_context_switch>" (to place the
   program: a split image's code is where its dynamic area is), the total,
   then "pc lr centiseconds samples up1 up2 up3" lines in no order (up:
   likely return addresses found on the stack, nearest first).  */
void __pthread_context_switch (void);
struct prof_entry { unsigned pc, lr, up[3], weight, count; };
#define PROF_SIZE 16384			/* a power of two */
static struct prof_entry *prof_table;
static unsigned prof_last, prof_dropped, prof_total;

/* 2026 (W40): ticks the callback can't switch at, because the interrupted
   pc is outside the program (JIT code in an mmap area, shared library
   code, ROM code in user mode): signal/_signal.s (return_quickly) puts the
   pc here when "enabled" is set, and prof_sample takes them in at the next
   switch, one tick each.  Before, their time landed on that next sample.  */
struct __pthread_prof_ring
{
  volatile unsigned enabled, head;
  volatile unsigned pc[256];
};
struct __pthread_prof_ring __pthread_prof_ring;
static unsigned prof_ring_tail;
static char prof_name[200];

void
__pthread_prof_write (void)
{
  struct prof_entry *t = prof_table;
  /* (Not in a forked child: the table is its parent's.)  */
  if (t == NULL || __dynamic_area_refcount > 1)
    return;
  prof_table = NULL;			/* no more samples */
  __pthread_prof_ring.enabled = 0;
  FILE *f = fopen (prof_name, "w");
  if (f == NULL)
    {
      /* 2027 (P201, from Strada): another name, then (a file of this one is
	 there and can't be written, perhaps from an earlier program with this
	 pid).  If that fails too, say so, if stderr is still there (not after
	 exit's stdio clean-up), and keep the profile for another call, unless
	 this is the exit.  It was dropped with nothing said, and a second
	 call did nothing.  */
      const int err = errno;
      const size_t len = strlen (prof_name);
      strcpy (prof_name + len, "-2");
      f = fopen (prof_name, "w");
      if (f == NULL)
	{
	  prof_name[len] = '\0';
	  if (stderr != NULL)
	    fprintf (stderr, "UnixLib$Profile: can't write \"%s\": %s"
		     " (errno %d)\n", prof_name, strerror (err), err);
	  if (!__ul_exit_begun)
	    {
	      prof_table = t;
	      __pthread_prof_ring.enabled = 1;
	    }
	  errno = err;
	  return;
	}
    }
  fprintf (f, "ref %08x\ntotal %u dropped %u\n",
	   (unsigned) &__pthread_context_switch, prof_total, prof_dropped);
  for (int i = 0; i < PROF_SIZE; i++)
    if (t[i].count)
      fprintf (f, "%08x %08x %u %u %08x %08x %08x\n", t[i].pc, t[i].lr,
	       t[i].weight, t[i].count, t[i].up[0], t[i].up[1], t[i].up[2]);
  fclose (f);
}

void
__pthread_prof_init (void)
{
  /* W43: from RISC OS itself: this runs before UnixLib has made the
     program's environment (unix.c), when getenv finds nothing, so no
     profile was ever started.  */
  char buf[sizeof (prof_name) - 16];
  const char *name = __getenv_from_os ("UnixLib$Profile", buf, sizeof (buf), NULL);
  if (name == NULL || name[0] == '\0' || strlen (name) >= sizeof (buf) - 1)
    return;
  struct prof_entry *t = calloc (PROF_SIZE, sizeof (struct prof_entry));
  if (t == NULL)
    return;
  sprintf (prof_name, "%s%d", name, (int) getpid ());
  _swix (OS_ReadMonotonicTime, _OUT(0), &prof_last);
  prof_table = t;
  prof_ring_tail = __pthread_prof_ring.head;
  __pthread_prof_ring.enabled = 1;
  /* W43: written however the program ends (__pthread_prof_write, from
     __exit_status): WebKit's processes leave by _exit, which doesn't run
     atexit's functions.  */
}

static void
prof_add (struct prof_entry *t, unsigned pc, unsigned lr,
	  const unsigned up[3], unsigned weight)
{
  unsigned h = (pc * 2654435761u) ^ (lr * 40503u) ^ (up[0] * 2246822519u)
	       ^ (up[1] * 3266489917u) ^ (up[2] * 668265263u);
  for (int probe = 0; probe < 32; probe++)
    {
      struct prof_entry *e = &t[(h + probe) & (PROF_SIZE - 1)];
      if (e->count == 0
	  || (e->pc == pc && e->lr == lr && e->up[0] == up[0]
	      && e->up[1] == up[1] && e->up[2] == up[2]))
	{
	  e->pc = pc;
	  e->lr = lr;
	  e->up[0] = up[0];
	  e->up[1] = up[1];
	  e->up[2] = up[2];
	  e->weight += weight;
	  e->count++;
	  return;
	}
    }
  prof_dropped += weight;
}

/* T: prof_table, read once by the caller (P201: a thread on another core may
   set it to NULL meanwhile, to write the file).  */
static void
prof_sample (struct prof_entry *t, const struct __pthread_saved_context *context)
{
  unsigned now, pc = (unsigned) context->r[15] & ~1u,
	   lr = (unsigned) context->r[14] & ~1u;
  if (_swix (OS_ReadMonotonicTime, _OUT(0), &now))
    return;
  /* The ticks noted outside the program since the last switch.  */
  static const unsigned none[3] = { 0, 0, 0 };
  unsigned head = __pthread_prof_ring.head, outside = head - prof_ring_tail;
  if (outside > 256)
    {
      prof_dropped += outside - 256;
      prof_ring_tail = head - 256;
      outside = 256;
    }
  for (; prof_ring_tail != head; prof_ring_tail++)
    prof_add (t, __pthread_prof_ring.pc[prof_ring_tail & 255] & ~1u, 0, none, 1);
  unsigned weight = now - prof_last;
  prof_last = now;
  prof_total += outside;
  weight = weight > outside ? weight - outside : 1;
  prof_total += weight;
  /* Who called: the first three words on the thread's stack that could
     be return addresses into the program (within 128 MB of this
     function; lr is often not one, in a leaf or inside _swix).  Only to
     the end of the stack pointer's page, which is certainly there.  */
  unsigned up[3] = { 0, 0, 0 };
  {
    const unsigned *sp = (const unsigned *) ((unsigned) context->r[13] & ~3u);
    const unsigned *end = (const unsigned *) (((unsigned) sp + 4096) & ~4095u);
    unsigned here = (unsigned) &__pthread_context_switch;
    int found = 0;
    if (end - sp > 96)
      end = sp + 96;
    for (; sp < end && found < 3; sp++)
      {
	unsigned v = *sp & ~1u;
	if (v - (here - 0x8000000u) < 0x10000000u && v != pc && v != lr
	    && (found == 0 || v != up[found - 1]))
	  up[found++] = v;
      }
  }
  prof_add (t, pc, lr, up, weight);
}

/* Round robin scheduler.
   Occurs under a callback from the call_every interrupt.  */

/* 2026 (P126, for riscos-mesa, Multicore and 0AD: 0 A.D.'s M5b, core 0's
   r2 took r10's value while its task pool ran on other cores): with
   UnixLib$CtxCheck set (not 0), a thread's saved registers are summed
   and copied when it is switched out, and checked before it is switched
   back in.  A difference means its saved context was written while it
   wasn't running (no UnixLib path does that).  Then the changes go to
   <Wimp$ScrapDir>.ULCtxCheck (written with SWIs here: no stdio, no heap)
   and the thread is sent to ctx_check_stop, which says so on stderr and
   aborts.  Nothing is printed on the screen.  */
static int ctx_check = -1;

/* (P128) Shared with _signal.s and _context.s: [0] the check is on (set
   at start-up, __ul_ctx_check_init), [1] the callback block's copy is
   valid, [2] what found a difference (1 the callback block, 2 the
   restore), [3] which word, [4] its value then, [5] its value now,
   [6] the block or save area, [7..23] the copy of the callback block
   taken as __h_cback was entered.  */
unsigned int __ul_ctx_dbg[24];

void
__ul_ctx_check_init (void)
{
  char v[4];
  int len = 0;
  ctx_check = _swix (OS_ReadVarVal, _INR (0, 4) | _OUT (2),
		     "UnixLib$CtxCheck", v, sizeof (v) - 1, 0, 3, &len)
	      == NULL && len >= 1 && v[0] != '0';
  __ul_ctx_dbg[0] = ctx_check;
}

#if defined(__ARM_EABI__) && !defined(__SOFTFP__) && defined(__VFP_FP__)
/* _context.s compares the save area with ul_copy at this offset.  */
_Static_assert (__builtin_offsetof (struct __pthread_saved_context, ul_copy)
		== 80, "ul_copy offset (CTX_UL_COPY in _context.s)");
#endif

static unsigned int
ctx_sum (const struct __pthread_saved_context *c)
{
  unsigned int s = 0x5A17C0DEu;
  for (int i = 0; i < 16; i++)
    s = ((s << 5) | (s >> 27)) ^ (unsigned int) c->r[i];
  return ((s << 5) | (s >> 27)) ^ (unsigned int) c->spsr;
}

static void
ctx_store (struct __pthread_saved_context *c)
{
  for (int i = 0; i < 16; i++)
    c->ul_copy[i] = c->r[i];
  c->ul_copy[16] = c->spsr;
  c->ul_sum = ctx_sum (c);
  c->ul_sumset = 1;
}

static char ctx_report[1024];
static int ctx_len;

static void
ctx_put (const char *s)
{
  while (*s && ctx_len < (int) sizeof (ctx_report) - 1)
    ctx_report[ctx_len++] = *s++;
}

static void
ctx_hex (unsigned int v)
{
  char h[10];
  h[0] = '&';
  for (int i = 0; i < 8; i++)
    h[1 + i] = "0123456789ABCDEF"[(v >> (28 - 4 * i)) & 15];
  h[9] = '\0';
  ctx_put (h);
}

static void
ctx_dec (unsigned int v)
{
  char d[12];
  int n = 0;
  do
    d[n++] = (char) ('0' + v % 10);
  while ((v /= 10) != 0 && n < 11);
  while (n > 0)
    {
      char c[2] = { d[--n], '\0' };
      ctx_put (c);
    }
}

void __attribute__ ((noreturn, target ("arm"))) __ul_ctx_check_stop (void);

static void
ctx_mismatch (pthread_t t)
{
  struct __pthread_saved_context *c = t->saved_context;
  static const char *const names[17] = {
    "r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10",
    "r11", "r12", "sp", "lr", "pc", "cpsr" };
  ctx_len = 0;
  ctx_put ("UnixLib (UnixLib$CtxCheck): the saved registers of thread ");
  ctx_hex ((unsigned int) t);
  ctx_put (" changed while it was switched out.\n");
  for (int i = 0; i < 17; i++)
    {
      unsigned int was = (unsigned int) c->ul_copy[i];
      unsigned int now = (unsigned int) (i < 16 ? c->r[i] : c->spsr);
      if (was == now)
	continue;
      ctx_put ("  ");
      ctx_put (names[i]);
      ctx_put (" (word ");
      ctx_dec ((unsigned int) i);
      ctx_put (" at ");
      ctx_hex ((unsigned int) (i < 16 ? (void *) &c->r[i] : (void *) &c->spsr));
      ctx_put ("): saved ");
      ctx_hex (was);
      ctx_put (", now ");
      ctx_hex (now);
      for (int j = 0; j < 17; j++)
	if (j != i && (unsigned int) c->ul_copy[j] == now)
	  {
	    ctx_put (" (the saved ");
	    ctx_put (names[j]);
	    ctx_put ("'s value)");
	    break;
	  }
      ctx_put ("\n");
    }
  ctx_put ("  saved r0-r15, cpsr:");
  for (int i = 0; i < 17; i++)
    {
      ctx_put (" ");
      ctx_hex ((unsigned int) c->ul_copy[i]);
    }
  ctx_put ("\n");
  unsigned int fh = 0;
  if (_swix (OS_Find, _INR (0, 1) | _OUT (0), 0x83,
	     "<Wimp$ScrapDir>.ULCtxCheck", &fh) == NULL && fh != 0)
    {
      (void) _swix (OS_GBPB, _INR (0, 3), 2, fh, ctx_report, ctx_len);
      (void) _swix (OS_Find, _INR (0, 1), 0, fh);
    }
  /* Don't run on with registers that can't be trusted: the thread goes
     to __ul_ctx_check_stop, in ARM state, on its own stack.  */
  c->r[15] = (int) __ul_ctx_check_stop;
  c->spsr &= ~0x20;
}

void __attribute__ ((target ("arm")))
__ul_ctx_check_stop (void)
{
  /* (P128) Found by the assembler checks: the report is made here.  */
  if (__ul_ctx_dbg[2] != 0)
    {
      static const char *const names[17] = {
	"r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10",
	"r11", "r12", "sp", "lr", "pc", "cpsr" };
      unsigned int i = __ul_ctx_dbg[3];
      ctx_len = 0;
      ctx_put ("UnixLib (UnixLib$CtxCheck): ");
      ctx_put (__ul_ctx_dbg[2] == 1
	       ? "the callback register block changed between the kernel"
		 " writing it and UnixLib using it"
	       : __ul_ctx_dbg[2] == 3
	       ? "the callback register block was copied into the thread's"
		 " save area wrongly"
	       : __ul_ctx_dbg[2] == 4
	       ? "a thread was switched out with a PSR no program has"
	       : "a thread's save area changed between the switch and the"
		 " restore");
      ctx_put (" (at ");
      ctx_hex (__ul_ctx_dbg[6]);
      ctx_put (", thread ");
      ctx_hex ((unsigned int) __pthread_running_thread);
      ctx_put (").\n  ");
      ctx_put (i < 17 ? names[i] : "?");
      ctx_put (" (word ");
      ctx_dec (i);
      ctx_put ("): was ");
      ctx_hex (__ul_ctx_dbg[4]);
      ctx_put (", now ");
      ctx_hex (__ul_ctx_dbg[5]);
      if (__ul_ctx_dbg[2] != 2)
	{
	  for (int j = 0; j < 17; j++)
	    if ((unsigned int) j != i && __ul_ctx_dbg[7 + j] == __ul_ctx_dbg[5])
	      {
		ctx_put (" (the block's ");
		ctx_put (names[j]);
		ctx_put ("'s value)");
		break;
	      }
	  ctx_put ("\n  the block as written, r0-r15, cpsr:");
	  for (int j = 0; j < 17; j++)
	    {
	      ctx_put (" ");
	      ctx_hex (__ul_ctx_dbg[7 + j]);
	    }
	}
      ctx_put ("\n");
      unsigned int fh = 0;
      if (_swix (OS_Find, _INR (0, 1) | _OUT (0), 0x83,
		 "<Wimp$ScrapDir>.ULCtxCheck", &fh) == NULL && fh != 0)
	{
	  (void) _swix (OS_GBPB, _INR (0, 3), 2, fh, ctx_report, ctx_len);
	  (void) _swix (OS_Find, _INR (0, 1), 0, fh);
	}
    }
  static const char msg[] =
    "UnixLib: a thread's registers were changed outside it"
    " (UnixLib$CtxCheck); details in <Wimp$ScrapDir>.ULCtxCheck\n";
  (void) write (2, msg, sizeof (msg) - 1);
  abort ();
}

void
__pthread_context_switch (void)
{
#ifdef PTHREAD_DEBUG_CONTEXT
  debug_printf ("-- __pthread_context_switch: __pthread_running_thread=%08x\n",
		__pthread_running_thread);
#endif

#if ! __UNIXLIB_ERRNO_THREADED
  /* For a thread-based 'errno' we don't need this.  */
  __pthread_running_thread->thread_errno = errno;
#endif

  /* 2026 (P58): the profile, if one is being made.  */
  struct prof_entry *prof = prof_table;
  if (prof != NULL && __pthread_running_thread->saved_context != NULL)
    prof_sample (prof, __pthread_running_thread->saved_context);

  /* 2026 (P126): UnixLib$CtxCheck, read once.  */
  if (ctx_check < 0)
    __ul_ctx_check_init ();
  /* 2026 (P131): _context.s found the callback block as __h_cback
     copied it ([1] = 2) and copied it into the save area: the save area
     must now hold the same 17 words.  Before P131 nothing compared the
     two (P126's sum is taken from the save area, after the copy), and
     0 A.D.'s crash, r2 taking r10's value, is a word 8 words on.  */
  if (ctx_check && __ul_ctx_dbg[1] == 2)
    {
      struct __pthread_saved_context *c = __pthread_running_thread->saved_context;
      __ul_ctx_dbg[1] = 0;
      for (unsigned int i = 0; c != NULL && i < 17; i++)
	{
	  unsigned int v = (unsigned int) (i < 16 ? c->r[i] : c->spsr);
	  if (v == __ul_ctx_dbg[7 + i])
	    continue;
	  __ul_ctx_dbg[3] = i;
	  __ul_ctx_dbg[4] = __ul_ctx_dbg[7 + i];
	  __ul_ctx_dbg[5] = v;
	  __ul_ctx_dbg[6] = (unsigned int) c;
	  __ul_ctx_dbg[2] = 3;
	  c->r[15] = (int) __ul_ctx_check_stop;
	  c->spsr &= ~0x20;
	  break;
	}
    }
  /* 2026 (P190, asked for by Multicore): what the thread will go on with
     must be a USR mode PSR with IRQs on and no J bit.  One test program
     went on in SYS mode, in Thumb state with J set (ARMX6, 26 Dec), and
     it isn't known who made that PSR: say so if it came like that.  */
  if (ctx_check && __ul_ctx_dbg[2] == 0 && __ul_global.pvops == NULL)
    {
      struct __pthread_saved_context *c = __pthread_running_thread->saved_context;
      if (c != NULL && ((unsigned int) c->spsr & 0x010000DF) != 0x10)
	{
	  for (int i = 0; i < 17; i++)
	    __ul_ctx_dbg[7 + i] = (unsigned int) (i < 16 ? c->r[i] : c->spsr);
	  __ul_ctx_dbg[3] = 16;
	  __ul_ctx_dbg[4] = 0x10;
	  __ul_ctx_dbg[5] = (unsigned int) c->spsr;
	  __ul_ctx_dbg[6] = (unsigned int) c;
	  __ul_ctx_dbg[2] = 4;
	  c->r[15] = (int) __ul_ctx_check_stop;
	  c->spsr = 0x10;
	}
    }
  if (ctx_check && __pthread_running_thread->saved_context != NULL)
    ctx_store (__pthread_running_thread->saved_context);

  /* 2026: every 64 switches (about 1.3 s), check that the Wimp filters
     are registered for the task we are now (pthread/ticker.c).  */
  {
    extern unsigned int __pthread_switches;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
    extern unsigned int __ul_hold_ticks;

    /* (P161) The ticks this switch answers.  */
    __ul_hold_ticks = __ul_global.pthread_callevery_rma->ticks;
#endif
    if ((++__pthread_switches & 63) == 0)
      __pthread_ticker_recheck ();
  }

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P41): not away from a thread running exit () that can go on
     (unix/unix.c); a wait still lets the others run.  */
  {
    pthread_t x = __ul_exit_thread;
    if (x != NULL && x == __pthread_running_thread
	&& x->state == STATE_RUNNING && !x->suspended)
      return;
  }
#endif

  pthread_t next = __pthread_running_thread->next;

  /* 2026 (P17): with threads on other cores, freeing idle threads and
     timing out condition waits change what they share (the heap,
     condition lists), so they need the big lock: taken only if it's free,
     and otherwise left for a later switch.  */
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  int locked = __ul_bkl_try_core0 ();
#else
  const int locked = 1;
#endif

  /* Loop around the list looking for a thread that is running.  */
  int iter = 0;
  do
    {
#ifdef PTHREAD_DEBUG_CONTEXT
      /* debug_printf ("__pthread_context_switch: Looking for non idle thread\n");*/
#endif
      if (next != NULL)
        {
          __pthread_running_thread = next;
        }
      else
        {
          if (iter++ > 1)
            __pthread_fatal_error ("-- __pthread_context_switch: Deadlocked (no runnable threads to schedule)");

          __pthread_running_thread = __pthread_thread_list;
        }

      next = __pthread_running_thread->next;

      /* Free up any idle threads that are found */
      if (!locked)
	;
      else if (next == NULL)
        {
          if (__pthread_thread_list->state == STATE_IDLE)
            {
              next = __pthread_thread_list;
              __pthread_thread_list = __pthread_thread_list->next;
              __pthread_cleanup_idle (next);
              next = __pthread_running_thread->next;
            }
        }
      else if (next->state == STATE_IDLE)
        {
          __pthread_running_thread->next = next->next;
          __pthread_cleanup_idle (next);
          next = __pthread_running_thread->next;
        }

      /* 2026 (P9, from riscos-unixlib-web W3): a suspended thread is
	 skipped.  This 'continue' goes to the loop's test, which used to look only
	 at the state, so a suspended thread (still STATE_RUNNING) was
	 scheduled anyway; the test now checks 'suspended' too.  */
      if (__pthread_running_thread->suspended)
	continue;
      /* 2026 (P21): a thread left out for a GPU wait (UpCall 6) runs again
	 by itself: like a timed wait, it's no deadlock.  */
      if (__pthread_running_thread->upcall_word != NULL)
	iter = 0;

      if (__pthread_running_thread->state == STATE_COND_TIMED_WAIT)
        {
          /* Check that the condition variable wait has not timed out */
          iter = 0; /* Prevent deadlock error ocurring if we are waiting */
          /* 2026: compared as a signed difference, so it still works
             when the centisecond clock wraps (it used to be clock () >
             condtimeout, wrong across the wrap and for deadlines past
             2^31 cs).  */
          if (locked
	      && ((int) ((unsigned long) __ul_clock_os ()
			 - (unsigned long) __pthread_running_thread->condtimeout) > 0
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
		  /* P20: a deadline to the microsecond, with MWC.  */
		  || __ul_mwc_timed_out (__pthread_running_thread)
#endif
		  ))
            {
              __pthread_running_thread->state = STATE_RUNNING;

              /* Remove this thread from the list of threads waiting on the
                 condition variable.  */
              if (__pthread_running_thread->cond->waiting == __pthread_running_thread)
		__pthread_running_thread->cond->waiting = __pthread_running_thread->nextwait;
              else
                {
                  pthread_t thread = __pthread_running_thread->cond->waiting;

                  while (thread->nextwait
			 && thread->nextwait != __pthread_running_thread)
                    thread = thread->nextwait;

                  if (thread->nextwait)
                    thread->nextwait = thread->nextwait->nextwait;
                }
              /* 2026: tells pthread_cond_timedwait it timed out (a signal
                 leaves cond set).  */
              __pthread_running_thread->cond = NULL;
            }
        }
#ifdef PTHREAD_DEBUG_CONTEXT
      debug_printf ("-- __pthread_context_switch: thread=%08x, state=%d\n",
		    __pthread_running_thread, __pthread_running_thread->state);
#endif

    }
  while (__pthread_running_thread->state < STATE_RUNNING
	 || __pthread_running_thread->suspended
	 || __ul_upcall6_waiting (__pthread_running_thread));

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  if (locked)
    __ul_bkl_untry_core0 ();
#endif

#if ! __UNIXLIB_ERRNO_THREADED
  /* For a thread-based 'errno' we don't need this.  */
  errno = __pthread_running_thread->thread_errno;
#endif

  /* (P126) Checked before the cancellation below changes it.  */
  if (ctx_check)
    {
      struct __pthread_saved_context *c = __pthread_running_thread->saved_context;
      if (c != NULL && c->ul_sumset && ctx_sum (c) != c->ul_sum)
	ctx_mismatch (__pthread_running_thread);
      if (c != NULL)
	c->ul_sumset = 0;
    }

  if (__pthread_running_thread->cancelpending
      && __pthread_running_thread->cancelstate == PTHREAD_CANCEL_ENABLE
      && __pthread_running_thread->canceltype == PTHREAD_CANCEL_ASYNCHRONOUS)
    {
      /* Asynchronously cancel the thread.  */
      __pthread_running_thread->saved_context->r[15] = (int)pthread_testcancel;
    }

  /* (P128) The copy _context.s compares with just before the restore.  */
  if (ctx_check && __pthread_running_thread->saved_context != NULL)
    {
      ctx_store (__pthread_running_thread->saved_context);
      __pthread_running_thread->saved_context->ul_sumset = 0;
    }

#ifdef PTHREAD_DEBUG_CONTEXT
  debug_printf ("-- __pthread_context_switch: New __pthread_running_thread=%08x\n",
		__pthread_running_thread);
#endif
}

