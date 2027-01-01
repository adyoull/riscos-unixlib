@ Signal exception handling
@ Copyright (c) 2002-2014 UnixLib Developers
@ Copyright (c) 2026 Andrew Youll.

@ This file handles all the hairy exceptions that can occur when a
@ program runs. This includes hardware exceptions like data abort and
@ software exceptions like errors. It also handles callbacks, which are
@ used to raise some exceptions and by timers.
@
@ The code is written for compactness rather than speed since it is
@ executed under exceptional circumstances. This means we branch more
@ to common code rather than having long sequences of conditionally
@ executed instructions.

#include "internal/asm_dec.s"

#ifndef PIC
	.weak	_DYNAMIC		@ 2026: defined only in a dynamically linked program
#endif

	@ Exception handlers: store the USR sp and lr at [lr] and [lr, #4],
	@ and (WITH_PSR) the SPSR at [lr, #12]. a1-ip are free (already
	@ stored). LIT is a literal holding __ul_global's address (or its GOT
	@ offset). On RISC OS for Linux this goes through its HAL (pvops.s).
	.macro	STORE_USR_BANKED lit, with_psr
	PIC_LOAD a3
	LDR	a2, \lit
 PICEQ "LDR	a2, [a3, a2]"
	LDR	a2, [a2, #GBL_PVOPS]
	TEQ	a2, #0
	BNE	.Lsub_pv\@
	STMIA	lr, {sp, lr}^		@ store banked registers
	.if \with_psr
	MRS	a1, SPSR
	.endif
	B	.Lsub_done\@
.Lsub_pv\@:
	MOV	ip, a2
	MOV	a4, lr
	MOV	a2, lr
	PV_CALL	ip, PV_STOREUSR
	.if \with_psr
	PV_CALL	ip, PV_GETSPSR
	.endif
	MOV	lr, a4
.Lsub_done\@:
	.if \with_psr
	STR	a1, [lr, #4*3]
	.endif
	.endm

	@ 2026: interval timers. In: a1 = tv_sec, a2 = tv_usec (< 1000000)
	@ of it_interval. Out: a1 = that in centiseconds, the microseconds
	@ rounded up as time/setitmr.c does for the first expiry; a2, a3
	@ corrupted. tv_usec used to be added as if it were centiseconds, so
	@ a 100 ms interval repeated every 100001 cs (about 17 minutes); whole
	@ seconds were right and give the same value as before. No divide
	@ instruction before ARMv7: (x * 0xD1B71759) >> 45 is x / 10000 for
	@ x up to 1009998 (checked).
	@ ARMv3 (ARM610/710) has no UMULL: there, subtract 10000 at most 100
	@ times instead.
	.macro	ITIMER_CS
	STMFD	sp!, {a4}
	ADD	a2, a2, #9984		@ + 9999, to round up
	ADD	a2, a2, #15
#if __ARM_ARCH__ >= 4
	MOV	a4, #0xD1000000
	ORR	a4, a4, #0x00B70000
	ORR	a4, a4, #0x00001700
	ORR	a4, a4, #0x00000059
	UMULL	a3, a4, a2, a4
	MOV	a2, a4, LSR #13		@ (tv_usec + 9999) / 10000
#else
	MOV	a4, #0x2700
	ORR	a4, a4, #0x10		@ 10000
	MOV	a3, #0
.Litimer_cs\@:
	CMP	a2, a4
	SUBCS	a2, a2, a4
	ADDCS	a3, a3, #1
	BCS	.Litimer_cs\@
	MOV	a2, a3			@ (tv_usec + 9999) / 10000
#endif
	LDMFD	sp!, {a4}
	MOV	a3, #100
	MLA	a1, a3, a1, a2
	.endm

	.syntax unified
	.text

@-----------------------------------------------------------------------
@ static void __raise (int signo)
@
@ On entry:
@	a1 = signal number
@	v4 set to GOT pointer by caller if compiled for shared library
@ On exit:
@	All registers preserved
@ Use:
@	Change to USR mode and raise a signal while preserving all registers,
@	providing the signal number is non-zero. We can't make any assumptions
@	about the state of the USR mode stack, so set up our own.
@	This can only be called in SVC mode.

	NAME	__raise
__raise:
	TEQ	a1, #0
	MOVEQ	pc, lr

	@ Saves LR_SVC.
	STMFD	sp!, {lr}
	@ Saves all USR registers on the SP_SVC stack.
	SUB	sp, sp, #15*4
	STMIA	sp, {a1, a2, a3, a4, v1, v2, v3, v4, v5, v6, sl, fp, ip}
	LDR	ip, .L0	@=__ul_global
 PICEQ "LDR	ip, [v4, ip]"
	LDR	ip, [ip, #GBL_PVOPS]
	TEQ	ip, #0
	ADDEQ	lr, sp, #13*4
	STMIAEQ	lr, {sp, lr}^
	MOVEQ	a1, a1
	BEQ	1f
	@ RISC OS for Linux: the USR sp and lr are in its virtual bank.
	ADD	a2, sp, #13*4
	PV_CALL	ip, PV_STOREUSR
	LDR	a2, [sp, #4]
1:	LDR	ip, [sp, #12*4]

	MOV	v1, a1
	LDR	a1, .L0	@=__ul_global
 PICEQ "LDR	a1, [v4, a1]"
	LDR	a1, [a1, #GBL_PVOPS]
	TEQ	a1, #0
	BEQ	1f
	PV_CHGMODE a1, SVC_Mode+IFlag	@ (P173, as __h_error)
1:
	BL	__setup_signalhandler_stack

	BL	__pthread_disable_ints

	@ Drop into USR mode and raise the signal
	LDR	a2, .L0	@=__ul_global
 PICEQ "LDR	a2, [v4, a2]"
	LDR	a2, [a2, #GBL_PVOPS]
	CHGMODE_PV a2, USR_Mode, a2
	MOV	a2, v1
	MOV	a1, #0
	BL	__unixlib_raise_signal
	@ Return to SVC mode.
	SWI	XOS_EnterOS

	BL	__pthread_enable_ints

	LDR	a2, .L0	@=__ul_global
 PICEQ "LDR	a2, [v4, a2]"
	LDR	a1, [a2, #GBL_EXECUTING_SIGNALHANDLER]
	SUB	a1, a1, #1
	STR	a1, [a2, #GBL_EXECUTING_SIGNALHANDLER]

	CLEAR_EXCLUSIVE		@ (P200) the signal handler's LDREX, perhaps

	@ Restores all USR registers from the SP_SVC stack.
	LDR	a1, [a2, #GBL_PVOPS]
	TEQ	a1, #0
	LDMIAEQ	sp, {a1, a2, a3, a4, v1, v2, v3, v4, v5, v6, sl, fp, ip, sp, lr}^
	BEQ	1f
	@ RISC OS for Linux: through its HAL (pvops.s).
	MOV	ip, a1
	ADD	a2, sp, #13*4
	PV_CALL	ip, PV_LOADUSR
	LDMIA	sp, {a1, a2, a3, a4, v1, v2, v3, v4, v5, v6, sl, fp, ip}
1:	MOV	a1, a1
	ADD	sp, sp, #15*4
	LDMIA	sp!, {pc}
.L0:
	WORD	__ul_global
	DECLARE_FUNCTION __raise

@-----------------------------------------------------------------------
@ The hardware exception handlers (PRM 1-111).
@
@ We are interested in some hardware exceptions and convert them into
@ software signals which are propagated back to the program via raise().
@ The hardware exceptions of interest are:
@
@	Undefined instruction		raise (SIGILL)
@	Prefetch abort			raise (SIGSEGV)
@	Data abort			raise (SIGSEGV)
@	Address exception		raise (SIGBUS)
@
@ These handlers branch to the common callback handler code after saving
@ the exception PC (from R14) in the callback register save area,
@ putting the signal number in R14, changing to USR mode and then
@ raising the appropriate signal. The old code used to save all the
@ registers in the callback register save area, but we do not do that
@ since it is unnecessary.
@ The handlers will not be switched out by the pthread scheduler whilst
@ they remain in SVC/IRQ mode (as callbacks only occur when in USR mode)

@-----------------------------------------------------------------------
@ Undefined instruction handler
@ Entered in SVC26 mode (26 bit system) or UND32 mode (32 bit system).
@ On entry:
@	lr = address of instruction 1 word after the undefined instruction.
@
	.global	__h_sigill
	NAME	__h_sigill
__h_sigill:
	STMFD	sp!, {r7, r8}

	PIC_LOAD r7

	LDR	r8, .L2			@__ul_global
 PICEQ "LDR	r8, [r7, r8]"
	LDR	r8, [r8, #GBL_PTH_CALLEVERY_RMA]

	STR	lr, [r8, #(15 * 4)]
	MOV	lr, r8

	MOV	r8, #SIGILL
	STR	r8, [lr, #PTHREAD_CALLEVERY_CALLBACK_A1]

	LDMFD	sp!, {r7, r8}

	STMIA	lr!, {a1-ip}		@ store non-banked registers
#ifdef __ARM_EABI__
	STORE_USR_BANKED .L2, 1
#else
	STMIA	lr, {sp, lr}^		@ store banked registers
	TEQ	pc, pc			@ store CPSR at time of exception
	LDRNE	a1, [lr, #4*2]
	MRSEQ	a1, SPSR
	STR	a1, [lr, #4*3]
#endif

	B	__h_cback_common
.L2:
	WORD	__ul_global
	DECLARE_FUNCTION __h_sigill

@-----------------------------------------------------------------------
@ Address exception handler
@ Entered in SVC26 mode
@ On entry:
@	lr = address of instruction 1 word after the address exception.
@
	.global	__h_sigbus
	NAME	__h_sigbus
__h_sigbus:
	STMFD	sp!, {r7, r8}

	PIC_LOAD r7

	LDR	r8, .L3			@__ul_global
 PICEQ "LDR	r8, [r7, r8]"
	LDR	r8, [r8, #GBL_PTH_CALLEVERY_RMA]

	STR	lr, [r8, #(15 * 4)]
	MOV	lr, r8

	MOV	r8, #SIGBUS
	STR	r8, [lr, #PTHREAD_CALLEVERY_CALLBACK_A1]

	LDMFD	sp!, {r7, r8}

	STMIA	lr!, {a1-ip}		@ store non-banked registers
	STMIA	lr, {sp, lr}^		@ store banked registers
	@ No need to save CPSR because an address exception can only
	@ happen in 26 bit mode and then CPSR is nothing more than
	@ flags from pc.

	B	__h_cback_common
.L3:
	WORD	__ul_global
	DECLARE_FUNCTION __h_sigbus

@-----------------------------------------------------------------------
@ Prefetch abort handler
@ Entered in SVC26 mode (26 bit system) or ABT32 (32 bit system).
@ On entry:
@	lr = address of instruction 1 word after the aborted instruction.
@
	.global	__h_sigsegv0
	NAME	__h_sigsegv0
__h_sigsegv0:
	STMFD	sp!, {r7, r8}

	PIC_LOAD r7

	LDR	r8, .L4			@__ul_global
 PICEQ "LDR	r8, [r7, r8]"
	LDR	r8, [r8, #GBL_PTH_CALLEVERY_RMA]
	STR	lr, [r8, #(15 * 4)]
	MOV	lr, r8

	MOV	r8, #SIGSEGV
	STR	r8, [lr, #PTHREAD_CALLEVERY_CALLBACK_A1]

	LDMFD	sp!, {r7, r8}

	STMIA	lr!, {a1-ip}		@ store non-banked registers
#ifdef __ARM_EABI__
	STORE_USR_BANKED .L4, 1
#else
	STMIA	lr, {sp, lr}^		@ store banked registers
	TEQ	pc, pc			@ store CPSR at time of exception
	LDRNE	a1, [lr, #4*2]
	MRSEQ	a1, SPSR
	STR	a1, [lr, #4*3]
#endif

	B	__h_cback_common
.L4:
	WORD	__ul_global
	DECLARE_FUNCTION __h_sigsegv0

@-----------------------------------------------------------------------
@ Data abort handler
@ Entered in SVC26 mode (26 bit system) or ABT32 (32 bit system).
@ On entry:
@	lr = address of instruction 2 words after the aborted instruction.
@
@ We could try and be extremely clever and work out the cause of the
@ data abort and fixup the possibly modified base register. However, it
@ is really of dubious value and certainly a lot of effort for something
@ unlikely to be noticed by the user. Note, to fixup the base register
@ we need to:
@
@   . know whether the ARM is configured to early or late aborts. This
@     requires determing the processor type (trickier with ARM 2) and
@     then using something like a co-processor instruction.
@
@   . decode the instruction and determine what, if any, fixup to the
@     base register is required.
@
@   . protect against a nested data abort.
@
@   . possibly handle a SVC mode data abort.
@
@   . update this code whenever a new ARM standard is released.
@
@   . do the bits I've forgotten about.
@
@ It's all rather pointless since RISC OS is not a virtual memory OS and
@ the OS should be fixing up the base register before calling us. Further,
@ other than printing out the correct value for the base register, we
@ cannot continue executing the program, so the signal handler is not
@ expected to return.
@ Finally, the SCL does not bother, so why should we ?
	.global	__h_sigsegv1
	NAME	__h_sigsegv1
__h_sigsegv1:
	STMFD	sp!, {r7, r8}

	PIC_LOAD r7

	LDR	r8, .L5			@__ul_global
 PICEQ "LDR	r8, [r7, r8]"
	LDR	r8, [r8, #GBL_PTH_CALLEVERY_RMA]

	STR	lr, [r8, #(15 * 4)]
	MOV	lr, r8

	MOV	r8, #SIGSEGV
	ORR	r8, r8, #0x10000	@ 2026 (P87): a data abort (post.c)
	STR	r8, [lr, #PTHREAD_CALLEVERY_CALLBACK_A1]

	LDMFD	sp!, {r7, r8}

	STMIA	lr!, {a1-ip}		@ store non-banked registers
#ifdef __ARM_EABI__
	STORE_USR_BANKED .L5, 1
#else
	STMIA	lr, {sp, lr}^		@ store banked registers
	TEQ	pc, pc			@ store CPSR at time of exception
	LDRNE	a1, [lr, #4*2]
	MRSEQ	a1, SPSR
	STR	a1, [lr, #4*3]
#endif

	B	__h_cback_common
.L5:
	WORD	__ul_global
	DECLARE_FUNCTION __h_sigsegv1

@-----------------------------------------------------------------------
@ The software handlers (PRM 1-288).
@
@ We are interested in some software exceptions and convert them into
@ software signals which are propagated back to the program via raise().
@ Some software exceptions require that the raise() call is via a
@ callback, because the exception occurs in non USR mode.
@ The software exceptions of interest are:
@
@	Error		raise (SIGOSERROR, SIGEMT, SIGFPE)
@	Escape		raise (SIGINT)
@	Event		on Internet event, raise (SIGIO, SIGURG, SIGPIPE)
@	Exit		see sys/_syslib.s
@	Unused SWI	raise (SIGSYS)
@	UpCall		restore handlers on UpCall 256
@	CallBack	raise a deferred signal
@


@-----------------------------------------------------------------------
@ Error handler (1-289).
@ Entered in USR26 mode (26 bit system) or USR32 (32 bit system).
@ On entry:
@	__ul_errbuf = pointer to [pc, error number, zero terminated error string]
@	a1 = RMA block ptr which includes Unixlib GOT, otherwise 0
@ On exit:
@	Undefined.
@
@ Set UnixLib's errno to EOPSYS and raise one of SIGOSERROR, SIGFPE
@ or SIGEMT.
@
@ Decode the error number and raise an appropriate signal.
@ PRM 1-43 states that bit 31, if set, implies that the error was
@ a serious error, usually a hardware exception or a floating point
@ exception, from which it was not possible to sensibly return
@ with V set. In such cases different error ranges are used:
@
@	0x80000000 - &800000FF		Machine exceptions
@	0x80000100 - &800001FF		CoProcessor exceptions
@	0x80000200 - &800002FF		Floating Point exceptions
@	0x80000300 - &800003FF		Econet exceptions
@	0x80000600 - &800006FF		VFP exceptions
@
@ For these classes of exceptions, we map Floating Point & VFP exceptions
@ to SIGFPE and all others to SIGEMT.
@ For non-serious errors, bit 31 = 0, raise SIGOSERROR.
@

	.global	__h_error
	NAME	UnixLibErrorHandler
__h_error:
	MOV	v1, fp	@ Save some USR regs. There is no guarantee that these
	MOV	v2, sp	@ contain anything of use, but they seem to be the USR
	MOV	v3, lr	@ regs at the time of the error.

 PICEQ "LDR	v6, [a1, #PTHREAD_CALLEVERY_RMA_GOT_PTR]"	@ Set up the PIC register

	@ Change to SVC26/SVC32 mode so we don't get any
	@ callbacks while we are setting up the stack
	@ 2026 (P170): RISC OS runs a waiting callback as it enters this
	@ handler; from __h_error to this SWI __h_cback doesn't switch
	@ threads.
.Lh_error_svc:
	SWI	XOS_EnterOS

	LDR	a1, .L6	@=__ul_global
 PICEQ "LDR	a1, [v6, a1]"
	LDR	a1, [a1, #GBL_PTH_SYSTEM_RUNNING]
	TEQ	a1, #0
	BLNE	__pthread_disable_ints

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
	@ 2026 (P184, from Strada; cause found by Multicore): RISC OS made
	@ this handler's address the currently active object as it came
	@ here (OS_ChangeEnvironment 15).  If the program carries on after
	@ the error (a repaired fault, a siglongjmp) nothing put it back.
	@ With this code outside the program's slot (in a dynamic area),
	@ Wimp_Initialise then took the slot for unused and gave it back,
	@ with no error: the program had no memory, and the desktop died.
	@ So put back what it was as the program started.
	LDR	a2, .L6cao		@ =__calling_environment
 PICEQ "LDR	a2, [v6, a2]"
	LDR	a2, [a2, #15*3*4]
	TEQ	a2, #0			@ (0 would only read it)
	MOVNE	a1, #15
	MOVNE	a3, #0
	MOVNE	a4, #0
	SWINE	XOS_ChangeEnvironment
#endif

	@ 2026 (P173): on RISC OS on Linux only, IRQs off until USR mode:
	@ pv_setup_stack uses the signal handler stack in SVC mode for a
	@ moment: an interrupt there ran module code on it, and ShareFS,
	@ which finds its workspace from the SVC sp, aborted.
	LDR	a1, .L6	@=__ul_global
 PICEQ "LDR	a1, [v6, a1]"
	LDR	a1, [a1, #GBL_PVOPS]
	TEQ	a1, #0
	BEQ	1f
	PV_CHGMODE a1, SVC_Mode+IFlag
1:
	BL	__setup_signalhandler_stack
	LDR	a1, .L6	@=__ul_global
 PICEQ "LDR	a1, [v6, a1]"
	LDR	a1, [a1, #GBL_PVOPS]
	CHGMODE_PV a1, USR_Mode, a1	@ Back to USR mode now we have a stack

#ifdef __ARM_EABI__
	STMFD	sp!, {v1, v3}
	ADD	fp, sp, #4
#else
	ADR	v4, __h_error + 4*3	@ Point at handler name for backtrace
	STMFD	sp!, {v1, v2, v3, v4}	@ Setup an APCS-32 stack frame so we
	ADD	fp, sp, #4*3		@ can get a proper stack backtrace in
					@ case anything goes horribly wrong.
#endif

	LDR	v1, .L6+4	@=__ul_callbackfp
 PICEQ "LDR	v1, [v6, v1]"		@ We don't have a r0-r15, CPSR
	MOV	a1, #0			@ snapshot on our sp stack.
	STR	a1, [v1]

	@ Set errno to EOPSYS
	MOV	a2, #EOPSYS
	__set_errno	a2, a1, v6

	@ Copy error buffer into thread specific storage
	LDR	v1, .L6+12	@=__pthread_running_thread
 PICEQ "LDR	v1, [v6, v1]"
	LDR	v1, [v1]
	ADD	a1, v1, #__PTHREAD_ERRBUF_OFFSET
	LDR	a2, .L6+8	@=__ul_errbuf_errblock
 PICEQ "LDR	a2, [v6, a2]"
#ifdef __ARM_EABI__
	MOV	a3, #256
#else
	MOV	a3, #__ul_errbuf__size
#endif
	BL	memcpy

	@ Mark the error buffer as valid.
	MOV	a2, #1
	STRB	a2, [v1, #__PTHREAD_ERRBUF_VALID_OFFSET]

	@ Check bit 31 of the error number.  If it is set, then it
	@ indicates a serious error, usually a hardware exception e.g.
	@ a page-fault or a floating point exception.
	LDR	a3, [v1, #__PTHREAD_ERRBUF_OFFSET]
	TST	a3, #0x80000000
	BNE	unrecoverable_error

	@ Bit 31 was not set so raise a RISC OS error.
	MOV	a2, #SIGOSERROR
	MOV	a1, #0
	BL	__unixlib_raise_signal

	MOV	a1, #EXIT_FAILURE
	B	exit	@ There is nowhere to go if the signal handler returns
.L6:
	WORD	__ul_global
	WORD	__ul_callbackfp
	WORD	__ul_errbuf_errblock
	WORD	__pthread_running_thread

unrecoverable_error:
	@ Bit 31-was set, therefore it was a hardware error.

	@ 2026 (P87, the OpenJDK port): an undefined instruction, prefetch
	@ abort or data abort (&80000000-&80000002) is SIGILL or SIGSEGV
	@ with the registers at the exception (signal/post.c); the handler
	@ may carry on elsewhere.  Back here only if it didn't.
	LDR	a1, [v1, #__PTHREAD_ERRBUF_OFFSET]
	BIC	a2, a1, #0x80000000
	CMP	a2, #2
	BHI	.Lnot_machine_exc
	BL	__ul_exception_from_error
	MOV	a1, #EXIT_FAILURE
	B	exit
.Lnot_machine_exc:
	LDR	a3, [v1, #__PTHREAD_ERRBUF_OFFSET]

#if !defined(__SOFTFP__)
	@ Test the type of hardware error.  We currently aren't doing
	@ much other than saying it was a Floating Point Exception
	@ or something else.
	@ FIXME: for compatability with ISO C99 we should decode the FP
	@ exception more accurately.
	BIC	a3, a3, #0x80000000
	MOV	a3, a3, LSR #8
	AND	a3, a3, #0xFF
#  if defined(__VFP_FP__)
	CMP	a3, #0x06
#  else
	CMP	a3, #0x02
#  endif
	MOVNE	a2, #SIGEMT	@  A RISC OS exception.
	BNE	non_fp_exception

	@ Store FP registers.
	LDR	v2, .L18	@=__ul_fp_registers
 PICEQ "LDR	v2, [v4, v2]"

#  if defined(__VFP_FP__)
	@ When a VFP exception occurs, the context which caused the exception
	@ will be left inactive. Find which context it was.
	MOV	a1, #2
	SWI	VFPSupport_ExceptionDump
	MOV	lr, a2		@ Remember the context ID
	@ We want to reactivate the context so that the signal handler can
	@ use FP. However the FPEXC & FPINST registers will be in their
	@ original state, so if we reactivate the context straight away we'll
	@ most likely trigger another exception on the next FP instruction.
	@ FPEXC can only be modified when in privileged modes, so use
	@ VFPSupport_ExamineContext to access the saved value. We'll also
	@ pull out all the other registers via the same mechanism.
	MOV	a1, a2
	MOV	a2, #1
	SWI	VFPSupport_ExamineContext
	@ a2 = register count
	@ a4 = dump descriptor block
	MOV	a1, lr
	CMP	a2, #32
	MOVHI	a2, #32		@ We only have space for 32 registers
	MOV	a2, a2, LSL #3	@ Convert to byte count
	@ Walk the descriptor block
.L15:
	LDRSH	lr, [a4], #2
	CMP	lr, #-1
	BEQ	.L16
	LDRH	a3, [a4], #2
	CMP	lr, #0		@ FPSCR offset
	LDREQ	lr, [a1, a3]
	STREQ	lr, [v2]	@ Store in our register dump
	BEQ	.L15
	CMP	lr, #1		@ FPEXC offset
	MOVEQ	lr, #0x40000000	@ Reset FPEXC to default state
	STREQ	lr, [a1, a3]
	BEQ	.L15
	CMP	lr, #5		@ Register dump offset
	BNE	.L15
	ADD	a3, a1, a3
	ADD	a3, a3, a2
.L17:
	LDR	lr, [a3, #-4]!
	STR	lr, [v2, a2]	@ n.b. extra +4 offset to skip FPSCR
	SUBS	a2, a2, #4
	BNE	.L17
	B	.L15 
.L16:
	@ Now we can reactivate the context
	MOV	a2, #1
	SWI	VFPSupport_ChangeContext
#  else
	RFS	a2		@ Read FP status register
	STR	a2, [v2], #4
	BIC	a3, a3, #0xFF<<16@ Disable all exceptions to prevent the
	WFS	a3		@ signal handler triggering another exception

	@ We can't use SFM because we really want to write double
	@ values.
	STFD	f0, [v2], #8
	STFD	f1, [v2], #8
	STFD	f2, [v2], #8
	STFD	f3, [v2], #8
	STFD	f4, [v2], #8
	STFD	f5, [v2], #8
	STFD	f6, [v2], #8
	STFD	f7, [v2], #8

	WFS	a2		@ Restore FPE status
#  endif

	MOV	a2, #SIGFPE	@  A floating point exception

non_fp_exception:
#else
	MOV	a2, #SIGEMT	@  A RISC OS exception.
#endif
	MOV	a1, #0
	BL	__unixlib_raise_signal

	MOV	a1, #EXIT_FAILURE
	B	exit	@ There is nowhere to go if the signal handler returns
#ifndef __SOFTFP__
.L18:
	WORD	__ul_fp_registers
#endif
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
.L6cao:
	WORD	__calling_environment	@ 2026 (P184)
#endif
	DECLARE_FUNCTION __h_error

@-----------------------------------------------------------------------
@ Escape handler (1-290).
@ Entered in IRQ mode (FIXME: is this *really* correct ?) (26 bit system)
@ or SVC32 (32 bit system).
@ On entry:
@	r11/fp = bit 6 set, implies escape condition.
@	r12/ip = pointer to workspace, if set up - should never be 1.
@	r13/sp = a full, descending stack pointer
@ On exit:
@	ip = 1 means set callback flag
@	All other registers preserved
@
@ This handler is called when an Escape condition is detected.
@ Be quick by just clearing the escape flag and setting a callback,
@ by setting r12 = 1 on exit, to raise SIGINT.
@ FIXME. What action must we take to guard against recursive escapes and
@ race conditions ?
@
@ r12 = Fast access RMA block
	.global	__h_sigint
	NAME	__h_sigint
__h_sigint:
	STMFD	sp!, {r0, lr}

	@ Entered in IRQ mode. Be quick by just clearing the escape
	@ flag and setting a callback.
	TST	r11, #64		@ bit 6
	MOVNE	r0, #SIGINT
	STRNE	r0, [ip, #PTHREAD_CALLEVERY_CALLBACK_A1]

	@ Set the escape condition flag
	LDR	r0, [ip, #PTHREAD_CALLEVERY_CALLBACK_FLAG]
	ORRNE	r0, r0, #1		@ set CallBack
	BICEQ	r0, r0, #1		@ clear CallBack
	STR	r0, [ip, #PTHREAD_CALLEVERY_CALLBACK_FLAG]	@ set/clear __cbflg bit 0

	MOVEQ	ip, #0
	MOVNE	ip, #1
	LDMFD	sp!, {r0, pc}
	DECLARE_FUNCTION __h_sigint

@-----------------------------------------------------------------------
@ Event handler (1-290).
@ Entered in either SVC26 *or* IRQ26 mode (26 bit system), or SVC32 *or*
@ IRQ32 (32 bit system), called from EventV.
@ On entry:
@	a1 = event reason code
@	a2... parameters according to event code
@	ip = pointer to workspace, if set up - should never be 1
@	sp = full descending stack
@ On exit:
@	ip = 1 means set the callback flag
@	All other registers undefined
@
@ We catch Internet events and decode the sub-event into a signal which
@ is raised via a callback to the user program.
@ All other events are ignored.
@
@ r12 = Fast access RMA block

.set	Internet_Event, 19

	.global	__h_event
	NAME	__h_event
__h_event:
	@ Check for the event 'Internet event'.
	TEQ	a1, #Internet_Event
	MOVNE	pc, lr

	@ Convert the internet event into a suitable signal for raising
	TEQ	a2, #1		@ Out-of-band data has arrived
	MOVNE	pc, lr

	@ Set the internet event flag
	LDR	a1, [ip, #PTHREAD_CALLEVERY_CALLBACK_FLAG]
	ORR	a1, a1, #2
	STR	a1, [ip, #PTHREAD_CALLEVERY_CALLBACK_FLAG]

	MOV	a1, #SIGURG
	STR	a1, [ip, #PTHREAD_CALLEVERY_CALLBACK_A1]

	MOV	ip, #1		@ CallBack set if R12 = 1
	MOV	pc, lr
	DECLARE_FUNCTION __h_event

@-----------------------------------------------------------------------
@ Unused SWI handler (1-291).
@ Entered in SVC mode, IRQ state is same state as caller (so undefined).
@ Called from UKSWIV (1-95).
@ On entry:
@	r11/fp = SWI number (Bit 17 (the X bit) clear)
@	r12/ip = Fast access RMA block
@	r13/sp = SVC stack pointer
@	r14/lr = return address in the kernel with NZCVIF flags the
@                same as the callers (except V clear) (26 bit system) or
@                return address in the kernel (32 bit system).
@       PSR flags undefined (except I+F as caller)
@ On exit:
@	r10/sl, r11/fp, r12/ip can be corrupted.
@	No other details known.
@
@ raise SIGSYS via callback.
@ Should return a `No such SWI' error ?
@
	.global	__h_sigsys
	NAME	__h_sigsys
__h_sigsys:
	@ Callback registers are stored at the beginning of the fast access block pointed to by ip.
	STR	lr, [ip, #15 * 4]
	MOV	lr, ip			@ lr = callback register block

	STMIA	lr!, {a1-ip}		@ store non-banked registers
	STORE_USR_BANKED .L8, 0
	MOV	a1, #0			@ No meaningful CPSR so null it.
	STR	a1, [lr, #4*3]

	SUB	ip, lr, #13*4		@ the block again (STORE_USR_BANKED used ip)
	MOV	a1, #SIGSYS
	STR	a1, [ip, #PTHREAD_CALLEVERY_CALLBACK_A1]

	B	__h_cback_common
.L8:
	WORD	__ul_global
	DECLARE_FUNCTION __h_sigsys

@-----------------------------------------------------------------------
@ Upcall handler (1-291).
@ Entered in SVC mode, called from UpCallV.
@ On entry:
@	r12/ip = pointer to workspace
@ On exit:
@	All registers preserved
@
@ When UpCall_NewApplication is received, then all handlers should be
@ restored to their original values and return to caller, preserving
@ registers.
@
@ SUL calls __env_riscos_and_wimpslot directly

@-----------------------------------------------------------------------
@ CallBack handler.
@ Entered in SVC26 or IRQ26 mode (26 bit system) or SVC32 (32 bit system),
@ IRQs disabled.
@ __h_cback_commom is called directly from other handlers.
@ On entry:
@	r12/ip = Fast access RMA block ptr, callback regs first thing in block
@
@ On exit:
@	All registers should be loaded from the register save area
@
	.global	__h_cback
	NAME	__h_cback
__h_cback:
	@ Check that the return PC value is within our codespace.  For non
	@ shared builds we check if PC value is in the wimpslot.  For shared
	@ builds we don't check if PC is valid.
	@ If it isn't, then we don't want to do a context switch
	@ so return straight away.
	LDR	a1, [ip, #PTHREAD_CALLEVERY_CALLBACK_REGS + 15 * 4]	@ retrieve PC

#ifndef __ARM_EABI__
	TEQ	pc, pc
	BICNE	a1, a1, #0xfc000003
#endif

	MOV	lr, ip
 PICEQ "LDR	r11, [ip, #PTHREAD_CALLEVERY_RMA_GOT_PTR]"
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
	@ 2026: count the callbacks (__ul_cb_stats[0], for tests).
	LDR	a3, .L9e		@ =__ul_cb_stats
 PICEQ "LDR	a3, [r11, a3]"
	LDR	a4, [a3]
	ADD	a4, a4, #1
	STR	a4, [a3]
	@ 2026 (P128): with UnixLib$CtxCheck, copy the callback register
	@ block as the kernel wrote it (__ul_ctx_dbg[7..23]); the paths
	@ that use it compare it first (a1 = the pc, kept).
	LDR	a3, .L9c		@ =__ul_ctx_dbg
 PICEQ "LDR	a3, [r11, a3]"
	LDR	a2, [a3]
	TEQ	a2, #0
	BEQ	72f
	ADD	v1, a3, #28
	MOV	a4, #0
71:	LDR	a2, [ip, a4, LSL #2]
	STR	a2, [v1, a4, LSL #2]
	ADD	a4, a4, #1
	CMP	a4, #17
	BLO	71b
	MOV	a2, #1
	STR	a2, [a3, #4]		@ the copy is valid
72:
#endif
	LDR	a3, .L9			@=__ul_memory
 PICEQ "LDR	a3, [r11, a3]"
	LDR	a2, [a3, #MEM_ROBASE]
	CMP	a1, a2
	BLO	return_quickly

	@ When using shared libraries, the PC can be higher than the
	@ application limit.
	@ 2026: so can a dynamically linked program using the static library
	@ (shared libraries' code is in SOManager's area): skip the check
	@ when _DYNAMIC is defined, as in the shared library.
#ifndef PIC
	LDR	a2, .L9+12		@ =_DYNAMIC (0 in a static program)
	TEQ	a2, #0
	BNE	0f
	LDR	a2, [a3, #MEM_APPSPACE_LIMIT]
	CMP	a1, a2
	BHI	return_quickly
0:
#endif

	LDR	a1, [ip, #PTHREAD_CALLEVERY_CALLBACK_FLAG]
	TST	a1, #3			@ Check escape and internet flags
	BNE	__h_cback_common

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
	@ 2026 (P170, found with the OpenJDK port's report): not at the start
	@ of the error handler, before it holds the switcher off.  RISC OS
	@ keeps one exception dump and one error block: another thread's fault
	@ in the meantime replaced them, and this one carried on with the
	@ other's registers, on its stack.  A tick that comes while RISC OS
	@ handles the abort always lands here.  (P161 switches later.)
	LDR	a1, [ip, #PTHREAD_CALLEVERY_CALLBACK_REGS + 15 * 4]
	LDR	a2, .L9f
.Lh_cback_rel:
	ADD	a2, pc, a2		@ __h_error
	SUB	a2, a1, a2
	CMP	a2, #.Lh_error_svc - __h_error
	BLS	return_quickly
#endif

	LDR	a3, .L9+4		@ __ul_global
 PICEQ "LDR	a3, [r11, a3]"
	LDR	a1, [a3, #GBL_PTH_SYSTEM_RUNNING]
	TEQ	a1, #0
	BNE	__pthread_callback
	B	__h_cback_common

return_quickly:
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
	@ 2026: count them, and note the pc (__ul_cb_stats[1], [3]).
	LDR	a2, .L9e		@ =__ul_cb_stats
 PICEQ "LDR	a2, [r11, a2]"
	LDR	a4, [a2, #4]
	ADD	a4, a4, #1
	STR	a4, [a2, #4]
	STR	a1, [a2, #12]
#endif
	@ 2026 (P58, from riscos-unixlib-web W40): a profile is being made
	@ (pthread/context.c): note the pc (a1 here on both ways in), which
	@ no switch will sample.  a2-a4 are reloaded from the block below.
	LDR	a3, .L9b		@=__pthread_prof_ring
 PICEQ "LDR	a3, [r11, a3]"
	LDR	a2, [a3, #0]		@ enabled
	TEQ	a2, #0
	BEQ	1f
	LDR	a2, [a3, #4]		@ head
	AND	a4, a2, #255
	ADD	a4, a3, a4, LSL #2
	STR	a1, [a4, #8]		@ pc[head & 255]
	ADD	a2, a2, #1
	STR	a2, [a3, #4]
1:
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
	@ (P128) The block must still be as the kernel wrote it.
	LDR	a3, .L9c		@ =__ul_ctx_dbg
 PICEQ "LDR	a3, [r11, a3]"
	LDR	a2, [a3, #4]
	TEQ	a2, #0
	BEQ	75f
	MOV	a2, #0
	STR	a2, [a3, #4]		@ used
	ADD	v1, a3, #28
	MOV	a4, #0
73:	LDR	a1, [ip, a4, LSL #2]
	LDR	a2, [v1, a4, LSL #2]
	TEQ	a1, a2
	BNE	74f
	ADD	a4, a4, #1
	CMP	a4, #17
	BLO	73b
	B	75f
74:	STR	a4, [a3, #12]		@ which word
	STR	a2, [a3, #16]		@ was
	STR	a1, [a3, #20]		@ now
	STR	ip, [a3, #24]		@ the block
	MOV	a1, #1
	STR	a1, [a3, #8]		@ found in the callback block
	LDR	a1, .L9d		@ =__ul_ctx_check_stop (ARM code)
 PICEQ "LDR	a1, [r11, a1]"
	STR	a1, [ip, #15*4]
	LDR	a1, [ip, #16*4]
	BIC	a1, a1, #0x20
	STR	a1, [ip, #16*4]
75:
#endif
	CLEAR_EXCLUSIVE		@ (P200)
	LDR	a3, .L9+4		@=__ul_global
 PICEQ "LDR	a3, [r11, a3]"
	LDR	a1, [a3, #GBL_PVOPS]
	TEQ	a1, #0
	BNE	pv_return_quickly
	MOV	lr, ip
	LDR	a1, [lr, #16*4]
	MSR	SPSR_cxsf, a1
	LDMIA	lr, {a1-lr}^
	MOV	a1, a1
	LDR	lr, [lr, #15*4]
	MOVS	pc, lr

	@ RISC OS for Linux: return through its HAL (pvops.s).
pv_return_quickly:
	MOV	a2, ip			@ r0-r15, CPSR at the block's start
	MOV	ip, a1
	LDR	a4, [a2, #16*4]
	MOV	a3, sp
	LDR	pc, [ip, #PV_LOADUSRREGS]
.L9:
	WORD	__ul_memory
	WORD	__ul_global
	WORD	__ul_callbackfp
#ifndef PIC
	WORD	_DYNAMIC		@ .L9+12 (2026; weak)
#endif
.L9b:
	WORD	__pthread_prof_ring	@ 2026 (P58)
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
.L9c:
	WORD	__ul_ctx_dbg		@ 2026 (P128)
.L9d:
	WORD	__ul_ctx_check_stop
.L9e:
	WORD	__ul_cb_stats		@ 2026
.L9f:
	.word	__h_error - (.Lh_cback_rel + 8)	@ (P170)
#endif

	@ This is the common entry point for many of the RISC OS exception
	@ handlers.  On entry, assume that all registers are corrupted.
__h_cback_common:
	PIC_LOAD v6
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
	@ (P128) This path doesn't restore from the block: forget the copy.
	LDR	a2, .L9c
 PICEQ "LDR	a2, [v6, a2]"
	MOV	a4, #0
	STR	a4, [a2, #4]
#endif

	LDR	a3, .L9+4		@=__ul_global
 PICEQ "LDR	a3, [v6, a3]"
	LDR	ip, [a3, #GBL_PTH_CALLEVERY_RMA]
	LDR	a1, [ip, #PTHREAD_CALLEVERY_RMA_WORKSEMAPHORE]
	ADD	a1, a1, #1
	STR	a1, [ip, #PTHREAD_CALLEVERY_RMA_WORKSEMAPHORE]

	BL	__setup_signalhandler_stack

	@ Back to USR mode now we have a stack, but with IRQs disabled.
	LDR	a1, [a3, #GBL_PVOPS]	@ a3 = __ul_global still
	CHGMODE_PV a1, USR_Mode+IFlag, a1

	@ The USR mode registers r0-r15 and CPSR are extracted from the
	@ callback register block while IRQs are disabled. The registers
	@ are then saved on the USR mode signal handler stack.
	ADD	a1, ip, #8 * 4		@ Copy R8-R15, R0-R7
	LDMIA	a1, {a2, a3, a4, v1, v2, v3, v4, v5}
	STMFD	sp!, {a2, a3, a4, v1, v2, v3, v4, v5}
	LDMDB	a1, {a2, a3, a4, v1, v2, v3, v4, v5}
	STMFD	sp!, {a2, a3, a4, v1, v2, v3, v4, v5}
	LDR	a2, [a1, #8*4]		@ Copy CPSR
	STMFD	sp!, {a2}
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
	@ 2026 (P170): where they are, for post.c: once IRQs are on, a waiting
	@ callback writes the block again.
	LDR	a2, .L9g		@ =__ul_cback_saved
 PICEQ "LDR	a2, [v6, a2]"
	LDR	v2, [a2]		@ put back below: this may be a SIGINT
	STR	sp, [a2]		@ that came just after a fault
#endif

	@ Check for an escape condition
	LDR	a1, [ip, #PTHREAD_CALLEVERY_CALLBACK_FLAG]
	TST	a1, #1
	BIC	a1, a1, #2		@ clear the internet event flag bit
	STR	a1, [ip, #PTHREAD_CALLEVERY_CALLBACK_FLAG]	@ Save __cbflg
	@ There was an escape condition.  Clear it.
	MOVNE	a1, #0x7e
	SWINE	XOS_Byte		@ This calls our escape handler

#ifdef __ARM_EABI__
	LDR	a3, [sp, #14*4 + 4]	@ saved USR lr
	LDR	a1, [sp, #11*4 + 4]	@ saved USR fp
	STMFD	sp!, {a1, a3}		@ create signal frame
	MOV	fp, sp			@ FIXME: check this with compiler output for similar function
#else
	@ Create an APCS-32 compilant signal stack frame
	ADR	a4, __h_cback + 4*3	@ point at handler name for backtrace
	LDR	a3, [sp, #14*4 + 4]	@ saved USR lr
	LDR	a2, [sp, #13*4 + 4]	@ saved USR sp
	LDR	a1, [sp, #11*4 + 4]	@ saved USR fp
	STMFD	sp!, {a1, a2, a3, a4}	@ create signal frame
	ADD	fp, sp, #4*3
#endif

	LDR	v1, .L9+8	@=__ul_callbackfp	; Save callback FP backtrace
 PICEQ "LDR	v1, [v6, v1]"
	STR	a1, [v1]

	MOV	a1, #0
	LDR	a2, [ip, #PTHREAD_CALLEVERY_CALLBACK_A1]
	BIC	a2, a2, #0x10000	@ 2026 (P87): the data abort mark
	@ Raise the signal in USR mode with IRQs enabled
	SWI	XOS_IntOn
	BL	__unixlib_raise_signal
	@ Disable IRQs again while updating semaphores
	SWI	XOS_IntOff
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
	LDR	a2, .L9g		@ =__ul_cback_saved (P170)
 PICEQ "LDR	a2, [v6, a2]"
	STR	v2, [a2]
#endif

	LDR	a3, .L9+4	@=__ul_global
 PICEQ "LDR	a3, [v6, a3]"
	LDR	ip, [a3, #GBL_PTH_CALLEVERY_RMA]
	LDR	a1, [ip, #PTHREAD_CALLEVERY_RMA_WORKSEMAPHORE]
	SUB	a1, a1, #1
	STR	a1, [ip, #PTHREAD_CALLEVERY_RMA_WORKSEMAPHORE]

	LDR	a1, [a3, #GBL_EXECUTING_SIGNALHANDLER]
	SUB	a1, a1, #1
	STR	a1, [a3, #GBL_EXECUTING_SIGNALHANDLER]

#ifdef __ARM_EABI__
	ADD	a1, sp, #8	@ Skip signal frame (fp, lr)
#else
	ADD	a1, sp, #16	@ Skip signal frame (fp, sp, lr, name ptr)
#endif
	ADD	sp, sp, #16+17*4
	SWI	XOS_EnterOS	@ We need to be in SVC mode so reenbling IRQs
				@ is atomic with returning to USR mode,
				@ otherwise USR sp could be overwitten by
				@ another callback
	CLEAR_EXCLUSIVE		@ (P200) the signal handler's LDREX, perhaps
	MOV	lr, a1
	LDR	a1, [lr], #4	@ Get user PSR
	LDR	ip, [a3, #GBL_PVOPS]	@ a3 = __ul_global still
	TEQ	ip, #0
	BNE	pv_cback_return
	MSR	SPSR_cxsf, a1	@ Put it into SPSR_SVC/IRQ
	LDMIA	lr, {a1, a2, a3, a4, v1, v2, v3, v4, v5, v6, sl, fp, ip, sp, lr}^
	MOV	a1, a1
	LDR	lr, [lr, #15*4]	@ Load the old PC value
	MOVS	pc, lr		@ Return (Valid for 26 and 32bit modes)

	@ RISC OS for Linux: return through its HAL (pvops.s).
	@ lr = r0-r15, a1 = CPSR, ip = __ul_global.pvops
pv_cback_return:
	MOV	a4, a1
	MOV	a2, lr
	MOV	a3, sp
	LDR	pc, [ip, #PV_LOADUSRREGS]
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
.L9g:
	WORD	__ul_cback_saved	@ 2026 (P170)
#endif
	DECLARE_FUNCTION __h_cback

	@ 2026 (P168): void __signal_resume (unsigned int *regs, int release,
	@ int executing): leave a signal handler for the context REGS (r0-r15,
	@ CPSR), which is on the signal handler stack.  Called in USR mode,
	@ from post.c.  RELEASE: let go of one level of the switcher's hold.
	@ In SVC mode, so that no callback (a thread switch, on that same
	@ stack) comes between that and loading the last register.
	.global	__signal_resume
	.hidden	__signal_resume
	NAME	__signal_resume
__signal_resume:
	MOV	v1, a1
	MOV	v2, a2
	MOV	v3, a3
	PIC_LOAD v4
	SWI	XOS_EnterOS
	TEQ	v2, #0
	BLNE	__pthread_enable_ints
	LDR	a3, .L10r	@=__ul_global
 PICEQ "LDR	a3, [v4, a3]"
	STR	v3, [a3, #GBL_EXECUTING_SIGNALHANDLER]
	LDR	a1, [a3, #GBL_PVOPS]
	CHGMODE_PV a1, SVC_Mode+IFlag, a1	@ IRQs off until the return
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
	@ (P170) A tick came while the fault was handled (most do, in a thread
	@ that faults again and again): switch threads now, as pthread_yield
	@ does, with REGS as what this thread carries on from.
	TEQ	v2, #0
	TEQNE	v3, #0
	MOVNE	v2, #0			@ in an outer handler still: no
	TEQ	v2, #0
	BEQ	1f
	LDR	ip, [a3, #GBL_PTH_CALLEVERY_RMA]
	LDR	a1, .L10s	@=__ul_hold_ticks
 PICEQ "LDR	a1, [v4, a1]"
	LDR	a1, [a1]
	LDR	a2, [ip, #PTHREAD_CALLEVERY_RMA_TICKS]
	TEQ	a1, a2
	BEQ	1f
	LDR	a1, [ip, #PTHREAD_CALLEVERY_RMA_WORKSEMAPHORE]
	LDR	a2, [ip, #PTHREAD_CALLEVERY_RMA_CALLBACK_SEMAPHORE]
	ORR	a1, a1, a2
	LDR	a2, [ip, #PTHREAD_CALLEVERY_RMA_POLLING]
	ORRS	a1, a1, a2
	BNE	1f
	LDR	a2, [ip, #PTHREAD_CALLEVERY_RMA_TICKER_STARTED]
	TEQ	a2, #0
	BEQ	1f
	MOV	a2, #16			@ r0-r15 and the CPSR, to the block
0:	LDR	a1, [v1, a2, LSL #2]
	STR	a1, [ip, a2, LSL #2]
	SUBS	a2, a2, #1
	BPL	0b
	MOV	lr, ip
	B	__pthread_callback
1:
#endif
	CLEAR_EXCLUSIVE		@ (P200) the signal handler's LDREX, perhaps
	LDR	a1, [v1, #16*4]
	MOV	lr, v1
	LDR	ip, [a3, #GBL_PVOPS]
	TEQ	ip, #0
	BNE	pv_cback_return
	MSR	SPSR_cxsf, a1
	LDMIA	lr, {a1, a2, a3, a4, v1, v2, v3, v4, v5, v6, sl, fp, ip, sp, lr}^
	MOV	a1, a1
	LDR	lr, [lr, #15*4]
	MOVS	pc, lr
.L10r:
	WORD	__ul_global
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
.L10s:
	WORD	__ul_hold_ticks		@ (P170)
#endif
	DECLARE_FUNCTION __signal_resume


	@ Setup a USR mode stack for the signal handler and pthread
	@ context switcher. Should be called in USR, SVC or IRQ mode.
	@ We cope with recursive signals by only setting up the stack
	@ if we're not already in a signal handler
	.global	__setup_signalhandler_stack
__setup_signalhandler_stack:
	PIC_LOAD a4

	LDR	a3, .L11	@=__ul_global
 PICEQ "LDR	a3, [a4, a3]"
	LDR	a1, [a3, #GBL_EXECUTING_SIGNALHANDLER]
	TEQ	a1, #0
	ADD	a1, a1, #1
	STR	a1, [a3, #GBL_EXECUTING_SIGNALHANDLER]

	@FIXME: we need a sanity check here (based on __UNIXLIB_EXTREMELY_PARANOID ?):
	@if the signalhandler is already executing, verify that
	@sl < sp, if not, panic and jump to e.g. __exit.
#if __UNIXLIB_CHUNKED_STACK
	LDR	sl, [a3, #GBL_SIGNALHANDLER_SL]
#endif
	MOV	fp, #0
	MOVNE	pc, lr

	ADD	a1, a3, #GBL_SIGNALHANDLER_SP
	LDR	a2, [a3, #GBL_PVOPS]
	TEQ	a2, #0
	BNE	pv_setup_stack
	TEQ	pc, pc
	MOVNE	a2, pc
	MRSEQ	a2, CPSR
	TST	a2, #Mode_Bits

	LDMIANE	a1, {sp}^	@ Not USR mode, set USR sp
	LDREQ	sp, [a1, #0]	@ USR mode
	MOV	pc, lr

	@ RISC OS for Linux: the mode is virtual, and so is the USR bank
	@ (pvops.s). a1 -> the new sp, a2 = __ul_global.pvops, a3 = __ul_global.
	@ Preserves a1 and a3 (callers use a3 = __ul_global); corrupts a2, a4.
	@ The current sp may be junk (__h_exit), so work on the new stack
	@ (not in use yet: we're not in a signal handler).
pv_setup_stack:
	MOV	a4, sp
	LDR	sp, [a1, #0]
	STMFD	sp!, {a1-a3, ip, lr}
	MOV	ip, a2
	PV_CALL	ip, PV_GETCPSR
	TST	a1, #Mode_Bits
	LDMFDEQ	sp!, {a1-a3, ip, lr}	@ USR mode: it's the real sp
	LDREQ	sp, [a1, #0]
	MOVEQ	pc, lr
	SUB	sp, sp, #8		@ Not USR mode: USR sp = it, USR lr kept
	MOV	a2, sp
	PV_CALL	ip, PV_STOREUSR
	LDR	a1, [sp, #8]
	LDR	a1, [a1, #0]
	STR	a1, [sp, #0]
	MOV	a2, sp
	PV_CALL	ip, PV_LOADUSR
	ADD	sp, sp, #8
	LDMFD	sp!, {a1-a3, ip, lr}
	MOV	sp, a4			@ this mode's own stack again
	MOV	pc, lr
.L11:
	WORD	__ul_global
	DECLARE_FUNCTION __setup_signalhandler_stack

@ Exit handler
@ Called in USR mode
@ In the shared library, r12 contains the UnixLib GOT pointer if it's
@ ever needed.
	.global	__h_exit
	NAME	__h_exit
__h_exit:
	@ Although we're called in USR26/USR32 mode, the USR registers
	@ can not be trusted as we come here when OS_Exit is called
	@ and this can be from anywhere (including the <Alt><Break>
	@ TaskManager implementation).
	@ 2026 (P59, from riscos-unixlib-web W47, W47b): on the main thread's
	@ stack, from its top, when there is one.  No thread runs again after
	@ this, so its frames can go; the 4 KB signal handler stack, which
	@ nothing checks, was too small for the way out (Strada's network
	@ task overran it and hung).
	PIC_LOAD a4
	LDR	a3, .Lmainstacktop	@=__ul_main_stack_top
 PICEQ "LDR	a3, [a4, a3]"
	LDR	a1, [a3]
	TEQ	a1, #0
	MOVNE	sp, a1
	MOVNE	fp, #0
	BLEQ	__setup_signalhandler_stack

	@ Ended as SIGKILL would (unix/unix.c): no atexit functions, static
	@ destructors or stdio flush.  This used to be exit (EXIT_FAILURE).
	B	__unixlib_exit_handler
.Lmainstacktop:
	WORD	__ul_main_stack_top
	DECLARE_FUNCTION __h_exit

@;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;
@
@ The various timer handlers. We know that these can only be invoked
@ from an application that is not a taskwindow application, since the
@ code that calls OS_CallAfter checks that we are not in a taskwindow.
@ We also have a check for when we are a WIMP application.

@ Interval timer handler for ITIMER_REAL
@ On entry R12 = pointer to interval timerval
@ Called in SVC mode.
@ Preserve all registers

	@ Interval timer handler for ITIMER_REAL
	.global	__h_sigalrm
	NAME	__h_sigalrm
__h_sigalrm:
 PICEQ "STMFD	sp!, {a1, a2, a3, v4, lr}"
 PICNE "STMFD	sp!, {a1, a2, a3, lr}"

	PIC_LOAD v4

	@ Raise the SIGALRM signal
	MOV	a1, #SIGALRM
	BL	__raise
	@ Have we previously setup a CallEvery handler
 PICEQ "LDR	a1, .L12"		@__h_sigalrm_sema
 PICEQ "LDR	v4, [v4, a1]"
 PICEQ "LDR	a1, [v4, #0]"
 PICNE "LDR	a1, __h_sigalrm_sema"
	TEQ	a1, #1
 PICEQ "LDMFDEQ	sp!, {a1, a2, a3, v4, pc}"
 PICNE "LDMFDEQ	sp!, {a1, a2, a3, pc}"
	@ r12->it_interval = 0 secs and 0 usecs then exit
	LDMIA	ip, {a1, a2}
	TEQ	a1, #0
	TEQEQ	a2, #0
 PICEQ "LDMFDEQ	sp!, {a1, a2, a3, v4, pc}"
 PICNE "LDMFDEQ	sp!, {a1, a2, a3, pc}"
	@ Calculate delay in csecs between successive calls
	ITIMER_CS			@ a1 = it_interval in cs
	ADD	a1, a1, #1
	@ Function to call
	ADR	a2, __h_sigalrm_init
	MOV	a3, ip
	SWI	XOS_CallEvery
	@ Set semaphore to say we have a CallEvery already set up
	MOV	a1, #1
 PICEQ "STR	a1, [v4, #0]"
 PICNE "STR	a1, __h_sigalrm_sema"

 PICEQ "LDMFD	sp!, {a1, a2, a3, v4, pc}"
 PICNE "LDMFD	sp!, {a1, a2, a3, pc}"
.L12:
 PICEQ "WORD	__h_sigalrm_sema"
	DECLARE_FUNCTION __h_sigalrm

@ Called in SVC mode with IRQs disabled.
	.global	__h_sigalrm_init
	NAME	__h_sigalrm_init
__h_sigalrm_init:
	STMFD	sp!, {a1, a2, lr}
	ADR	a1, __h_sigalrm
	MOV	a2, r12
	SWI	XOS_AddCallBack
	LDMFD	sp!, {a1, a2, pc} @  return without restoring PSR
	DECLARE_FUNCTION __h_sigalrm_init

#if PIC
	.data
	.balign 4
#endif

	@ Set to one to prevent multiple CallEverys being set up.
	.global	__h_sigalrm_sema
__h_sigalrm_sema:
	.word	0
	DECLARE_OBJECT __h_sigalrm_sema

#if PIC
	.text
#endif

@ Interval timer handler for ITIMER_VIRTUAL
@ On entry R12 = pointer to interval timerval
@ Called in SVC mode.
@ Preserve all registers
	.global	__h_sigvtalrm
	NAME	__h_sigvtalrm
__h_sigvtalrm:
 PICEQ "STMFD	sp!, {a1, a2, a3, v4, lr}"
 PICNE "STMFD	sp!, {a1, a2, a3, lr}"

	PIC_LOAD v4

	MOV	a1, #SIGVTALRM	@  No access to banked registers
	BL	__raise
 PICEQ "LDR	a1, .L13"		@__h_sigvtalrm_sema
 PICEQ "LDR	v4, [v4, a1]"
 PICEQ "LDR	a1, [v4, #0]"
 PICNE "LDR	a1, __h_sigvtalrm_sema"
	TEQ	a1, #1
 PICEQ "LDMFDEQ	sp!, {a1, a2, a3, v4, pc}"
 PICNE "LDMFDEQ	sp!, {a1, a2, a3, pc}"
	LDMIA	ip, {a1, a2}
	TEQ	a1, #0
	TEQEQ	a2, #0
 PICEQ "LDMFDEQ	sp!, {a1, a2, a3, v4, pc}"
 PICNE "LDMFDEQ	sp!, {a1, a2, a3, pc}"
	ITIMER_CS			@ a1 = it_interval in cs
	ADD	a1, a1, #1
	ADR	a2, __h_sigvtalrm_init
	MOV	a3, ip
	SWI	XOS_CallEvery
	MOV	a1, #1
 PICEQ "STR	a1, [v4, #0]"
 PICNE "STR	a1, __h_sigvtalrm_sema"

 PICEQ "LDMFD	sp!, {a1, a2, a3, v4, pc}"
 PICNE "LDMFD	sp!, {a1, a2, a3, pc}"
.L13:
 PICEQ "WORD	__h_sigvtalrm_sema"
	DECLARE_FUNCTION __h_sigvtalrm

@ Called in SVC mode with IRQs disabled.
	.global	__h_sigvtalrm_init
	NAME	__h_sigvtalrm_init
__h_sigvtalrm_init:
	STMFD	sp!, {a1, a2, lr}
	ADR	a1, __h_sigvtalrm
	MOV	a2, r12
	SWI	XOS_AddCallBack
	LDMFD	sp!, {a1, a2, pc} @  return without restoring PSR
	DECLARE_FUNCTION __h_sigvtalrm_init

#if PIC
	.data
	.balign 4
#endif

	@ Set to one to prevent multiple CallEverys being set up.
	.global	__h_sigvtalrm_sema
	NAME	__h_sigvtalrm_sema
__h_sigvtalrm_sema:
	.word	0
	DECLARE_OBJECT __h_sigvtalrm_sema

#if PIC
	.text
#endif

@ Interval timer handler for ITIMER_PROF
@ On entry R12 = pointer to interval timerval
@ Called in SVC mode.
@ Preserve all registers
	.global	__h_sigprof
	NAME	__h_sigprof
__h_sigprof:
 PICEQ "STMFD	sp!, {a1, a2, a3, v4, lr}"
 PICNE "STMFD	sp!, {a1, a2, a3, lr}"

	PIC_LOAD v4

	MOV	a1, #SIGPROF	@ No access to banked registers
	BL	__raise
 PICEQ "LDR	a1, .L14"		@__h_sigprof_sema
 PICEQ "LDR	v4, [v4, a1]"
 PICEQ "LDR	a1, [v4, #0]"
 PICNE "LDR	a1, __h_sigprof_sema"
	TEQ	a1, #1
 PICEQ "LDMFDEQ	sp!, {a1, a2, a3, v4, pc}"
 PICNE "LDMFDEQ	sp!, {a1, a2, a3, pc}"
	LDMIA	ip, {a1, a2}
	TEQ	a1, #0
	TEQEQ	a2, #0
 PICEQ "LDMFDEQ	sp!, {a1, a2, a3, v4, pc}"
 PICNE "LDMFDEQ	sp!, {a1, a2, a3, pc}"
	ITIMER_CS			@ a1 = it_interval in cs
	ADD	a1, a1, #1
	ADR	a2, __h_sigprof_init
	MOV	a3, ip
	SWI	XOS_CallEvery
	MOV	a1, #1
 PICEQ "STR	a1, [v4, #0]"
 PICNE "STR	a1, __h_sigprof_sema"

 PICEQ "LDMFD	sp!, {a1, a2, a3, v4, pc}"
 PICNE "LDMFD	sp!, {a1, a2, a3, pc}"
.L14:
 PICEQ "WORD	__h_sigprof_sema"
	DECLARE_FUNCTION __h_sigprof

@ Called in SVC mode with IRQs disabled.
	.global	__h_sigprof_init
	NAME	__h_sigprof_init
__h_sigprof_init:
	STMFD	sp!, {a1, a2, lr}
	ADR	a1, __h_sigprof
	MOV	a2, r12
	SWI	XOS_AddCallBack
	LDMFD	sp!, {a1, a2, pc} @  return without restoring PSR
	DECLARE_FUNCTION __h_sigprof_init

#if PIC
	.data
	.balign 4
#endif

	@ Set to one to prevent multiple CallEverys being set up.
	.global	__h_sigprof_sema
__h_sigprof_sema:
	.word	0
	DECLARE_OBJECT __h_sigprof_sema

	.data
	.balign 4

@ The fp at the time when __h_cback_common is executed.  This value
@ will be used during write_backtrace() to know when we can dump the CPSR
@ and USR registers at fp + 4.
	.global	__ul_callbackfp
__ul_callbackfp:
	.word	0
	DECLARE_OBJECT __ul_callbackfp

@-----------------------------------------------------------------------
@ UnixLib's error buffer.
@ If threads are in use then it is only temporary, as the error handler
@ copies it into the thread's error buffer.
@
@ According to PRM 1-289 the error handler must provide an error buffer
@ of size 256 bytes, the address of which should be set along with the
@ handler address.  This is wrong, it actually requires a 260 byte
@ buffer, for the error PC and the normal 256 byte RISC OS error
@ block.
	.global	__ul_errbuf
__ul_errbuf:
	.space	4	@ PC when error occurred
__ul_errbuf_errblock:
	.space	4	@ Error number provided with the error
	.space	252	@ Error string, zero terminated
	DECLARE_OBJECT __ul_errbuf
	DECLARE_OBJECT __ul_errbuf_errblock
.set __ul_errbuf__size, . - __ul_errbuf_errblock

#ifndef __SOFTFP__
	.global	__ul_fp_registers
__ul_fp_registers:
#  ifdef __VFP_FP__
	.space	260	@ (4 + 32*8) FPSCR and 32 double-precision registers
#  else
	.space	68	@ (4 + 8*8)  FPSR and 8 double-precision registers
#  endif
	DECLARE_OBJECT __ul_fp_registers
#endif

	.end
