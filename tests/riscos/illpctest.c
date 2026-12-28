/* Copyright (c) 2026 Andrew Youll.  */
/* illpctest: the pc a SIGILL handler is given for an undefined
   instruction must be the instruction's own address, in ARM and in Thumb
   code (2026, P121).  In Thumb state the CPU's return address for an
   undefined instruction is the instruction + 2, not + 4.

   Three cases, each a udf with a SA_SIGINFO handler that checks arm_pc
   and moves it past the instruction:
     1. ARM udf (4 bytes)
     2. Thumb 16-bit udf (2 bytes)
     3. Thumb 32-bit udf.w (4 bytes)
   "PASSED" at the end if all three were right.  An argument (arm, t16,
   t32) runs just that case.  Output is unbuffered; more than 10 signals
   ends the program (rc 3) instead of looping.  Each Thumb udf has nops
   before it, so a restart 2 bytes early (VFPSupport's Thumb bug) runs a
   nop, not the end of the function before.  */

#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <ucontext.h>

static volatile unsigned long want_pc, skip;
static volatile int count, bad;

extern char ill_arm_insn[], ill_t16_insn[], ill_t32_insn[];

static void __attribute__ ((noinline, target ("arm")))
ill_arm (void)
{
  __asm__ volatile (".global ill_arm_insn\n"
		    "ill_arm_insn:\n\t"
		    ".word 0xe7f000f0\n\t"	/* udf #0 */
		    ::: "memory");
}

static void __attribute__ ((noinline, target ("thumb")))
ill_t16 (void)
{
  __asm__ volatile ("nop\n\tnop\n\t"
		    ".global ill_t16_insn\n"
		    ".thumb_func\n"
		    "ill_t16_insn:\n\t"
		    ".short 0xde00\n\t"		/* udf #0 */
		    ::: "memory");
}

static void __attribute__ ((noinline, target ("thumb")))
ill_t32 (void)
{
  __asm__ volatile ("nop\n\tnop\n\t"
		    ".global ill_t32_insn\n"
		    ".thumb_func\n"
		    "ill_t32_insn:\n\t"
		    ".short 0xf7f0, 0xa000\n\t"	/* udf.w #0 */
		    ::: "memory");
}

static void
handler (int sig, siginfo_t *si, void *ctx)
{
  struct sigcontext *uc = ctx;
  if (++count > 10)
    {
      printf ("  LOOP: more than 10 signals (last pc %lx), giving up\n",
	      uc->arm_pc);
      _exit (3);
    }
  if (sig != SIGILL || uc->arm_pc != want_pc)
    {
      bad++;
      printf ("  WRONG: sig %d pc %lx (want %lx) cpsr %lx addr %p\n",
	      sig, uc->arm_pc, want_pc, uc->arm_cpsr, si->si_addr);
    }
  else
    printf ("  pc %lx right (cpsr %lx, Thumb %s)\n", uc->arm_pc,
	    uc->arm_cpsr, (uc->arm_cpsr & 0x20) ? "yes" : "no");
  uc->arm_pc = want_pc + skip;	/* (the Thumb bit is added from cpsr) */
}

static void
one (const char *what, void (*fn) (void), const char *insn, unsigned long len)
{
  int before = count;
  want_pc = (unsigned long) insn & ~1ul;
  skip = len;
  printf ("%s at %lx:\n", what, want_pc);
  fn ();
  if (count != before + 1)
    {
      bad++;
      printf ("  WRONG: handler ran %d times\n", count - before);
    }
}

int
main (int argc, char **argv)
{
  const char *only = argc > 1 ? argv[1] : NULL;
  setvbuf (stdout, NULL, _IONBF, 0);
  struct sigaction sa;
  memset (&sa, 0, sizeof (sa));
  sa.sa_sigaction = handler;
  sa.sa_flags = SA_SIGINFO;
  sigemptyset (&sa.sa_mask);
  sigaction (SIGILL, &sa, NULL);

  if (!only || !strcmp (only, "arm"))
    one ("ARM udf", ill_arm, ill_arm_insn, 4);
  if (!only || !strcmp (only, "t16"))
    one ("Thumb udf (16-bit)", ill_t16, ill_t16_insn, 2);
  if (!only || !strcmp (only, "t32"))
    one ("Thumb udf.w (32-bit)", ill_t32, ill_t32_insn, 4);

  if (bad)
    {
      printf ("FAILED: %d wrong\n", bad);
      return 1;
    }
  printf ("PASSED\n");
  return 0;
}
