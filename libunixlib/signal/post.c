/* Perform delivery of a signal to a process.
   Written by Nick Burrett.
   Copyright (c) 1996-2015 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <swis.h>
#include <inttypes.h>

#include <unixlib/local.h>
#include <internal/os.h>
#include <internal/unix.h>
#include <internal/sigstate.h>
#include <internal/swiparams.h>
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
#  include <internal/mwc.h>
#endif

#include <ucontext.h>

/* #define DEBUG 1*/
#ifdef DEBUG
#  include <sys/debug.h>
#endif

#ifdef __ARM_EABI__
typedef enum abort_error
{
  abort_ERROR_NONE,		/* No error, last abort was handled correctly.  */
  abort_ERROR_ABORT_HANDLER,	/* There was an abort in the abort handler.  */
  abort_ERROR_STACK_OVERFLOW,	/* The abort was because of stack overflow.  */
  abort_ERROR_STACK_INTERNAL,	/* A SWI gave an error in the stack abort handler.  */
  abort_ERROR_MMAP_READ_ONLY,	/* Abort in mmap area with valid page (probably attempted write to read only page).  */
  abort_ERROR_MMAP_INTERNAL,	/* A SWI gave an error in mmap abort handler.  */
  abort_ERROR_UNHANDLED,	/* No handler registered with ARMEABISupport could handle the abort (1.07 and later).  */
  abort_ERROR_MAX
} abort_error;

static const char *abort_msg[] =
{
  "Unknown error code (%d) from abort handler in ARMEABISupport\n\n",
  "Unixlib detected recursion in the abort handler of ARMEABISupport\n\n",
  "Unixlib detected stack overflow\n\n",
  "Unixlib detected that a SWI returned an error in the stack abort handler\n\n",
  "Unixlib detected an abort in an mmap area\n\n",
  "Unixlib detected that a SWI returned an error in the mmap abort handler\n\n",
  "Unixlib detected that ARMEABISupport could not handle an abort\n\n"
};
#endif

static inline unsigned int
__signal_have_saved_regs (int signo)
{
  return signo == SIGSEGV || signo == SIGBUS || signo == SIGILL;
}

/* 2026 (P87, the OpenJDK port, 10 Dec): an undefined instruction, a
   prefetch abort or a data abort that RISC OS reports as an error
   (&80000000, &80000001, &80000002: ARMEABISupport passes on the aborts
   it doesn't handle itself) is SIGILL or SIGSEGV, with the registers at
   the exception (RISC OS's exception dump, OS_ChangeEnvironment 13) as
   its context, the faulting instruction's address as arm_pc, and, for a
   data abort, the data address as si_addr (decoded from the
   instruction).  A handler that changes arm_pc carries on there with the
   context's registers (__signal_restart).  It was SIGEMT with no context,
   and the program ended if the handler returned: a JIT (HotSpot's null
   checks and safepoint polls are faulting loads) or a garbage collector
   with mprotect write barriers couldn't work.  Set by
   __ul_exception_from_error, used by post_signal; core 0 only, with the
   switcher held off (__h_error).  */
static unsigned int exc_regs[17];	/* r0-r15, cpsr */
static unsigned int exc_addr;
static int exc_code;
static int exc_signo;			/* the signal they are for, or 0 */
/* 2026 (P91): they are an aux thread's (MWC), reported on core 0: the
   handler sees them, but nothing carries on from them here.  */
static int exc_worker;
/* 2026 (P89): how many handlers may run at once, the first and the
   nested ones (__ul_global.executing_signalhandler counts them).  */
#define SIG_NEST_MAX 16
/* 2026 (P89): set by __unixlib_raise_signal for a fault delivered while
   a handler runs (nested); post_signal takes it.  */
static int post_nested;

/* 2026 (P104): how many levels of the hold __unixlib_raise_signal's
   PTHREAD_UNSAFE took (0 or 1), for post_signal: a handler that moves
   the pc is resumed with __signal_restart, so __unixlib_raise_signal
   never returns, and the level its diverted return would have let go of
   is let go of there.  */
static int raise_unsafe_levels;

/* 2026 (P170): the CPSR and r0-r15 a hardware exception's handler
   (__h_cback_common) copied to the signal handler stack, or NULL.  The
   callback register block they came from may be written again by a
   callback before post_signal reads it.  */
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
unsigned int *__ul_cback_saved;
#endif

static void
saved_regs (unsigned int *to)
{
  const unsigned int *r = (const unsigned int *)
    __ul_global.pthread_callevery_rma->callback_regs;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  if (__ul_cback_saved != NULL)
    {
      memcpy (to, __ul_cback_saved + 1, 16 * 4);
      to[16] = __ul_cback_saved[0];
      return;
    }
#endif
  memcpy (to, r, 17 * 4);
}

/* The value of register N for an address: the pc reads 8 ahead.  */
static inline unsigned int
exc_reg (const unsigned int *r, unsigned int n)
{
  return n == 15 ? r[15] + 8 : r[n];
}

/* The data address of the ARM load or store INSN at R[15], with R the
   registers before it; R[15] itself if it isn't one we know.  The
   lowest address of a multiple transfer.  */
static unsigned int
exc_data_address (const unsigned int *r, unsigned int insn)
{
  unsigned int rn = exc_reg (r, (insn >> 16) & 15);
  int p = (insn >> 24) & 1, u = (insn >> 23) & 1;
  if ((insn >> 28) == 15)
    return r[15];				/* unconditional space */
  if (((insn >> 26) & 3) == 1)
    {
      /* LDR/STR/LDRB/STRB: an immediate or a shifted register offset.  */
      unsigned int off;
      if (insn & (1u << 25))
	{
	  unsigned int rm = exc_reg (r, insn & 15);
	  unsigned int sh = (insn >> 7) & 31, type = (insn >> 5) & 3;
	  switch (type)
	    {
	    case 0: off = rm << sh; break;
	    case 1: off = sh ? rm >> sh : 0; break;
	    case 2: off = sh ? (unsigned int) ((int) rm >> sh)
			     : (unsigned int) ((int) rm >> 31); break;
	    default: off = sh ? (rm >> sh) | (rm << (32 - sh))
			      : ((r[16] & 0x20000000u) << 2) | (rm >> 1); break;
	    }
	}
      else
	off = insn & 0xfff;
      return p ? (u ? rn + off : rn - off) : rn;
    }
  if (((insn >> 25) & 7) == 0 && (insn & 0x90) == 0x90)
    {
      if ((insn & 0x60) == 0)
	return rn;			/* SWP, LDREX/STREX and the like */
      /* LDRH/STRH/LDRSB/LDRSH/LDRD/STRD.  */
      unsigned int off = (insn & (1u << 22))
			 ? ((insn >> 4) & 0xf0) | (insn & 15)
			 : exc_reg (r, insn & 15);
      return p ? (u ? rn + off : rn - off) : rn;
    }
  if (((insn >> 25) & 7) == 4)
    {
      /* LDM/STM: the lowest word transferred.  */
      unsigned int n = __builtin_popcount (insn & 0xffff);
      if (u)
	return p ? rn + 4 : rn;
      return p ? rn - 4 * n : rn - 4 * n + 4;
    }
  if (((insn >> 25) & 7) == 6 && ((insn >> 9) & 7) == 5)
    {
      /* VLDR/VSTR, VLDM/VSTM (VPUSH/VPOP).  */
      unsigned int off = (insn & 0xff) * 4;
      if (((insn >> 24) & 0xf) == 0xd && !(insn & (1u << 21)))
	return u ? rn + off : rn - off;		/* VLDR/VSTR */
      return (p && !u) ? rn - off : rn;		/* DB : IA */
    }
  return r[15];
}

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
extern int __pmp_mmap_holds (const void *addr, size_t len);
extern int __pmp_describe (const void *addr, char *buf, size_t len);
#endif

