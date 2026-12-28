@ setjmp, longjmp
@ Copyright (c) 2000-2012 UnixLib Developers
@ Copyright (c) 2026 Andrew Youll.

#include "internal/asm_dec.s"

	.text

	@ jmp_buf layout (hard-float FPA configuration) :
	@   +   0 ( 4) : __pthread_running_thread->alloca
	@   +   4 ( 4) : __ul_global.executing_signalhandler
	@   +   8 ( 4) : __ul_global.pthread_worksemaphore
	@   +  12 (48) : f4, f5, f6, f7 on entry of setjmp()
	@   +  60 (24) : v1, v2, v3, v4, v5, v6 on entry of setjmp()
	@   +  84 ( 4) : sl
	@   +  88 ( 4) : fp
	@   +  92 ( 4) : sp
	@   +  96 ( 4) : lr
	@ = 100 bytes (= __JMP_BUF_SIZE * sizeof(int))

	@ jmp_buf layout (hard-float VFP configuration) :
	@   +   0 ( 4) : __pthread_running_thread->alloca
	@   +   4 ( 4) : __ul_global.executing_signalhandler
	@   +   8 ( 4) : __ul_global.pthread_worksemaphore
	@   +  12 (64) : d8-d15 on entry of setjmp()
	@   +  76 (24) : v1, v2, v3, v4, v5, v6 on entry of setjmp()
	@   + 100 ( 4) : sl
	@   + 104 ( 4) : fp
	@   + 108 ( 4) : sp
	@   + 112 ( 4) : lr
	@ = 116 bytes (= __JMP_BUF_SIZE * sizeof(int))

	@ jmp_buf layout (soft-float configuration) :
	@   +   0 ( 4) : __pthread_running_thread->alloca
	@   +   4 ( 4) : __ul_global.executing_signalhandler
	@   +   8 ( 4) : __ul_global.pthread_worksemaphore
	@   +  12 (24) : v1, v2, v3, v4, v5, v6 on entry of setjmp()
	@   +  36 ( 4) : sl
	@   +  40 ( 4) : fp
	@   +  44 ( 4) : sp
	@   +  48 ( 4) : lr
	@ = 52 bytes (= __JMP_BUF_SIZE * sizeof(int))

	.global	setjmp
	NAME	setjmp
setjmp:
	PIC_LOAD ip

	LDR	a4, .L0 + 0		@ a4 = __pthread_running_thread
 PICEQ "LDR	a4, [ip, a4]"
	LDR	a4, [a4]

