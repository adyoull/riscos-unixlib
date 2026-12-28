@ 2026 (C11): the NEON loops for memchr and memcmp on long blocks.
@ Called from string/memchr.c and string/memcmp.c only when the
@ processor has NEON (internal/neon.h); those keep their word-at-a-time
@ code for short blocks and for processors without it.
@ Copyright (c) 2026 UnixLib Developers.
@ Copyright (c) 2026 Andrew Youll.
@
@ The callers load a byte of each page from ARM code before these read
@ it: a NEON load that is the first touch of a stack page ARMEABISupport
@ hasn't mapped yet can kill the program (M3).  Only d0-d5
@ (caller-saved), a1-a4 and ip are used.

#include "internal/asm_dec.s"

#if defined(__linux__) && defined(__ELF__)
.section .note.GNU-stack,"",%progbits
#endif

	.text
	.fpu	neon
	.arch	armv7a
	.object_arch armv4
	.arm

@ const void *__ul_neon_memchr32 (const void *p, int c, size_t blocks)
@ P is 32-byte aligned.  Searches BLOCKS blocks of 32 bytes for the byte
@ C and returns the address of the first block that holds it, or NULL.
@ A block is read only after the one before it had no match, and a
@ 32-byte aligned block never crosses a page, so nothing is read from a
@ page past the one holding the match (memchr may be given an N larger
@ than the object).
	.global	__ul_neon_memchr32
	NAME	__ul_neon_memchr32
__ul_neon_memchr32:
	cmp	a3, #0
	beq	2f
	vdup.8	q2, a2
1:	vld1.8	{d0-d3}, [a1:256]
	vceq.i8	q0, q0, q2
	vceq.i8	q1, q1, q2
	vorr	q0, q0, q1
	vorr	d0, d0, d1
	vmov	ip, a4, d0
	orrs	ip, ip, a4
	bxne	lr
	add	a1, a1, #32
	subs	a3, a3, #1
	bne	1b
2:	mov	a1, #0
	bx	lr
	DECLARE_FUNCTION __ul_neon_memchr32

@ const void *__ul_neon_memcmp16 (const void *a, const void *b, size_t chunks)
@ Compares CHUNKS chunks of 16 bytes at A and B (any alignment) and
@ returns the address in A of the first chunk that differs, or
@ A + 16 * CHUNKS if none does.
	.global	__ul_neon_memcmp16
	NAME	__ul_neon_memcmp16
__ul_neon_memcmp16:
	cmp	a3, #0
	bxeq	lr
1:	vld1.8	{d0-d1}, [a1]
	vld1.8	{d2-d3}, [a2]
	veor	q0, q0, q1
	vorr	d0, d0, d1
	vmov	ip, a4, d0
	orrs	ip, ip, a4
	bxne	lr
	add	a1, a1, #16
	add	a2, a2, #16
	subs	a3, a3, #1
	bne	1b
	bx	lr
	DECLARE_FUNCTION __ul_neon_memcmp16

	.end