/* From __h_error (_signal.s) for errors &80000000-&80000002, in USR mode
   on the signal handler stack.  Returns if the signal's handler returned
   without moving the pc, or ignored it (the caller then exits, as
   before).  */
void
__ul_exception_from_error (unsigned int errnum)
{
  unsigned int kind = errnum & 0xff;	/* 0 undefined, 1 prefetch, 2 data */
  int signo = kind == 0 ? SIGILL : SIGSEGV;
  int regs[10] = { 13, 0, 0, 0 };
  if (__os_swi (OS_ChangeEnvironment, regs) || !regs[1])
    {
      __unixlib_raise_signal (0, signo);
      return;
    }
  const unsigned int *d = (const unsigned int *) regs[1];
  memcpy (exc_regs, d, 16 * 4);
  /* A 32-bit dump has the CPSR after r15 (USR mode); otherwise
     user mode with no flags.  */
  exc_regs[16] = (d[16] & 0x1f) == 0x10 ? d[16] : 0x10;
  /* The dump's pc is 8 past the instruction for a data abort and for a
     prefetch abort (checked on a Pi 4: a data abort's error says "at"
     pc - 8, and a jump into a PROT_NONE page gave the page + 8), and 4
     past an undefined instruction in ARM code.  (P121) In Thumb code
     the CPU gives an undefined instruction's address + 2, whether it is
     a 16-bit or a 32-bit one, as the handler path above already allows
     for (P87); this path took 4 off, 2 bytes before the instruction.  */
  exc_regs[15] = d[15] - (kind == 0 ? ((exc_regs[16] & 0x20) ? 2 : 4) : 8);
  exc_addr = exc_regs[15];
  if (kind == 2 && !(exc_regs[16] & 0x20)
      && __valid_address ((void *) exc_regs[15], (void *) (exc_regs[15] + 4)))
    exc_addr = exc_data_address (exc_regs,
				 *(const unsigned int *) exc_regs[15]);
  if (signo == SIGILL)
    exc_code = ILL_ILLOPC;
  else
    {
      exc_code = SEGV_MAPERR;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
      if (__pmp_mmap_holds ((const void *) exc_addr, 1))
	exc_code = SEGV_ACCERR;
#endif
    }
  /* (P92) A fault in the handler of an aux thread's fault (P91, on this
     core) is this core's own: nested as P89, carried on from.  */
  const int was_worker = exc_worker;
  const int was_signo = exc_signo;
  exc_worker = 0;
  exc_signo = signo;
  __unixlib_raise_signal (0, signo);
  exc_signo = was_signo;
  exc_worker = was_worker;
}

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
/* 2026 (P91, the OpenJDK port): a thread on another core (MWC) faulted
   and has ended; core 0 (pthread/mwcrun.c, handle_faults) raises SIGNO
   for it with what MWC_ThreadInfo says: the faulting instruction's
   address PC, and for a data abort (KIND 4) the data address FAR.  The
   handler gets those as arm_pc, si_addr and fault_address (it used to
   get core 0's own interrupted registers); MWC doesn't keep the other
   registers, so they are 0.  The thread can't carry on: a handler that
   moves arm_pc changes nothing.  */
void
__ul_exception_from_worker (int signo, unsigned int pc, unsigned int far,
			    int kind)
{
  /* 2026 (P171): held from here, as the error handler holds it: another
     core-0 thread's fault would replace exc_regs.  */
  const int hold = __ul_global.pthread_system_running;
  if (hold)
    __pthread_disable_ints ();
  memset (exc_regs, 0, sizeof (exc_regs));
  exc_regs[15] = pc;
  exc_regs[16] = 0x10;
  exc_addr = (signo == SIGSEGV && kind == 4) ? far : pc;
  if (signo == SIGILL)
    exc_code = ILL_ILLOPC;
  else
    {
      exc_code = SEGV_MAPERR;
      if (__pmp_mmap_holds ((const void *) exc_addr, 1))
	exc_code = SEGV_ACCERR;
    }
  exc_worker = 1;
  exc_signo = signo;
  __unixlib_raise_signal (0, signo);
  exc_signo = 0;
  exc_worker = 0;
  if (hold)
    __pthread_enable_ints ();
}
#endif

/* Given an address to the approximate start of a function, try
   to obtain an embedded function name.  */
static const char *
extract_name (const unsigned int *pc,
	      int *cplusplus_name)
{
  const char *name = NULL;

  if (cplusplus_name)
    *cplusplus_name = 0;

  if (__valid_address (pc - 7, pc + 1))
    {
      for (int address = 0; address > -8; address--)
	{
	  if ((pc[address] & 0xffffff00) == 0xff000000)
	    {
	      name = (const char *)(pc + address) - (pc[address] & 0xff);

	      /* Function name sanity check.  */
	      if (__valid_address (name, name + 256) && strnlen (name, 256) < 256)
		{
		  static char *demangled;
		  static size_t size;
		  int status;

		  const char *tdname = name[0] == '^' || name[0] == '#' ? name + 1 : name;
		  demangled = __unixlib_cxa_demangle (tdname, demangled,
						      &size, &status);
		  if (demangled != NULL && status == 0)
		    {
		      name = demangled;
		      if (cplusplus_name)
			*cplusplus_name = 1;
		    }
		}
	      else
		name = NULL;
	      break;
	    }
	}
    }

  if (name == NULL)
    name = "?";

  return name;
}

/* This function chooses a suitable execution environment
   for the signal handler and calls the appropriate function
   to perform the job.

   Return 0 on sucess, 1 on fail.  */
