@ 2026 (P21): UnixLib's UpCall 6 handler (OS_UpCall 6, "sleep on a poll
@ word"), for V3DRender's GPU waits.  Copyright (c) 2026 UnixLib Developers
@ Copyright (c) 2026 Andrew Youll.
@
@ UpCallV is called for any task, so this code is copied into an RMA block
@ (pthread/upcall6.c) and runs from there: only ip-relative data, no
@ literal pools, no branches out of it.  The block starts with the data
@ words below; the handler follows them, and is claimed on UpCallV with
@ r12 = the block.
@
@ For reason 6 only, and only when the program is paged in (its SUL upcall
@ handler and R12 are the current ones, as the ticker checks), it calls
@ __ul_upcall6_wait (r1 = the poll word) in the program.  That decides
@ whether another thread should run meanwhile; if so this asks for a
@ callback (the switcher runs as the SWI returns to USR) and claims the
@ UpCall with r0 = 0, so V3DRender ends the wait with EINTR and libdrm asks
@ again once this thread runs again.  Otherwise it passes the UpCall on.

#include "internal/asm_dec.s"

	.syntax unified
	.text

#if defined(__ARM_EABI__) && !defined(PIC) && !defined(__TARGET_SCL__)

.set	UP6_SUL_ADDR, 0		@ SUL's upcall handler for this program
.set	UP6_SUL_R12, 4		@ ... and its R12 (the program's key)
.set	UP6_FN, 8		@ __ul_upcall6_wait
.set	UP6_FN_WORD, 12		@ its first instruction, as a check
.set	UP6_CALLS, 16		@ reason-6 UpCalls for this program
.set	UP6_CLAIMS, 20		@ ... claimed
.set	UP6_CODE, 24		@ the handler

	.global	__ul_upcall6_stub
	.global	__ul_upcall6_stub_end
__ul_upcall6_stub:
	.word	0, 0, 0, 0, 0, 0

	@ UpCallV: SVC mode, ip = the block.
	TEQ	r0, #6
	MOVNE	pc, lr
	STMFD	sp!, {r0-r5, ip, lr}
	MRS	r4, CPSR
	MOV	r0, #16
	MOV	r1, #0
	MOV	r2, #0
	MOV	r3, #0
	SWI	XOS_ChangeEnvironment
	BVS	1f
	LDR	r0, [ip, #UP6_SUL_ADDR]
	TEQ	r0, r1
	LDREQ	r0, [ip, #UP6_SUL_R12]
	TEQEQ	r0, r2
	BNE	1f
	@ Paged in.  Check the function is still where it was.
	LDR	r3, [ip, #UP6_FN]
	LDR	r0, [r3]
	LDR	r1, [ip, #UP6_FN_WORD]
	TEQ	r0, r1
	BNE	1f
	LDR	r0, [ip, #UP6_CALLS]
	ADD	r0, r0, #1
	STR	r0, [ip, #UP6_CALLS]
	LDR	r0, [sp, #4]		@ r1 on entry: the poll word
	MOV	r5, sp
	BIC	sp, sp, #7		@ (AAPCS: 8-byte aligned)
	BLX	r3
	MOV	sp, r5
	LDR	ip, [sp, #24]
	TEQ	r0, #0
	BEQ	1f
	SWI	XOS_SetCallBack
	LDR	r0, [ip, #UP6_CLAIMS]
	ADD	r0, r0, #1
	STR	r0, [ip, #UP6_CLAIMS]
	MSR	CPSR_f, r4
	LDMFD	sp!, {r0-r5, ip, lr}
	MOV	r0, #0			@ claimed: end the wait now
	LDMFD	sp!, {pc}
1:
	MSR	CPSR_f, r4
	LDMFD	sp!, {r0-r5, ip, pc}	@ passed on
__ul_upcall6_stub_end:

#endif
