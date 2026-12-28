/* Copyright (c) 2026 Andrew Youll.  */
/* A child of Wimp_StartTask that repairs a fault before its own
   Wimp_Initialise (P184; Strada, ARMX6, 25 Dec 2026: Wimp_Initialise then
   came back with the child's slot not mapped in, and the desktop died).
   RISC OS makes the error handler's address the currently active object
   (OS_ChangeEnvironment 15); Wimp_Initialise takes a slot for unused if
   that is outside it, as with a program whose code is in a dynamic area
   (found by Multicore).

     starttest          a Wimp task: starts a child for each case, in turn,
                        and says what each found
     starttest CASE     only that case
     starttest safe     no children and no Wimp: only whether a repaired
                        fault leaves the active object as it was, with the
                        error handler in the slot and outside it

   Cases: 0 no fault; 1 an undefined instruction; 2 a load that must be
   aligned and isn't (LDRD); 3 a load from a PROT_NONE page; 4 and 5: 16 of
   case 2 and of case 3; 6: case 2 with the error handler outside the slot
   (in the RMA, going on to UnixLib's), as Strada has it.  Case 7, only if
   asked for: no fault, but the active object set outside the slot, which
   UnixLib can't put right: it shows what RISC OS does (not run yet).  The
   child's SIGILL or SIGSEGV handler steps over the instruction.

   From Wimp_Initialise on, the child runs code in the RMA with an error
   handler that is there too: if the slot has gone, that says so in the
   report block (RMA), puts the caller's handlers back and ends the task.
   THAT ISN'T ENOUGH: case 6 with 5.0.3.18 stopped a Pi 4 altogether.  Run a
   library without P184 only where you can switch the machine off.  */

#include <signal.h>
#include <ucontext.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <swis.h>
#include <kernel.h>

#define XWimp_Initialise 0x600C0
#define NCASES 8

struct report
{
  volatile int step;		/* 1 the child began, 2 its faults are done,
				   3 Wimp_Initialise is back, 4 the slot's
				   size is read, 5 &8000 was read, 6 a word
				   of the program's data written, 7 the child
				   carried on; + &100: an error came next */
  volatile int faults;
  volatile int err;		/* Wimp_Initialise's error number, or 0 */
  volatile int handle;
  volatile int size_before, size_after;	/* OS_ChangeEnvironment 14 */
  volatile int valid_before, valid_after;	/* OS_ValidateAddress &8000 */
  volatile int word;
  volatile int *data;		/* a word of the program's data */
  int old_err[3];
  int env[17][3];		/* the caller's handlers */
  int errbuf[70];
  char name[24];
  int msgs;			/* 0: every message */
  unsigned code[160];
  unsigned tramp[2];		/* the error handler outside the slot */
  volatile unsigned cao_start, cao_faulted;	/* the active object */
};