static int
sigsetup (struct unixlib_sigstate *ss, sighandler_t handler,
	  int signo, int flags, siginfo_t *si, struct sigcontext *uc)
{
  struct ul_memory *mem = &__ul_memory;

  /* Cast the function pointer to a standard void pointer here to reduce
     compiler warnings and number of places we have to apply this cast.  */
  unsigned int handler_addr = (unsigned int) handler;

  /* Perform an address validation on the user supplied handler address.
     We select a reasonable range of 16 instructions.  */

  /* In the shared library, and (2026) in a dynamically linked program
     using the static library, the application's address range can't be
     used to validate the handler code location. The handler may well be
     in a shared library as is the case with the UnixLib handlers. All we
     can do is ask the OS to validate. In an ordinary static program, the
     handler must also reside within the address range of read only code
     of the application.  */
  if ((!__ul_dynamic ()
       && (handler_addr < mem->robase || handler_addr > mem->rwbase))
      || ! __valid_address ((void *) handler_addr,
			    (void *) (handler_addr + 16 * 4)))
    {
#ifdef DEBUG
      debug_printf ("-- sigsetup: handler %08x points to an invalid address\n",
		    handler_addr);
#endif
      return 1;
    }

#ifdef DEBUG
  debug_printf ("-- sigsetup: signo=%d (%s)\n",	signo, sys_siglist[signo]);
  debug_printf ("-- sigsetup: handler=%08x (%s)\n", handler_addr,
		extract_name ((unsigned int *) handler_addr, NULL));
#endif
  /* Zero if we are to execute the signal handler routine on a user
     supplied stack.  Non-zero if we are to use the normal system stack.  */
  int system_stack = (ss->signalstack.ss_flags & SA_DISABLE) != 0
		     || ss->signalstack.ss_size == 0
		     || ss->signalstack.ss_sp == 0;

  /* The user has requested to execute the signal on a sigstack
     but it can only be executed on the system stack. Return failure.  */
  if ((flags & SA_ONSTACK) && system_stack)
    {
#ifdef DEBUG
      debug_printf ("-- sigsetup: bad system stack. ss_size=%d, ss_sp=%d, ss_flags=%d\n",
		    ss->signalstack.ss_size,
		    ss->signalstack.ss_sp,
		    ss->signalstack.ss_flags);
#endif
      return 1;
    }

  /* If the SA_DISABLE flag is set, we will not execute
     this signal on a signal stack.

     Look out for problems where the stack pointer is zero or the
     stack size is zero.  */
  if (system_stack)
    {
#ifdef DEBUG
      debug_printf ("-- sigsetup: will execute signal off a normal stack\n");
#endif
      /* For one argument signals, the last two arguments will be ignored.  */
      __unixlib_exec_sig (handler, signo, si, uc);
#ifdef DEBUG
      debug_printf ("-- sigsetup: signal handler successfully executed\n");
#endif
      return 0;
    }

  /* Specify that the signal stack is currently in use.  */
  ss->signalstack.ss_flags |= SA_ONSTACK;

  /* If ss_size == -1, then this sigaltstack was the result of
     a BSD sigstack conversion. Run the BSD alternative signal
     executor.  */
  if ((int)ss->signalstack.ss_size == -1)
    {
      unsigned int low = (unsigned int) ss->signalstack.ss_sp;
      unsigned int high = low + 16384;
#ifdef DEBUG
      debug_printf ("-- sigsetup: will execute signal off a BSD stack\n");
#endif

      /* Perform address validation on the user supplied stack.
	 The stack must be within a read/write data area and not in
	 the first 32K page.  */
      if (low < 0x8000
	  || (low >= mem->robase && low < mem->rwbase)
	  || ! __valid_address ((void *) low, (void *) high))
	{
#ifdef DEBUG
	  debug_printf ("-- sigsetup: stack area (%08x - %08x) is invalid\n",
			low, high);
#endif
	  return 1;
	}
      __unixlib_exec_sigstack_bsd ((void *) low, handler, signo);
    }
  else
    {
      unsigned int low = (unsigned int) ss->signalstack.ss_sp;
      unsigned int high = low + ss->signalstack.ss_size;
#ifdef DEBUG
      debug_printf ("-- sigsetup: will execute signal off a POSIX stack\n");
#endif

      /* Perform address validation on the user supplied stack.  */
      if (low < 0x8000
	  || (low >= mem->robase && low < mem->rwbase)
	  || ! __valid_address ((void *) low, (void *) high))
	{
#ifdef DEBUG
	  debug_printf ("-- sigsetup: stack area (%08x - %08x) is invalid\n",
			low, high);
#endif
	  return 1;
	}

      __unixlib_exec_sigstack ((void *) low, ss->signalstack.ss_size,
			       handler, signo);
    }
  /* Say that the signal stack is no longer in use.  */
  ss->signalstack.ss_flags &= ~SA_ONSTACK;

#ifdef DEBUG
  debug_printf ("-- sigsetup: signal handler successfully executed\n");
#endif

  return 0;
}

static void
write_termination (int signo)
{
  fprintf (stderr, "\nTermination signal received: %s\n", sys_siglist[signo]);
}

/* Clang and GCC do not have compatible frame pointers.  */
#ifdef __clang__
#define FP_OFFSET (0)
#define LR_OFFSET (1)
#elif defined (__ARM_EABI__)
#define FP_OFFSET (-1)
#define LR_OFFSET (0)
#else
#define LR_OFFSET (-1)
#define FP_OFFSET (-3)
#endif

