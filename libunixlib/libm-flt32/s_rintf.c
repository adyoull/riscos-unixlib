/* s_rintf.c -- float version of s_rint.c.
 * Conversion to float by Ian Lance Taylor, Cygnus Support, ian@cygnus.com.
 */

/*
 * ====================================================
 * Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved.
 * Copyright (c) 2026 Andrew Youll.
 *
 * Developed at SunPro, a Sun Microsystems, Inc. business.
 * Permission to use, copy, modify, and distribute this
 * software is freely granted, provided that this notice 
 * is preserved.
 * ====================================================
 */

#if defined(LIBM_SCCS) && !defined(lint)
static char rcsid[] = "$NetBSD: s_rintf.c,v 1.4 1995/05/10 20:48:06 jtc Exp $";
#endif

#include "math.h"
#include "math_private.h"

#ifdef __STDC__
static const float
#else
static float 
#endif
TWO23[2]={
  8.3886080000e+06, /* 0x4b000000 */
 -8.3886080000e+06, /* 0xcb000000 */
};

#ifdef __STDC__
	float __rintf(float x)
#else
	float __rintf(x)
	float x;
#endif
{
	int32_t i0,j0,sx;
	float w,t;
	GET_FLOAT_WORD(i0,x);
	sx = (i0>>31)&1;
	j0 = ((i0>>23)&0xff)-0x7f;
	if(j0>=23) {
	    if(j0==0x80) return x+x;	/* inf or NaN */
	    else return x;		/* x is integral */
	}
	/* 2026 (P166): the exact sum is rounded once here, so x goes in as
	   it is.  fdlibm first folded x's low bits into one, against
	   double rounding in wider registers; for |x| from 2^21 to 2^22
	   that bit was shifted out: rintf (2097152.75) gave 2097152.
	   (glibc dropped it too.)  */
	w = TWO23[sx]+x;
	t = w-TWO23[sx];
	if(j0<0) {			/* the sign of a zero */
	    GET_FLOAT_WORD(i0,t);
	    SET_FLOAT_WORD(t,(i0&0x7fffffff)|(sx<<31));
	}
	return t;
}
weak_alias (__rintf, rintf)