/* In the RMA: r0 = the report.  USR mode.  */
__asm__ (
"	.text\n	.arm\n	.align 2\n"
"st_code:\n"
"	push	{r4-r11, lr}\n"
"	mov	r4, r0\n"
	/* the error handler, with this block as its r0 */
"	mov	r0, #6\n"
"	adr	r1, st_error\n"
"	mov	r2, r4\n"
"	add	r3, r4, #256\n"
"	swi	0x20040\n"
"	add	r5, r4, #40\n"
"	stm	r5, {r1-r3}\n"
"	ldr	r0, =310\n"
"	ldr	r1, =0x4B534154\n"
"	add	r2, r4, #536\n"
"	add	r3, r4, #560\n"
"	swi	0x600C0\n"
"	ldrvs	r2, [r0]\n"
"	movvc	r2, #0\n"
"	str	r2, [r4, #8]\n"
"	str	r1, [r4, #12]\n"
"	mov	r0, #3\n"
"	str	r0, [r4, #0]\n"
"	mov	r0, #14\n"
"	mov	r1, #0\n"
"	mov	r2, #0\n"
"	mov	r3, #0\n"
"	swi	0x20040\n"
"	str	r1, [r4, #20]\n"
"	mov	r0, #0x8000\n"
"	add	r1, r0, #4\n"
"	swi	0x2003A\n"
"	movcc	r0, #1\n"
"	movcs	r0, #0\n"
"	str	r0, [r4, #28]\n"
"	mov	r0, #4\n"
"	str	r0, [r4, #0]\n"
"	mov	r0, #0x8000\n"
"	ldr	r0, [r0]\n"
"	str	r0, [r4, #32]\n"
"	mov	r0, #5\n"
"	str	r0, [r4, #0]\n"
"	ldr	r1, [r4, #36]\n"
"	str	r0, [r1]\n"
"	mov	r0, #6\n"
"	str	r0, [r4, #0]\n"
"	add	r5, r4, #40\n"
"	ldm	r5, {r1-r3}\n"
"	mov	r0, #6\n"
"	swi	0x20040\n"
"	pop	{r4-r11, pc}\n"
	/* An error (an abort is one): r0 = the report.  No stack used.  */
"st_error:\n"
"	mov	r4, r0\n"
"	ldr	r0, [r4, #0]\n"
"	orr	r0, r0, #0x100\n"
"	str	r0, [r4, #0]\n"
"	mov	r5, #1\n"
"	add	r6, r4, #52\n"
"	add	r6, r6, #12\n"
"1:	ldm	r6!, {r1-r3}\n"
"	mov	r0, r5\n"
"	cmp	r0, #14\n"
"	swine	0x20040\n"
"	add	r5, r5, #1\n"
"	cmp	r5, #17\n"
"	blo	1b\n"
"	ldr	r0, [r4, #12]\n"
"	ldr	r1, =0x4B534154\n"
"	swi	0x600DD\n"		/* XWimp_CloseDown */
"	mov	r0, #0\n"
"	mov	r1, #0\n"
"	mov	r2, #0\n"
"	swi	0x11\n"			/* OS_Exit */
"	.ltorg\n"
"st_code_end:\n"
"	.previous\n");
extern const char st_code[], st_code_end[];

#define AT(f, n) _Static_assert (__builtin_offsetof (struct report, f) == n, #f)
AT (step, 0); AT (err, 8); AT (handle, 12); AT (size_after, 20);
AT (valid_after, 28); AT (word, 32); AT (data, 36); AT (old_err, 40);
AT (env, 52); AT (errbuf, 256); AT (name, 536); AT (msgs, 560);

static const char *const what[NCASES] = {
  "no fault", "1 undefined instruction", "1 unaligned LDRD",
  "1 load from a PROT_NONE page", "16 unaligned LDRDs",
  "16 loads from a PROT_NONE page",
  "1 unaligned LDRD, error handler outside the slot",
  "no fault, active object set outside the slot"
};

/* ---- the child ---- */

static volatile int seen;
static int some_data[4] __attribute__ ((aligned (8)));

static void
step_over (int sig, siginfo_t *si, void *ctx)
{
  (void) sig, (void) si;
  ((struct sigcontext *) ctx)->arm_pc += 4;
  seen++;
}

static void __attribute__ ((noinline, target ("arm")))
one_fault (int kind, void *page)
{
  if (kind == 1)
    __asm__ volatile (".inst 0xE7F000F0" ::: "memory");	/* UDF */
  else if (kind == 2)
    __asm__ volatile ("ldrd r2, r3, [%0]" :: "r" ((char *) some_data + 1)
		      : "r2", "r3", "memory");
  else if (kind == 3)
    __asm__ volatile ("ldr r2, [%0]" :: "r" (page) : "r2", "memory");
}