static void
__write_backtrace_thread (const unsigned int *fp)
{
  /* Running as USR26 or USR32 ?  */
  unsigned int is32bit;
  __asm__ volatile ("SUBS	%[is32bit], r0, r0\n\t" /* Set at least one status flag. */
		    "TEQ	pc, pc\n\t"
		    "MOVEQ	%[is32bit], #1\n\t"
		    : [is32bit] "=r" (is32bit)
		    : /* no inputs */
		    : "cc");
  const unsigned int pcmask = is32bit ? 0xfffffffcu : 0x03fffffcu;

  int features;
  if (_swix (OS_PlatformFeatures, _IN(0) | _OUT(0), 0, &features))
    features = 0;

  /* fp[0]  => pc
     fp[-1] => lr
     fp[-2] => sp
     fp[-3] => previous fp  */
  const unsigned int *oldfp = NULL;
  while (fp != NULL)
    {
      /* Check that FP is different.  */
      if (fp == oldfp)
	{
	  fprintf (stderr, "fp unchanged at %x\n", (unsigned int)fp);
	  break;
	}

      /* Validate FP address.  */
      if (!__valid_address (fp + FP_OFFSET, fp + FP_OFFSET + 1))
	{
	  fprintf (stderr, "Stack frame has gone out of bounds "
			   "with address %x\n", (unsigned int)(fp + FP_OFFSET));
	  break;
	}

#ifdef __ARM_EABI__
      const unsigned int * const lr = (unsigned int *)fp[LR_OFFSET];
      fprintf (stderr, "  (%8x) lr: %8x",
	       (unsigned int)fp, (unsigned int)lr);
      /* FIXME: extend this with source location when available.  */
      const char *lib = NULL;
      unsigned offset;
      /* 2026: also in a dynamically linked program (static UnixLib).  */
      if (__ul_dynamic ())
	_swix(SOM_Location,
	      _IN(0) | _OUTR(0,1), lr, &lib, &offset);
      if (lib)
	fprintf(stderr, " : %8X : %s\n", offset, lib);
      else
	fputc('\n', stderr);
#else
      /* Retrieve PC counter.
	 PC counter has been saved using STMxx ..., { ..., PC } so it can be
	 8 or 12 bytes away from the STMxx instruction depending on the ARM
	 processor flavor.  Correct it so it is aways 8 bytes away.  */
      const unsigned int *pc = (unsigned int *)(fp[0] & pcmask);
      if (!(features & 0x8))
	--pc;

      if (!__valid_address (pc, pc + 4))
	{
	  fprintf (stderr, "Invalid pc address %x\n", (unsigned int)pc);
	  break;
	}

      /* Retrieve lr.  */
      const unsigned int * const lr = (unsigned int *)(fp[-1] & pcmask);

      fprintf (stderr, "  (%8x) pc: %8x lr: %8x sp: %8x ",
	       (unsigned int)fp, (unsigned int)pc, (unsigned int)lr,
	       (unsigned int)fp[-2]);

      /* Retrieve function name.  */
      int cplusplus_name;
      const char *name = extract_name (pc, &cplusplus_name);
      fprintf (stderr, (cplusplus_name) ? " %s\n" : " %s()\n", name);
#endif
      oldfp = fp;
      fp = (const unsigned int *)fp[FP_OFFSET];
#ifndef __ARM_EABI__
      if (__ul_callbackfp != NULL && fp == __ul_callbackfp)
	{
	  /* At &oldfp[1] = cpsr, a1-a4, v1-v6, sl, fp, ip, sp, lr, pc */
	  fprintf (stderr, "\n  Register dump at %08x:\n",
		   (unsigned int) &oldfp[1]);

	  if (!__valid_address (oldfp + 1, oldfp + 18))
	    fputs ("\n    [bad register dump address]\n", stderr);
	  else
	    {
	      const char rnames[] = "a1a2a3a4v1v2v3v4v5v6slfpipsplrpc";
	      for (int reg = 0; reg < 16; reg++)
		{
		  if ((reg & 0x3) == 0)
		    fputs ("\n   ", stderr);
		  
		  fprintf (stderr, " %c%c: %8x",
			   rnames[2*reg + 0], rnames[2*reg + 1], oldfp[reg + 2]);
		}

	      if (is32bit)
		fprintf (stderr, "\n    cpsr: %8x\n", oldfp[1]);
	      else
		{
		  const char * const pmode[4] = { "USR", "FIQ", "IRQ", "SVC" };
		  fprintf (stderr, "\n    Mode %s, flags set: %c%c%c%c%c%c\n",
			   pmode[oldfp[15 + 2] & 3],
			   (oldfp[15 + 2] & (1<<31)) ? 'N' : 'n',
			   (oldfp[15 + 2] & (1<<30)) ? 'Z' : 'z',
			   (oldfp[15 + 2] & (1<<29)) ? 'C' : 'c',
			   (oldfp[15 + 2] & (1<<28)) ? 'V' : 'v',
			   (oldfp[15 + 2] & (1<<27)) ? 'I' : 'i',
			   (oldfp[15 + 2] & (1<<26)) ? 'F' : 'f');
		}

	      pc = (unsigned int *) (oldfp[17] & pcmask);

	      /* Try LR if PC invalid (e.g. with a prefetch abort).  */
	      if (pc < (unsigned int *)0x8000 || !__valid_address (pc - 5, pc + 4))
		pc = (unsigned int *) (oldfp[16] & pcmask);

	      if (pc >= (unsigned int *)0x8000 && __valid_address (pc - 5, pc + 4))
		{
		  for (unsigned int *diss = pc - 5; diss < pc + 4; diss++)
		    {
		      const char *ins;
		      int length;
		      _swix (Debugger_Disassemble, _INR(0,1) | _OUTR(1,2),
			     *diss, diss, &ins, &length);

		      const unsigned char c[4] =
			{
			  (*diss >>  0) & 0xFF,
			  (*diss >>  8) & 0xFF,
			  (*diss >> 16) & 0xFF,
			  (*diss >> 24)
			};
		      fprintf (stderr, "\n  %08x : %c%c%c%c : %08x : ",
			       (unsigned int) diss,
			       (c[0] >= ' ' && c[0] != 127) ? c[0] : '.',
			       (c[1] >= ' ' && c[1] != 127) ? c[1] : '.',
			       (c[2] >= ' ' && c[2] != 127) ? c[2] : '.',
			       (c[3] >= ' ' && c[3] != 127) ? c[3] : '.',
			       *diss);
		      fwrite (ins, length, 1, stderr);
		    }
		}
	      else
		fputs ("\n  [Disassembly not available]", stderr);
	    }

	  fputs ("\n\n", stderr);
	}
#endif
    }

  fputc ('\n', stderr);
}


#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
/* 2026 (P130, from 0 A.D. on the ARMX6, M8: a memset into a page with
   nothing behind it, at &98354000, and no way to tell whose it was): a
   fatal SIGSEGV/SIGBUS's report says the data address and what holds it:
   one of UnixLib's mmap areas (with its page's state), or another dynamic
   area (by name, OS_DynamicArea 3 and 2), or the application space.  */
static void
fault_where (int signo, const unsigned int *r)
{
  unsigned int addr;
  const char *what = "Data address";
  if (exc_signo == signo)
    addr = exc_addr;
  else if (signo == SIGSEGV && __ul_cback_saved != NULL
	   && __ul_global.pthread_callevery_rma->callback_a1 == SIGSEGV)
    {
      /* 2026 (P199, GitHub issue 9): a prefetch abort (__h_sigsegv0): the
	 address is the one jumped to, 4 before the saved pc.  The
	 instruction after it was decoded as if it were a load.  */
      addr = r[15] - 4;
      what = "Code address";
    }
  else if (!(r[16] & 0x20)
	   && __valid_address ((void *) r[15], (void *) (r[15] + 4)))
    addr = exc_data_address (r, *(const unsigned int *) r[15]);
  else
    return;
  char buf[200];
  fprintf (stderr, "%s &%08X: ", what, addr);
  if (__pmp_describe ((const void *) addr, buf, sizeof (buf)))
    {
      fprintf (stderr, "%s\n\n", buf);
      return;
    }
  int area = -1, n = 0;
  while (n++ < 512
	 && _swix (OS_DynamicArea, _INR (0, 1) | _OUT (1), 3, area,
		   &area) == NULL
	 && area != -1)
    {
      unsigned int size, base, max;
      const char *name;
      if (_swix (OS_DynamicArea, _INR (0, 1) | _OUT (2) | _OUT (3) | _OUT (5)
		 | _OUT (8), 2, area, &size, &base, &max, &name) != NULL)
	continue;
      if (addr - base < max)
	{
	  fprintf (stderr, "dynamic area %d \"%.40s\" (base &%08X, size &%X, "
		   "largest &%X)%s\n\n", area, name ? name : "?", base, size,
		   max, addr - base < size ? "" : ", beyond its size");
	  return;
	}
    }
  if (addr >= 0x8000 && addr < (unsigned int) __ul_memory.appspace_limit)
    fputs ("the application space\n\n", stderr);
  else
    fputs ("no dynamic area found\n\n", stderr);
}
#endif

