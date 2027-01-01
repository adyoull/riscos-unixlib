@ Low level context switching code
@ Written by Martin Piper and Alex Waugh
@ Copyright (c) 2002-2012 UnixLib Developers
@ Copyright (c) 2026 Andrew Youll.

@ The context switcher works as follows:
@
@ OS_CallEvery is used to cause an interrupt every centisecond. This interrupt
@ could occur at any time, so we might be in the middle of a SWI call.
@ Therefore a callback is set, so when the SWI returns, or when the callevery
@ routine returns if a SWI call was not taking place, the callback handler is
@ invoked. (A transient callback cannot be used as this might be called when
@ RISC OS is idleing, eg. in an OS_ReadC call.)
@
@ The callback handler saves all integer and floating point register values
@ in the thread's context save area, and then calls the scheduler
@ __pthread_context_switch which decides which thread to run next. The
@ register values (including the saved program counter) from this new thread
@ are then loaded from the thread's context save area into the appropriate
@ registers, thus restoring that thread to where is was before it was switched
@ out, and returning from the callback at the same time.
@
@ If a routine does not want to be switched out, then it can call
@ __pthread_disable_ints or __pthread_protect_unsafe which will alter
@ __pthread_work_semaphore. The callevery interrupt will still occur, but it
@ will take note of the state of the semaphore, and not set a callback
@
@ Multitasking programs use the Filter module (Filter_RegisterPreFilter and
@ Filter_RegisterPostFilter) to enable/disable OS_CallEvery.

#include "internal/asm_dec.s"
#include "internal/ticker.s"

@ 2026 (P128): offset of ul_copy in struct __pthread_saved_context (VFP;
@ pthread/context.c checks it).
.set	CTX_UL_COPY, 80


	.syntax unified
	.text

@ 2026: the ticker routines (starting, stopping, the OS_CallEvery handler
@ and the Wimp filters) are in internal/ticker.s. The PThreadTicker module
@ (module/pthticker.s) has its own copy; without it, __pthread_ticker_init
@ copies the ones below into the RMA block and runs them from there.
@ Either way they are paged in whichever task is: the ticker can fire while
@ another task is, and the Filter module can call the filters for the
@ wrong task. pthread/ticker.c decides which copy to use and manages the
@ filters.

	.global	__pthread_call_every_code
	.global	__pthread_call_every_code_end
	.global	__pthread_ticker_offsets
__pthread_call_every_code:
	TICKER_ROUTINES ul_ticker
__pthread_call_every_code_end:
	.if	__pthread_call_every_code_end - __pthread_call_every_code > 476
	.error	"The ticker routines don't fit in PTHREAD_CALLEVERY_RMA_TICKER_CODE"
	.endif
	.if	ul_ticker_handler - __pthread_call_every_code
	.error	"The ticker handler must come first"
	.endif

	@ Where the routines are in the copy: start, stop, pre-filter,
	@ post-filter.