static int
child (int k, struct report *r)
{
  extern const int __calling_environment[17][3];
  static int word;
  int flags;
  r->step = 1;
  memcpy (r->env, __calling_environment, sizeof (r->env));
  r->data = &word;
  struct sigaction sa;
  memset (&sa, 0, sizeof sa);
  sa.sa_sigaction = step_over;
  sa.sa_flags = SA_SIGINFO;
  sigaction (SIGILL, &sa, NULL);
  sigaction (SIGSEGV, &sa, NULL);
  sigaction (SIGBUS, &sa, NULL);
  _swix (OS_ChangeEnvironment, _INR(0,3) | _OUT(1), 15, 0, 0, 0,
	 &r->cao_start);
  int old_handler = 0, old_r12, old_buf;
  if (k == 6)
    {
      /* LDR pc, [pc, #-4]; the handler.  */
      _swix (OS_ChangeEnvironment, _INR(0,3) | _OUTR(1,3), 6, 0, 0, 0,
	     &old_handler, &old_r12, &old_buf);
      r->tramp[0] = 0xE51FF004;
      r->tramp[1] = old_handler;
      _swix (0x6E, _INR(0,2), 1, r->tramp, r->tramp + 1);
      _swix (OS_ChangeEnvironment, _INR(0,3), 6, r->tramp, old_r12, old_buf);
    }
  void *page = mmap (NULL, 4096, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);
  static const char kind[NCASES] = { 0, 1, 2, 3, 2, 3, 2, 0 };
  for (int i = 0; kind[k] && i < (k == 4 || k == 5 ? 16 : 1); i++)
    one_fault (kind[k], page);
  r->faults = seen;
  if (k == 6)
    _swix (OS_ChangeEnvironment, _INR(0,3), 6, old_handler, old_r12, old_buf);
  if (k == 7)
    _swix (OS_ChangeEnvironment, _INR(0,3), 15, r->tramp, 0, 0);
  _swix (OS_ChangeEnvironment, _INR(0,3) | _OUT(1), 15, 0, 0, 0,
	 &r->cao_faulted);
  _swix (OS_ChangeEnvironment, _INR(0,3) | _OUT(1), 14, 0, 0, 0,
	 &r->size_before);
  _swix (0x3A /* OS_ValidateAddress */, _INR(0,1) | _OUT(_FLAGS), 0x8000,
	 0x8004, &flags);
  r->valid_before = !(flags & _C);
  r->step = 2;
  ((void (*) (struct report *)) r->code) (r);
  r->step = 7;
  _swix (0x400DD /* Wimp_CloseDown */, _INR(0,1), r->handle, 0x4B534154);
  return 0;
}

/* ---- safe ---- */

static unsigned
active_object (void)
{
  unsigned a = 0;
  _swix (OS_ChangeEnvironment, _INR(0,3) | _OUT(1), 15, 0, 0, 0, &a);
  return a;
}

static int
safe (void)
{
  int bad = 0;
  unsigned *tramp;
  int old_handler, old_r12, old_buf;
  struct sigaction sa;
  memset (&sa, 0, sizeof sa);
  sa.sa_sigaction = step_over;
  sa.sa_flags = SA_SIGINFO;
  sigaction (SIGILL, &sa, NULL);
  sigaction (SIGSEGV, &sa, NULL);
  sigaction (SIGBUS, &sa, NULL);
  if (_swix (OS_Module, _IN(0) | _IN(3) | _OUT(2), 6, 8, &tramp))
    return 1;
  _swix (OS_ChangeEnvironment, _INR(0,3) | _OUTR(1,3), 6, 0, 0, 0,
	 &old_handler, &old_r12, &old_buf);
  tramp[0] = 0xE51FF004;	/* LDR pc, [pc, #-4] */
  tramp[1] = old_handler;
  _swix (0x6E, _INR(0,2), 1, tramp, tramp + 1);
  void *page = mmap (NULL, 4096, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);
  const unsigned first = active_object ();
  for (int out = 0; out < 2; out++)
    for (int kind = 1; kind <= 3; kind++)
      {
	if (out)
	  _swix (OS_ChangeEnvironment, _INR(0,3), 6, tramp, old_r12, old_buf);
	seen = 0;
	one_fault (kind, page);
	unsigned now = active_object ();
	_swix (OS_ChangeEnvironment, _INR(0,3), 6, old_handler, old_r12,
	       old_buf);
	_swix (OS_ChangeEnvironment, _INR(0,3), 15, first, 0, 0);
	int ok = seen == 1 && now == first;
	printf ("safe: %s, error handler &%X: active object &%X, then &%X%s\n",
		what[kind], out ? (unsigned) tramp : (unsigned) old_handler,
		first, now, ok ? "" : ": WRONG");
	bad += !ok;
      }
  _swix (OS_Module, _IN(0) | _IN(2), 7, tramp);
  printf ("starttest: %s\n", bad ? "FAIL" : "PASS");
  return bad;
}