void
__write_backtrace (int signo)
{
#ifdef __ARM_EABI__
  register const unsigned int *fp = __builtin_frame_address(0);
#else
  register const unsigned int *fp __asm ("fp");
#endif

  PTHREAD_UNSAFE

  if (signo != 0)
    fprintf (stderr, "\nFatal signal received: %s\n\n", strsignal (signo));

#ifdef __ARM_EABI__
  {
    int abort_error_code;
    if (_swix(ARMEABISupport_AbortOp, _IN(0)|_OUT(0),
				      ARMEABISUPPORT_ABORTOP_READ_ERROR,
				      &abort_error_code) == NULL)
      {
        if (abort_error_code > 0 && abort_error_code < abort_ERROR_MAX)
	  fputs(abort_msg[abort_error_code], stderr);
	else if (abort_error_code)
	  fprintf(stderr, abort_msg[0], abort_error_code);
      }
  }

  /* 2026 (O2, from riscos-unixlib-web W12): the backtrace below can't
     say where a fault happened in code without frame records (Thumb, JIT
     code, most -O2 EABI code), so show the registers the SIGILL/SIGSEGV/
     SIGBUS handler saved, as a signal handler's ucontext gets them (pc
     is 4 past an undefined ARM instruction, 2 past a Thumb one; cpsr bit
     5 set for Thumb).  */
  if (__signal_have_saved_regs (signo)
      && __ul_global.pthread_callevery_rma != NULL)
    {
      unsigned int saved[17];
      saved_regs (saved);
      const int *r = (const int *) saved;
      /* (P87) A fault RISC OS reported as an error: its own registers.  */
      if (exc_signo == signo)
	r = (const int *) exc_regs;
      fputs ("Registers saved at the fault (not meaningful if the program "
	     "raised the signal itself):\n", stderr);
      for (int reg = 0; reg < 16; reg++)
	fprintf (stderr, "  r%-2d %08x%s", reg, (unsigned int) r[reg],
		 (reg & 3) == 3 ? "\n" : "");
      fprintf (stderr, "  cpsr %08x\n\n", (unsigned int) r[16]);
#if !defined(__TARGET_SCL__)
      if (signo == SIGSEGV || signo == SIGBUS)
	fault_where (signo, (const unsigned int *) r);
#endif
    }
#endif

#ifndef __SOFTFP__
  if (signo == SIGFPE)
    {
#ifdef __VFP_FP__
      for (int i = 0; i < __ul_global.vfp_regcount; i++)
        {
          fprintf(stderr, "  d%02d: %016" PRIx64 "%c", i, __ul_fp_registers.d[i],
		  ((i == __ul_global.vfp_regcount - 1) || ((i & 3) == 3)) ? '\n': '\0');
        }
      fprintf(stderr, "  fpscr: %x\n", __ul_fp_registers.fpscr);
#else
      fprintf(stderr, "  f0: %f  f1: %f  f2: %f  f3: %f\n"
		      "  f4: %f  f5: %f  f6: %f  f7: %f\n  fpsr: %x\n",
		      __ul_fp_registers.f[0], __ul_fp_registers.f[1],
		      __ul_fp_registers.f[2], __ul_fp_registers.f[3],
		      __ul_fp_registers.f[4], __ul_fp_registers.f[5],
		      __ul_fp_registers.f[5], __ul_fp_registers.f[7],
		      __ul_fp_registers.fpsr);
#endif
    }
#endif

  /* Dump first the details of the current thread.  */
  fprintf (stderr, "Stack backtrace:\n\nRunning thread %p (%s)\n",
	   __pthread_running_thread, __pthread_running_thread->name);
  __write_backtrace_thread (fp);

  /* And then the other suspended threads if any.  */
  for (pthread_t th = __pthread_thread_list; th != NULL; th = th->next)
    {
      if (th == __pthread_running_thread)
        continue;

      fprintf (stderr, "\nThread %p (%s)\n", th, th->name);
#ifdef __clang__
      const unsigned int fakestackframe[] =
        {
          (unsigned int)th->saved_context->r[11],
          (unsigned int)th->saved_context->r[14]
        };
      __write_backtrace_thread (&fakestackframe[0]);
#elif defined (__ARM_EABI__)
      const unsigned int fakestackframe[] =
        {
          (unsigned int)th->saved_context->r[11],
          (unsigned int)th->saved_context->r[14]
        };
      __write_backtrace_thread (&fakestackframe[1]);
#else
      const unsigned int fakestackframe[] =
        {
          (unsigned int)th->saved_context->r[11],
          (unsigned int)th->saved_context->r[13],
          (unsigned int)th->saved_context->r[14],
          (unsigned int)th->saved_context->r[15]
        };
      __write_backtrace_thread (&fakestackframe[3]);
#endif
    }
}

/* Carry on at CTX, which is on the signal handler stack.  RELEASE: let go
   of the switcher's hold too; EXECUTING is the new
   __ul_global.executing_signalhandler.
   2026 (P168, the OpenJDK port): both happen in _signal.s, in SVC mode,
   on the way out.  The hold used to be let go of here in user mode, still
   on the signal handler stack with executing_signalhandler 0.  A thread
   switch then (P161 makes one at that very release if a tick has passed;
   before, only a callback in the next few instructions) runs on the same
   stack from its top, over CTX: the thread carried on at a pc of 0x30.  */
extern void __signal_resume (unsigned int *regs, int release, int executing)
     __attribute__ ((noreturn));

static void __attribute__ ((noreturn))
__signal_restart (struct sigcontext *ctx, int release, int executing)
{
  unsigned int *r = (unsigned int *) &ctx->arm_r0;	/* r0-r15, cpsr */
  /* 2026 (P87): the condition flags from arm_cpsr too, and a Thumb pc
     marked as such: bit 0 of the pc, or the T bit.  User mode, IRQs on,
     no IT block (the pc has moved).  */
  unsigned int psr = (r[16] & 0xF80F0120u) | 0x10;
  if (r[15] & 1)
    psr |= 0x20, r[15] &= ~1u;
  r[16] = psr;
  __signal_resume (r, release, executing);
}