#if __UNIXLIB_CHUNKED_STACK
	@ Write __pthread_running_thread->alloca
	LDR	a4, [a4, #__PTHREAD_ALLOCA_OFFSET]
	STR	a4, [a1], #4
#endif

	LDR	a3, .L0 + 4
 PICEQ "LDR	a3, [ip, a3]"		@ a3 = __ul_global

	@ Write __ul_global.executing_signalhandler
	LDR	a4, [a3, #GBL_EXECUTING_SIGNALHANDLER]
	STR	a4, [a1], #4

	@ Write __ul_global.pthread_worksemaphore
	LDR	a3, [a3, #GBL_PTH_CALLEVERY_RMA]
	LDR	a4, [a3, #PTHREAD_CALLEVERY_RMA_WORKSEMAPHORE]
#ifdef __ARM_EABI__
	@ 2026 (P17): with threads on other cores, the calling thread's own
	@ hold depth (on another core it isn't the switcher's semaphore).
	LDR	a3, .L0 + 8		@ =__ul_mwc_on
 PICEQ "LDR	a3, [ip, a3]"
	LDR	a3, [a3]
	TEQ	a3, #0
	BEQ	0f
	STMFD	sp!, {a1, a2, ip, lr}
	BL	__pthread_held
	MOV	a4, a1
	LDMFD	sp!, {a1, a2, ip, lr}
0:
#endif
	STR	a4, [a1], #4

#ifndef __SOFTFP__
#ifdef __VFP_FP__
	@ 2026 (M3): a jmp_buf is often on the stack, and a store of 64
	@ bytes can't be the first touch of a stack page (ARMEABISupport
	@ 1.07+ copies at most 60): touch both ends from ARM code first.
	LDRB	a4, [a1]
	LDRB	a4, [a1, #63]
	VSTMIA	a1!, {d8-d15}
#else
 	SFM	f4, 4, [a1], #4*12
#endif
#endif
	STMIA	a1, {v1, v2, v3, v4, v5, v6, sl, fp, sp, lr}

	MOV	a1, #0
	MOV	pc, lr
.L0:
	WORD	__pthread_running_thread
	WORD	__ul_global
#ifdef __ARM_EABI__
	WORD	__ul_mwc_on
#endif
	DECLARE_FUNCTION setjmp

	.global	longjmp
	NAME	longjmp
longjmp:
	PIC_LOAD v4

	@ We should be able to safely use v1-v6, since if a recursive
	@ call to longjmp does occur, then the v1-v6 are going to be
	@ safely restored to their current values.

	MOV	v1, a1
	MOV	v2, a2

#if __UNIXLIB_CHUNKED_STACK
	@ Restore the stack status at setjmp() time, and free any chunks
#ifndef __SOFTFP__
#ifdef __VFP_FP__
	ADD	sl, v1, #100
#else
	ADD	sl, v1, #84
#endif
#else
	ADD	sl, v1, #36
#endif
	LDMIA	sl, {sl, fp, sp}
	BL	__trim_stack	@ Destroys a1 - a4, ip, lr

	@ Make sure we free any alloca() memory blocks between the point
	@ of setjmp() and longjmp().
	LDR	a1, .L0 + 0	@ =__pthread_running_thread
 PICEQ "LDR	a1, [v4, a1]"
	LDR	a1, [a1]
	LDR	a2, [a1, #__PTHREAD_ALLOCA_OFFSET]
	LDR	a1, [v1], #4	@ a1 = new __pthread_running_thread->alloca
	TEQ	a1, a2
	BLNE	__gcc_alloca_longjmp_free
#endif

	LDR	a1, .L0 + 4	@ a1 = __ul_global
 PICEQ "LDR	a1, [v4, a1]"

#ifdef __ARM_EABI__
	@ 2026 (P17): with threads on other cores, C puts the hold back
	@ (and on another core leaves core 0's globals alone).
	LDR	a2, .L0 + 8		@ =__ul_mwc_on
 PICEQ "LDR	a2, [v4, a2]"
	LDR	a2, [a2]
	TEQ	a2, #0
	BEQ	0f
	MOV	a3, a1
	LDMIA	v1!, {a1, a2}
	@ 2026 (P168): siglongjmp out of a signal handler: off its stack
	@ first, as once the hold is let go of a thread switch may use it.
	LDR	a3, [a3, #GBL_EXECUTING_SIGNALHANDLER]
	TEQ	a3, #0
	BEQ	2f
	TEQ	a1, #0
#if defined(__SOFTFP__)
	LDREQ	sp, [v1, #8*4]
#elif defined(__VFP_FP__)
	LDREQ	sp, [v1, #8*8 + 8*4]
#endif
2:
	BL	__ul_jmp_restore
	B	1f
0:
#endif
	@ Restore __ul_global.executing_signalhandler
	LDR	lr, [v1], #4
	STR	lr, [a1, #GBL_EXECUTING_SIGNALHANDLER]

	@ Restore __ul_global.pthread_worksemaphore
	LDR	lr, [v1], #4
	LDR	a1, [a1, #GBL_PTH_CALLEVERY_RMA]
	STR	lr, [a1, #PTHREAD_CALLEVERY_RMA_WORKSEMAPHORE]
#ifdef __ARM_EABI__
1:
#endif

#ifndef __SOFTFP__
	@ Restore floating point registers
#ifdef __VFP_FP__
	VLDMIA	v1!, {d8-d15}
#else
	LFM	f4, 4, [v1], #4*12
#endif
#endif

	MOVS	a1, v2
	MOVEQ	a1, #1			@ longjmp can't return 0
	@ Technically there is a problem here if we should be
	@ moving to a higher processor mode, such as USR -> SVC
	LDMIA	v1, {v1, v2, v3, v4, v5, v6, sl, fp, sp, pc}
	DECLARE_FUNCTION longjmp

	.end