/* ---- the parent ---- */

static int
one_case (int k, const char *self)
{
  struct report *r;
  char cmd[300];
  int block[64], reason, t0, t, task = 0;
  if (_swix (OS_Module, _IN(0) | _IN(3) | _OUT(2), 6, sizeof *r, &r))
    return 1;
  memset (r, 0, sizeof *r);
  strcpy (r->name, "UnixLib start test");
  memcpy (r->code, st_code, st_code_end - st_code);
  _swix (0x6E /* OS_SynchroniseCodeAreas */, _INR(0,2), 1, r->code,
	 (char *) r->code + sizeof (r->code) - 4);
  snprintf (cmd, sizeof cmd, "%s child %d %x", self, k, (unsigned) r);
  _kernel_oserror *e = _swix (0x400DE /* Wimp_StartTask */, _IN(0) | _OUT(0),
			      cmd, &task);
  _swix (OS_ReadMonotonicTime, _OUT(0), &t0);
  do
    {
      _swix (0x400C7 /* Wimp_Poll */, _INR(0,1) | _OUT(0), 0, block, &reason);
      _swix (OS_ReadMonotonicTime, _OUT(0), &t);
    }
  while (t - t0 < 100);
  int ok = r->step == 7 && r->err == 0;
  printf ("case %d, %s: %d repaired; step %d%s; Wimp_Initialise's error &%X;"
	  " active object &%X at first, &%X then;"
	  " slot end &%X before, &%X after; &8000 %s before, %s after%s%s: %s\n",
	  k, what[k], r->faults, r->step & 0xFF,
	  r->step & 0x100 ? " and then an error: " : "", r->err,
	  r->cao_start, r->cao_faulted, r->size_before, r->size_after,
	  r->valid_before ? "there" : "NOT there",
	  r->step < 4 || r->valid_after ? "there" : "NOT there",
	  r->step & 0x100 ? "; " : "",
	  r->step & 0x100 ? (char *) &r->errbuf[2] : "",
	  ok ? "ok" : "WRONG");
  if (e)
    printf ("  Wimp_StartTask: %s\n", e->errmess);
  fflush (stdout);
  /* The block is left if the child never got to its end.  */
  if (ok || (r->step & 0x100))
    _swix (OS_Module, _IN(0) | _IN(2), 7, r);
  return !ok;
}

int
main (int argc, char **argv)
{
  if (argc == 4 && strcmp (argv[1], "child") == 0)
    return child (atoi (argv[2]),
		  (struct report *) strtoul (argv[3], NULL, 16));
  if (argc == 2 && strcmp (argv[1], "safe") == 0)
    return safe ();
  char self[256];
  const char *cmd;
  int zero = 0, handle, bad = 0;
  /* This program as RISC OS was asked for it.  */
  _swix (0x10 /* OS_GetEnv */, _OUT(0), &cmd);
  snprintf (self, sizeof self, "%.*s", (int) strcspn (cmd, " "), cmd);
  _kernel_oserror *e = _swix (0x400C0 /* Wimp_Initialise */,
			      _INR(0,3) | _OUT(1), 310, 0x4B534154,
			      "UnixLib start tests", &zero, &handle);
  if (e)
    {
      printf ("Wimp_Initialise: %s\nFAIL\n", e->errmess);
      return 1;
    }
  for (int k = 0; k < NCASES; k++)
    if (argc < 2 ? k != 7 : atoi (argv[1]) == k)
      bad += one_case (k, self);
  printf ("starttest: %s\n", bad ? "FAIL" : "PASS");
  _swix (0x400DD, _INR(0,1), handle, 0x4B534154);
  return bad;
}