/* 2026 (P180, from Multicore): how many signals have been given to a
   handler, for sigsuspend: __u->sleeping alone can't tell it of one that
   came before it was set.  Only changed with the hold taken.  */
volatile unsigned int __ul_signals_handled;

static void
post_signal (struct unixlib_sigstate *ss, int signo)
{
  static const unsigned int stop_signals = sigmask (SIGTTIN)
    | sigmask (SIGTTOU) | sigmask (SIGSTOP) | sigmask (SIGTSTP);

  static const unsigned int ignore_signals = sigmask (SIGCONT)
    | sigmask (SIGIO) | sigmask (SIGURG) | sigmask (SIGCHLD)
    | sigmask (SIGWINCH);

  static const unsigned int core_signals = sigmask (SIGQUIT) | sigmask (SIGILL)
    | sigmask (SIGTRAP) | sigmask (SIGIOT) | sigmask (SIGEMT)
    | sigmask (SIGFPE) | sigmask (SIGBUS) | sigmask (SIGSEGV)
    | sigmask (SIGSYS);
  struct ul_global *gbl = &__ul_global;
  struct __sul_process *sulproc = gbl->sulproc;
  enum
  {
    stop, ignore, core, term, handle
  } act;

  /* 0 is the special signo used for posting any pending signals.  */
  if (signo == 0)
    goto post_pending;

post_signal:
#ifdef DEBUG
  debug_printf ("-- post_signal: sigstate=%08x, signo %d (%s)\n",
		ss, signo, sys_siglist[signo]);
#endif

  /* Increment the number of signals this process has received.  */
  __u->usage.ru_nsignals++;

  __sighandler_t handler = SIG_DFL;
  const sigset_t signal_mask = sigmask (signo);

  if (handler != SIG_DFL)
    /* Run the preemption-provided handler.  */
    act = handle;
  else
    {
      /* Do normal handling.  */
      handler = ss->actions[signo].sa_handler;
#ifdef DEBUG
      {
	const char *name;
	if (handler == SIG_ERR)
	  name = "SIG_ERR";
	else if (handler == SIG_DFL)
	  name = "SIG_DFL";
	else if (handler == SIG_IGN)
	  name = "SIG_IGN";
	else
	  name = extract_name ((const unsigned int *) (unsigned int) handler, NULL);
	debug_printf ("-- post_signal: handler=%08x (%s)\n",
		      handler, name);
      }
#endif

      if (handler == SIG_DFL)
	{
	  /* Unrecognised signals will cause process termination.  */
	  act = term;

	  /* Check for signals that will stop a process.  */
	  if (signal_mask & stop_signals)
	    act = stop;
	  /* Check signals that can be otherwise ignored.  */
	  else if (signal_mask & ignore_signals)
	    act = ignore;
	  /* Fatal signals that will cause a core dump.  */
	  else if (signal_mask & core_signals)
	    act = core;
	  else if (signo == SIGINFO)
	    {
	      if (sulproc->pgrp == sulproc->pid)
		{
		  /* We provide a default handler for SIGINFO since
		     there is no user-specified handler.  */
		  act = handle;
		  handler = __unixlib_siginfo_handler;
		}
	      else
		act = ignore;
	    }
	}
      else if (handler == SIG_IGN)
	act = ignore;
      else
	act = handle;

      if (signal_mask & stop_signals)
	/* Stop signals clear a pending SIGCONT even if they
	   are handled or ignored (but not if preempted).  */
	sigdelset (&ss->pending, SIGCONT);
      else if (signo == SIGCONT)
	{
	  /* Even if handled or ignored (but not preempted),
	     SIGCONT clears stop signals and resumes the process.  */
	  ss->pending &= ~stop_signals;
	  /* Resume all our children.  */
	  sulproc->status.stopped = 0;
	  sulproc->status.reported = 0;
	}
    }

#ifdef DEBUG
  {
    const char * const s[] = { "stop", "ignore", "core", "term", "handle" };
    debug_printf ("-- post_signal: action taken = %s\n", s[act]);
  }
#endif

  if (sulproc->ppid == 1 && act == stop
      && (signal_mask & (sigmask (SIGTTIN)
			 | sigmask (SIGTTOU)
			 | sigmask (SIGTSTP))) != 0)
    {
      /* If we would ordinarily stop for a job control signal, but we are
	 orphaned so noone would ever notice and continue us again, we just
	 quietly die, alone and in the dark.  */
      signo = SIGKILL;
      act = term;
    }

  /* Handle a blocked signal.  2026 (P89): not a fault delivered nested
     (__unixlib_raise_signal): the process mask holds it only because its
     own handler is running.  */
  if ((sigismember (&ss->blocked, signo) && act != ignore && !post_nested)
      || (signo != SIGKILL && __u->stopped))
    {
      sigaddset (&ss->pending, signo);
      act = ignore;
    }

  /* Perform the chosen action for the signal.  */
  switch (act)
    {
    case stop:
#ifdef DEBUG
      debug_printf ("-- post_signal: stop\n");
#endif
      /* Stop all our threads, and mark ourselves stopped.  */
      sulproc->status.stopped = 1;
      /* Wake up sigsuspend. */
      __u->sleeping = 0; /* inline version of sigwakeup() */
      break;

    case ignore:
#ifdef DEBUG
      debug_printf ("-- post_signal: ignore\n");
#endif
      /* Nobody cares about this signal.  */
      break;

    case term:			/* Time to die.  */
    case core:			/* and leave a rotting corpse.  */
death:
      /* Stop all other threads in our task.  */
      /* No more user instructions will be executed. */
      {
	int status = W_EXITCODE (0, signo);

	/* Do a core dump if desired. Only set the wait status bit saying
	   we in fact dumped core if the operation was actually successful.  */
#ifdef DEBUG
	debug_printf ("-- post_signal: term/core\n");
#endif

	if (__get_taskhandle ()
	    && !gbl->taskwindow && isatty (fileno (stderr)))
	  {
	    int regs[10];
	    regs[0] = (int)__u->argv[0];
	    __os_swi (Wimp_CommandWindow, regs);
	  }

	/* 2026 (O2, from riscos-unixlib-web W13): SIGEMT (a serious RISC OS error: a hardware exception
	   such as an abort RISC OS reported as an error) and SIGFPE say
	   which error too; its text gives the faulting address.  */
	if ((signo == SIGOSERROR || signo == SIGEMT || signo == SIGFPE
	     || ((signo == SIGSEGV || signo == SIGILL)	/* (P87) */
		 && (__ul_errbuf.errnum & 0x80000000u)))
	    && __pthread_running_thread->errbuf_valid)
	  fprintf(stderr, "\nError 0x%x: %s\n  pc: %x\n",
			  __ul_errbuf.errnum, __ul_errbuf.errmess,
			  (int)(int *)__ul_errbuf.pc);

	/* 2026 (O2, from riscos-unixlib-web W16): for a hardware exception that RISC OS reported as an
	   error (an abort, an undefined instruction...), the registers at
	   the exception, from RISC OS's exception dump area
	   (OS_ChangeEnvironment 13, PRM 1-317).  */
	if ((signo == SIGEMT || signo == SIGSEGV || signo == SIGILL)
	    && __pthread_running_thread->errbuf_valid
	    && (__ul_errbuf.errnum & 0x80000000u))
	  {
	    int regs[10] = { 13, 0, 0, 0 };
	    if (!__os_swi (OS_ChangeEnvironment, regs) && regs[1])
	      {
		const unsigned *d = (const unsigned *) regs[1];
		fprintf (stderr, "  registers at the exception (RISC OS's dump):\n");
		for (int i = 0; i < 16; i++)
		  fprintf (stderr, "  r%-2d %08x%s", i, d[i], (i & 3) == 3 ? "\n" : "");
		/* and 64 bytes from each register that points at memory */
		for (int i = 0; i < 13; i++)
		  {
		    unsigned a = d[i] & ~3u;
		    if (a < 0x8000 || !__valid_address ((void *) a, (void *) (a + 64)))
		      continue;
		    const unsigned char *m = (const unsigned char *) a;
		    for (int row = 0; row < 4; row++)
		      {
			fprintf (stderr, "  r%-2d+%02x:", i, row * 16);
			for (int j = 0; j < 16; j++)
			  fprintf (stderr, " %02x", m[row * 16 + j]);
			fprintf (stderr, "  ");
			for (int j = 0; j < 16; j++)
			  {
			    unsigned char c = m[row * 16 + j];
			    fputc (c >= 32 && c < 127 ? c : '.', stderr);
			  }
			fputc ('\n', stderr);
		      }
		  }
	      }
	  }

	if (act == term)
	  write_termination (signo);
	else if (act == core)
	  {
	    __write_backtrace (signo);
	    const _kernel_oserror *roerr;
	    if ((roerr = __unixlib_write_coredump (NULL)) != NULL)
	      fprintf (stderr, "Failed to coredump: %s\n", roerr->errmess);
	    status |= WCOREFLAG;
	  }

	/* Die, returning information about how we died.  */
	__exit_status (status);	/* 2026: was _exit */
	/* Never reached.  */
	break;
      }

    case handle:
      __ul_signals_handled++;	/* (P180) */
      /* Call a handler for this signal.  */
      {
#ifdef DEBUG
	debug_printf ("-- post_signal: handle\n");
#endif
	/* We're going to handle this signal now, so remove it from
	   the pending list.  */
	sigdelset (&ss->pending, signo);

	/* Block SIGNO and requested signals while running the handler.  */
	sigset_t blocked = ss->blocked;
	ss->blocked |= signal_mask | ss->actions[signo].sa_mask;
	int flags = ss->actions[signo].sa_flags;
	/* Re-instate the default signal handler.  We do this before executing
	   the signal handler because a new handler might be setup whilst
	   executing the signal handler.  2026 (P88, the OpenJDK port): only
	   with SA_RESETHAND (signal () and sigvec () ask for it, so they
	   behave as before), as POSIX says; a handler set with sigaction
	   stays.  A JVM takes thousands of SIGSEGVs a run.  */
	if (flags & SA_RESETHAND)
	  {
	    ss->actions[signo].sa_handler = SIG_DFL;
	    ss->actions[signo].sa_flags = SA_RESTART;
	    sigemptyset (&ss->actions[signo].sa_mask);
	  }

	/* 2026 (P89, the OpenJDK port): this delivery's context and
	   siginfo are its own, on this stack, not ss->ucontext and
	   ss->siginfo: a fault in the handler is delivered again (nested,
	   __unixlib_raise_signal), and must not overwrite them; nor may a
	   siglongjmp out of the nested handler leave them overwritten.  */
	struct sigcontext uc_own;
	siginfo_t si_own;
	const int nested = post_nested;
	post_nested = 0;
	memset (&uc_own, 0, sizeof (struct sigcontext));
	int have_regs = 0, code = 0;
	if (exc_signo == signo)
	  {
	    /* (P87) A hardware exception RISC OS reported as an error.
	       (P91) Or an aux thread's fault: no carrying on from it.  */
	    memcpy (&uc_own.arm_r0, exc_regs, 4 * 17);
	    uc_own.fault_address = exc_addr;
	    code = exc_code;
	    exc_signo = 0;
	    have_regs = !exc_worker;
	  }
	else if (__signal_have_saved_regs (signo))
	  {
	    /* For those signals that support it, copy the registers from the save
	       block.  */
	    saved_regs ((unsigned int *) &uc_own.arm_r0); /* r0-r15 + cpsr */
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
	    __ul_cback_saved = NULL;
#endif
	    /* 2026 (P87): for an undefined instruction the handler saved the
	       address after it (lr in UND mode): the instruction's own
	       address, as Linux gives it.  */
	    if (signo == SIGILL)
	      uc_own.arm_pc -= (uc_own.arm_cpsr & 0x20) ? 2 : 4;
	    /* Likewise an abort: the prefetch abort handler saved the
	       address 4 after the instruction, the data abort handler (which
	       marks its signal number with &10000) 8 after it, and the data
	       address is decoded from the instruction.  */
	    int data_abort = signo == SIGSEGV
	      && (__ul_global.pthread_callevery_rma->callback_a1 & 0x10000);
	    if (signo == SIGSEGV)
	      uc_own.arm_pc -= data_abort ? 8 : 4;
	    uc_own.fault_address = uc_own.arm_pc;
	    if (data_abort && !(uc_own.arm_cpsr & 0x20))
	      uc_own.fault_address
		= exc_data_address ((const unsigned int *) &uc_own.arm_r0,
				    *(const unsigned int *) uc_own.arm_pc);
	    code = signo == SIGILL ? ILL_ILLOPC
		   : signo == SIGSEGV ? SEGV_MAPERR : 0;
	    have_regs = 1;
	  }
	const unsigned long orig_pc = uc_own.arm_pc;

	/* Set up the siginfo structure.  */
	memset (&si_own, 0, sizeof (siginfo_t));
	si_own.si_signo = signo;
	si_own.si_code = code;
	si_own.si_pid = sulproc->pid;
	si_own.si_addr = (void *)uc_own.fault_address;

	/* Call the function to set the thread up to run the signal
	   handler, and preserve its old context.  */
	if (sigsetup (ss, handler, signo, flags, &si_own, &uc_own))
	  {
	    /* We got a fault setting up the stack frame for the handler.
	       Nothing to do but die.  */
	    signo = SIGQUIT;
	    act = core;
	    goto death;
	  }
	/* If we reach here, we have successfully executed the signal handler.
	   All that is left is to restore the defaults.  */

	/* Re-instate the original sigset.  */
	ss->blocked = blocked;

	/* If the signal handler changed the PC of the saved registers, then
	   restore all registers and pass control to the new location. */
	if (have_regs && uc_own.arm_pc != orig_pc)
	  {
	    /* 2026 (P87): no longer handling a signal either: the next one
	       (a JVM's next null check) would only have been marked
	       pending.  2026 (P89): unless this was a fault in a handler,
	       delivered nested: then it carries on in the outer handler,
	       which is still running; undo just this level (the error
	       handler's __setup_signalhandler_stack and
	       __pthread_disable_ints).  */
	    int executing = 0;
	    if (nested)
	      executing = gbl->executing_signalhandler - 1;
	    else
	      ss->currently_handling = 0;
	    /* 2026 (P104, the OpenJDK port): and the level
	       __unixlib_raise_signal took, whose return (diverted to let
	       go of it) won't happen.  With threads on other cores the
	       error handler's level is taken in SVC mode without the big
	       lock, so __unixlib_raise_signal takes a level of its own
	       with the lock: left held, the resumed thread could never
	       wait ("pthread_yield called with context switching
	       disabled": a StackOverflowError's GC).  */
	    if (!nested)
	      {
		for (int l = raise_unsafe_levels; l > 0; l--)
		  __pthread_enable_ints ();
		raise_unsafe_levels = 0;
	      }
	    /* (P168) The error handler's level goes as the thread carries
	       on, not here: see __signal_restart.  */
	    __signal_restart (&uc_own, gbl->pthread_system_running != 0,
			      executing);
	  }
	break;
      }
    }

  /* Deliver pending signals.  */

post_pending:
#ifdef DEBUG
  debug_printf ("-- post_signal: Deliver pending signals."
		" Pending %08x, blocked %08x\n",
		ss->pending, ss->blocked);
#endif
  if (!__u->stopped)
    {
       const sigset_t pending = ss->pending & ~ss->blocked;
       if (pending)
	{
	  for (signo = 1; signo < NSIG; ++signo)
	    if (sigismember (&pending, signo))
	      {
		sigdelset (&ss->pending, signo);
		goto post_signal;
	      }
	}
    }

  ss->currently_handling = 0;
#ifdef DEBUG
  debug_printf ("-- post_signal: pending signals delivered\n");
#endif
  /* No more signals pending.  */
  __u->sleeping = 0; /* inline version of sigwakeup (); */
}