__pthread_ticker_offsets:
	.word	ul_ticker_start - ul_ticker_handler
	.word	ul_ticker_stop - ul_ticker_handler
	.word	ul_ticker_prefilter - ul_ticker_handler
	.word	ul_ticker_postfilter - ul_ticker_handler

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
	@ 2026 (P183, from Strada): RISC OS can call the callback handler
	@ while the program's memory isn't mapped in: a tick asks for a
	@ callback as Wimp_StartTask takes the slot out, say, and the
	@ handlers are still the program's.  __h_cback then read the
	@ program's data, or wasn't there itself, and the abort left the
	@ same handler in place for the next callback: the desktop was dead.
	@
	@ So this is what RISC OS calls: a copy in the RMA block, which is
	@ always there.  Entered as __h_cback, with ip = the block, whose
	@ start has the registers to go on with.  If the program isn't
	@ there, go on with them at once: a thread switch comes with the
	@ next tick, and a signal's flag stays in the block for the next
	@ callback.
	@
	@ Whose handlers are installed says nothing here (they are the
	@ program's), so the memory itself is asked for, and must have this
	@ block's address where the program keeps it: another program's
	@ would not.  Only ip-relative data, no literals, no branches out.
	.global	__ul_cback_guard
	.global	__ul_cback_guard_end
__ul_cback_guard:
	LDR	a1, [ip, #PTHREAD_CALLEVERY_RMA_GUARD_GLOBAL]
	ADD	a2, a1, #4
	SWI	XOS_ValidateAddress	@ C set: not (all) there
	BVS	1f
	BCS	1f
	LDR	a1, [ip, #PTHREAD_CALLEVERY_RMA_GUARD_GLOBAL]
	LDR	a1, [a1]
	TEQ	a1, ip
	LDREQ	pc, [ip, #PTHREAD_CALLEVERY_RMA_GUARD_HANDLER]
1:
	LDR	a1, [ip, #PTHREAD_CALLEVERY_RMA_GUARD_SKIPPED]
	ADD	a1, a1, #1
	STR	a1, [ip, #PTHREAD_CALLEVERY_RMA_GUARD_SKIPPED]
	LDR	a1, [ip, #PTHREAD_CALLEVERY_RMA_GUARD_PVOPS]
	TEQ	a1, #0
	BNE	2f
	MOV	lr, ip
	LDR	a1, [lr, #16*4]
	MSR	SPSR_cxsf, a1
	LDMIA	lr, {r0-r14}^
	MOV	a1, a1
	LDR	lr, [lr, #15*4]
	MOVS	pc, lr
	@ RISC OS on Linux: through its HAL (pvops.s).
2:
	MOV	a2, ip
	MOV	ip, a1
	LDR	a4, [a2, #16*4]
	MOV	a3, sp
	LDR	pc, [ip, #PV_LOADUSRREGS]
__ul_cback_guard_end:
	.if	__ul_cback_guard_end - __ul_cback_guard > 140
	.error	"The callback guard doesn't fit in PTHREAD_CALLEVERY_RMA_GUARD_CODE"
	.endif
#endif

@ void __pthread_ticker_call (void *block, const void *routine)
@ Call one of the copied routines with ip = the RMA block.
	.global	__pthread_ticker_call
	NAME	__pthread_ticker_call
__pthread_ticker_call:
	STMFD	sp!, {a1, lr}
	MOV	ip, a1
	MOV	lr, pc
	MOV	pc, a2
	LDMFD	sp!, {a1, pc}
	DECLARE_FUNCTION __pthread_ticker_call

@ This is called from _signal.s::__h_cback and pthread_yield.
@ Entered in SVC or IRQ mode with IRQs disabled.

@ The operating system will eventually be returning to USR mode.
	.global	__pthread_callback

	NAME	__pthread_callback
__pthread_callback:
	PIC_LOAD v1
#if defined(__ARM_EABI__) && !defined(__SOFTFP__) && defined(__VFP_FP__)
	@ 2026 (P128): with UnixLib$CtxCheck, the callback register block
	@ must still be as the kernel wrote it (__h_cback copied it; a yield
	@ writes it itself and finds no copy).  ip = the block.
	LDR	a3, .L2+8		@ =__ul_ctx_dbg
 PICEQ "LDR	a3, [v1, a3]"
	LDR	a2, [a3, #4]
	TEQ	a2, #0
	BEQ	63f
	MOV	a2, #0
	STR	a2, [a3, #4]		@ used
	ADD	v2, a3, #28
	MOV	a4, #0
61:	LDR	a1, [ip, a4, LSL #2]
	LDR	a2, [v2, a4, LSL #2]
	TEQ	a1, a2
	BNE	62f
	ADD	a4, a4, #1
	CMP	a4, #17
	BLO	61b
	MOV	a2, #2			@ (P131) as written: context.c compares
	STR	a2, [a3, #4]		@ the save area with it after the copy
	B	63f
62:	STR	a4, [a3, #12]
	STR	a2, [a3, #16]
	STR	a1, [a3, #20]
	STR	ip, [a3, #24]
	MOV	a1, #1
	STR	a1, [a3, #8]
	LDR	a1, .L2+12		@ =__ul_ctx_check_stop (ARM code)
 PICEQ "LDR	a1, [v1, a1]"
	STR	a1, [ip, #15*4]
	LDR	a1, [ip, #16*4]
	BIC	a1, a1, #0x20
	STR	a1, [ip, #16*4]
63:
#endif
 
	LDR	a3, .L2			@=__ul_global
 PICEQ "LDR	a3, [v1, a3]"
 
	@ If we are in a critical region, do not switch threads and
	@ exit quicky.
	LDR	ip, [a3, #GBL_PTH_CALLEVERY_RMA]
	LDR	a1, [ip, #PTHREAD_CALLEVERY_RMA_WORKSEMAPHORE]

	TEQ	a1, #0
	@ If we are already in the middle of a context switch callback,
	@ then quickly exit.
	LDREQ	a1, [ip, #PTHREAD_CALLEVERY_RMA_CALLBACK_SEMAPHORE]
	TEQEQ	a1, #0
	BNE	skip_contextswitch

	@ Everything checks out, so from now on we're going to change
	@ contexts.

	@ Set __ul_global.pthread_callback_semaphore to ensure that another
	@ context interrupt does not interfere with us during this critical
	@ time.
	MOV	a1, #1
	STR	a1, [ip, #PTHREAD_CALLEVERY_RMA_CALLBACK_SEMAPHORE]

	@ Setup a stack for the context switcher
	BL	__setup_signalhandler_stack

	@ Save regs to thread's save area
	LDR	a1, .L2+4	@=__pthread_running_thread
 PICEQ "LDR	a1, [v1, a1]"
	LDR	a1, [a1]
	LDR	a1, [a1, #__PTHREAD_CONTEXT_OFFSET]	@ __pthread_running_thread->saved_context

	@ Copy integer regs
	MOV	a2, ip		@ callback regs are stored at the start of the fast access RMA block
 PICEQ "MOV	ip, v1"		@ Save PIC register
	LDMIA	a2!, {a3, a4, v1, v2, v3, v4, v5, v6}
	STMIA	a1!, {a3, a4, v1, v2, v3, v4, v5, v6}
	LDMIA	a2!, {a3, a4, v1, v2, v3, v4, v5, v6}
	STMIA	a1!, {a3, a4, v1, v2, v3, v4, v5, v6}
	@ Copy SPSR
	LDR	a3, [a2]
 PICEQ "MOV	v1, ip"		@ Restore PIC register
	STR	a3, [a1], #4

	@ We have to copy the integer regs before switching IRQs
	@ back on, so they don't get overwritten by another callback,
	@ but the floating point instructions should only be called
	@ from user mode
	LDR	a3, .L2			@=__ul_global
 PICEQ "LDR	a3, [v1, a3]"
	LDR	a3, [a3, #GBL_PVOPS]
	CHGMODE_PV a3, USR_Mode, a3

#ifndef __SOFTFP__
#  ifdef __VFP_FP__
	@ Save the thread's VFP registers, and create a new context on the stack for the
	@ thread scheduler to use
	LDR	a3, .L2			@=__ul_global
 PICEQ "LDR	a3, [v1, a3]"
#    ifdef __ARM_EABI__
	MOV	a1, #0x40000001	@ User mode, dynamic area, lazy activate
#    else
	MOV	a1, #0x40000003	@ User mode, application space, lazy activate
#    endif
	LDR	a2, [a3, #GBL_VFP_REGCOUNT]
	SWI	VFPSupport_CheckContext
	MOV	v2, sp		@ Remember old SP
	SUB	a3, sp, a1
	BIC	a3, a3, #7	@ AAPCS wants 8 byte alignment
	MOV	sp, a3
#    ifdef __ARM_EABI__
	MOV	a1, #0x40000001	@ User mode, dynamic area, lazy activate
#    else
	MOV	a1, #0x40000003
#    endif
	MOV	a4, #0
	SWI	VFPSupport_CreateContext
#  else
	@ Save floating point regs
	SFM	f0, 4, [a1], #48
	SFM	f4, 4, [a1], #48
	RFS	a2	@ Read floating status
	STR	a2, [a1]
#  endif
#endif

	@ Call the scheduler to switch to another thread
	BL	__pthread_context_switch

	@ Now reload the registers from the new thread's save area
	LDR	a1, .L2+4	@=__pthread_running_thread
 PICEQ "LDR	a1, [v1, a1]"
	LDR	a1, [a1]
	LDR	a2, [a1, #__PTHREAD_CONTEXT_OFFSET]	@ __pthread_running_thread->saved_context

#ifndef __SOFTFP__
#  ifdef __VFP_FP__
	@ Destroy our temp context, and in the process switch to the target context
	LDR	a2, [a2, #17*4]
	MOV	a1, sp
	BIC	a2, a2, #1
	SWI	VFPSupport_DestroyContext
	MOV	sp, v2
#  else
	ADD	a2, a2, #17*4
	LFM	f0, 4, [a2], #48
	LFM	f4, 4, [a2], #48
	LDR	a1, [a2]
	WFS	a1	@ Write floating status
#  endif
#endif

	SWI	XOS_EnterOS	@ Back to supervisor mode

	LDR	a2, .L2		@=__ul_global
 PICEQ "LDR	a2, [v1, a2]"
	LDR	a2, [a2, #GBL_PVOPS]
	CHGMODE_PV a2, SVC_Mode+IFlag, a2	@ Force SVC mode, IRQs off

	LDR	a2, .L2		@=__ul_global
 PICEQ "LDR	a2, [v1, a2]"

	@ Indicate that this context switch was successful
	MOV	a1, #0
	STR	a1, [a2, #GBL_PTH_CALLBACK_MISSED]

	@ Signify that we are no longer in the middle of a context switch.
	LDR	ip, [a2, #GBL_PTH_CALLEVERY_RMA]
	STR	a1, [ip, #PTHREAD_CALLEVERY_RMA_CALLBACK_SEMAPHORE]

	@ Indicate that we are no longer in a signal handler, since we
	@ will be returning direct to USR mode and the application itself.
	LDR	a1, [a2, #GBL_EXECUTING_SIGNALHANDLER]
	SUB	a1, a1, #1
	STR	a1, [a2, #GBL_EXECUTING_SIGNALHANDLER]

	@ Point to the register save area for the new thread.
	LDR	r14, .L2+4	@=__pthread_running_thread
 PICEQ "LDR	r14, [v1, r14]"
	LDR	r14, [r14]
	LDR	r14, [r14, #__PTHREAD_CONTEXT_OFFSET]	@ __pthread_running_thread->saved_context

#if defined(__ARM_EABI__) && !defined(__SOFTFP__) && defined(__VFP_FP__)
	@ 2026 (P128): with UnixLib$CtxCheck, what is about to be loaded must
	@ be what the switcher left (ul_copy, made at its end).  r14 = the
	@ save area; a2 (__ul_global) and v1 are kept.
	LDR	a3, .L2+8		@ =__ul_ctx_dbg
 PICEQ "LDR	a3, [v1, a3]"
	LDR	a4, [a3]
	TEQ	a4, #0
	BEQ	68f
	ADD	v2, r14, #CTX_UL_COPY
	MOV	a4, #0
66:	LDR	a1, [r14, a4, LSL #2]
	LDR	ip, [v2, a4, LSL #2]
	TEQ	a1, ip
	BNE	67f
	ADD	a4, a4, #1
	CMP	a4, #17
	BLO	66b
	B	68f
67:	STR	a4, [a3, #12]
	STR	ip, [a3, #16]
	STR	a1, [a3, #20]
	STR	r14, [a3, #24]
	MOV	a1, #2
	STR	a1, [a3, #8]		@ found at the restore
	LDR	a1, .L2+12		@ =__ul_ctx_check_stop (ARM code)
 PICEQ "LDR	a1, [v1, a1]"
	STR	a1, [r14, #15*4]
	LDR	a1, [r14, #16*4]
	BIC	a1, a1, #0x20
	STR	a1, [r14, #16*4]
68:
#endif
	CLEAR_EXCLUSIVE		@ (P200) another thread's LDREX, perhaps
	@ Restore thread's registers
	LDR	ip, [a2, #GBL_PVOPS]
	TEQ	ip, #0
	BNE	pv_return_to_usr
	LDR	a1, [r14, #16*4]	@ Get user PSR
	MSR	SPSR_cxsf, a1		@ Put it into SPSR_SVC/IRQ (NOP on ARM2/3, shouldn't have any effect in 26bit mode)
	LDMIA	r14, {r0-r14}^		@ Load USR mode regs
	MOV	a1, a1
	LDR	r14, [r14, #15*4]	@ Load the old PC value

	MOVS	pc, lr			@ Return (Valid for 26 and 32bit modes)

	@ RISC OS for Linux: the same return through its HAL (see pvops.s).
	@ r14 = r0-r15, CPSR to return with; ip = __ul_global.pvops
pv_return_to_usr:
	MOV	a2, r14
	LDR	a4, [a2, #16*4]
	MOV	a3, sp
	LDR	pc, [ip, #PV_LOADUSRREGS]


	@ Called because we are fast exiting from the context switcher
	@ because some other context switching operation is already going on,
	@ or because the program indicates that we are in a critical
	@ section.

	@ On entry, a3 = __ul_global
	@	    ip = ptr to fast access RMA block
skip_contextswitch:
#if defined(__ARM_EABI__) && !defined(__SOFTFP__) && defined(__VFP_FP__)
	@ (P131) No copy into a save area here: drop the mark.
	LDR	a1, .L2+8		@ =__ul_ctx_dbg
 PICEQ "LDR	a1, [v1, a1]"
	MOV	a2, #0
	STR	a2, [a1, #4]
#endif
#if defined(__ARM_EABI__) && !defined(__SOFTFP__) && defined(__VFP_FP__)
	@ 2026: count them (__ul_cb_stats[2], for tests).
	LDR	a1, .L2+16		@ =__ul_cb_stats
 PICEQ "LDR	a1, [v1, a1]"
	LDR	a2, [a1, #8]
	ADD	a2, a2, #1
	STR	a2, [a1, #8]
	LDR	a2, [ip, #PTHREAD_CALLEVERY_RMA_WORKSEMAPHORE]
	STR	a2, [a1, #16]		@ [4] the semaphore then
	LDR	a2, [ip, #PTHREAD_CALLEVERY_RMA_CALLBACK_SEMAPHORE]
	STR	a2, [a1, #20]		@ [5] the callback semaphore then
	LDR	a2, [ip, #15*4]
	STR	a2, [a1, #24]		@ [6] the pc it would have switched at
#endif
	@ Indicate that this context switch did not occur
	MOV	a1, #1
	STR	a1, [a3, #GBL_PTH_CALLBACK_MISSED]

	@ Exiting from the CallBack handler requires us to reload all registers from the
	@ register save area which is at the beginning of the fast access RMA block
	CLEAR_EXCLUSIVE		@ (P200)
	LDR	ip, [a3, #GBL_PVOPS]
	TEQ	ip, #0
	BNE	pv_return_to_usr
	LDR	a1, [r14, #16*4]	@ Get user PSR
	MSR	SPSR_cxsf, a1		@ Put it into SPSR_SVC/IRQ (NOP on ARM2/3, shouldn't have any effect in 26bit mode)
	LDMIA	r14, {r0-r14}^		@ Load USR mode regs
	MOV	a1, a1

	LDR	r14, [r14, #15*4]	@ Load the old PC value
	MOVS	pc, lr			@ Return (Valid for 26 and 32bit modes)
.L2:
	WORD	__ul_global
	WORD	__pthread_running_thread
	WORD	__ul_ctx_dbg		@ 2026 (P128)
	WORD	__ul_ctx_check_stop
#if defined(__ARM_EABI__) && !defined(__SOFTFP__) && defined(__VFP_FP__)
	WORD	__ul_cb_stats		@ 2026 (.L2+16)
#endif
	DECLARE_FUNCTION __pthread_callback

@ entry:
@   R0 = save area
	.global	__pthread_init_save_area
	NAME	__pthread_init_save_area
__pthread_init_save_area:
#ifndef __SOFTFP__
#  ifdef __VFP_FP__
	@ Allocate a VFP context from the heap
	@ Make sure we specify the 'application space' flag if we're not using a DA
	STMFD	sp!, {a1, v1, v2, lr}

	PIC_LOAD ip

	LDR	v2, .L3			@=__ul_global
 PICEQ "LDR	v2, [ip, v2]"

	LDR	a1, [v2, #GBL_DYNAMIC_NUM]
	CMP	a1, #-1
	MOVEQ	a1, #0x3	@ User mode, application space
	MOVNE	a1, #0x1	@ User mode, dynamic area
	LDR	a2, [v2, #GBL_VFP_REGCOUNT]
	MOV	v1, a1
	SWI	VFPSupport_CheckContext

	MOV	a2, a1
	LDR	a1, [v2, #GBL_MALLOC_STATE]
	BL	malloc_unlocked		@ TODO check for null

	MOV	a3, a1
	MOV	a1, v1
	LDR	a2, [v2, #GBL_VFP_REGCOUNT]
	MOV	a4, #0
	SWI	VFPSupport_CreateContext
	LDMFD	sp!, {a2, v1, v2, lr}
	STR	a1, [a2, #17*4]
#  else
	ADD	a2, a1, #17*4
	SFM	f0, 4, [a2], #48
	SFM	f4, 4, [a2], #48
	RFS	a1	@ Read floating status
	STR	a1, [a2], #12
#  endif
#endif
	MOV	pc, lr
.L3:
	WORD	__ul_global
	DECLARE_FUNCTION __pthread_init_save_area


	.end