void
__unixlib_raise_signal (struct unixlib_sigstate *ss, int signo)
{
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P17): signals aren't delivered on another core: core 0 raises
     it (its handlers and default actions run there).  */
  if (__ul_mwc_on && __ul_mwc_forward_signal (signo))
    return;
#endif

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* (P104) The levels PTHREAD_UNSAFE takes here (see post_signal).  */
  const int running = __ul_global.pthread_system_running;
  const int held_before = running ? __pthread_held () : 0;
#endif

  PTHREAD_UNSAFE

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* Only when it took one: a nested delivery (P89) takes none (the
     outer one holds the lock), and its resume mustn't lose the outer
     one's count.  */
  const int levels_outer = raise_unsafe_levels;
  const int levels = running ? __pthread_held () - held_before : 0;
  if (levels > 0)
    raise_unsafe_levels = levels;
#endif

#ifdef DEBUG
  __os_nl ();
  if (signo == 0)
    debug_printf ("-- __ul_raise_signal: deliver pending signals\n");
  else
    debug_printf ("-- __ul_raise_signal: sigtate %08x, signo %d (%s)\n",
		  ss, signo, sys_siglist[signo]);
#endif

  /* When signals are raised, we could be in any state imaginable.  Be
     extra careful and verify the basic UnixLib ingredients before
     delivery.

     It is unlikely that we can recover from errors here, so print an
     error message and die.  */
  const char *err;
  if (__u == NULL)
    {
      err = "UnixLib process structure is non-existent.";
      goto error;
    }

  if (! __valid_address (&__u[0], &__u[1]))
    {
      err = "UnixLib process structure is corrupt.";
      goto error;
    }

  if (ss == NULL)
    ss = &__u->sigstate;

  if (ss == NULL)
    {
      err = "UnixLib process structure is corrupt.";
      goto error;
    }

  /* Mark signo as pending to be delivered.  */
  if (signo != 0)
    sigaddset (&ss->pending, signo);

  if (!ss->currently_handling)
    {
      /* Post the signal if we are not already handling a signal.  */
      ss->currently_handling = 1;
      post_signal (ss, signo);
    }
  else if (signo != 0 && signo == exc_signo && !exc_worker
	   && __pthread_running_thread != NULL
	   && !sigismember (&__pthread_running_thread->blocked, signo)
	   && ss->actions[signo].sa_handler != SIG_DFL
	   && ss->actions[signo].sa_handler != SIG_IGN
	   && ss->actions[signo].sa_handler != SIG_ERR
	   && __ul_global.executing_signalhandler <= SIG_NEST_MAX)
    {
      /* 2026 (P89, the OpenJDK port): a fault (SIGSEGV, SIGILL) in a
	 handler, with a handler for it that isn't blocked, is delivered
	 now, nested, as POSIX does: a JVM's error reporter and SafeFetch
	 read memory that may fault from its SIGSEGV handler, and carry on
	 by moving the pc.  The outer handler's context is its own (on its
	 stack), and resuming undoes one level.  Not with SIG_DFL (the
	 recursion check below stays), nor beyond SIG_NEST_MAX levels (a
	 handler that faults on every try), nor when the thread blocked it
	 with pthread_sigmask.  The process mask isn't asked: it holds the
	 signal while its handler runs (post_signal adds it), and HotSpot
	 unblocks it with pthread_sigmask; a fault can't be left pending
	 anyway (its instruction can't carry on), so the other choice is
	 to end the program, as Linux does for a blocked one.  */
      post_nested = 1;
      post_signal (ss, signo);
      post_nested = 0;	/* if it wasn't handled after all */
    }
  else
    {
      /* We could be looping on a segfault.  Something bad may have
	 happened.  So we better report an error and exit fast.  */
      if (signo == SIGSEGV)
	{
	  err = "UnixLib detected recursion of signal SIGSEGV.";
	  goto error;
	}

#ifdef DEBUG
      debug_printf ("-- __ul_raise_signal: signal %d (%s) is pending for delivery\n",
		    signo, sys_siglist[signo]);
#endif
    }

#ifdef DEBUG
  debug_printf ("-- __ul_raise_signal: returning\n");
#endif

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  if (levels > 0)
    raise_unsafe_levels = levels_outer;
#endif
  return;

error:
  __os_nl ();
  __os_print (err);
  __os_print ("  Exiting.");
  __os_nl ();
  __exit_status (W_EXITCODE (0, signo));	/* 2026: was _exit */
}
