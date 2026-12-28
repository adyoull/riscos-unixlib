/*
 * File taken from glibc 2.11.
 * Following changes were made:
 *   - None.
 */

/* wchar_t type related definitions.
   Copyright (C) 2000 Free Software Foundation, Inc.
   Copyright (c) 2026 Andrew Youll.
   This file is part of the GNU C Library.

   The GNU C Library is free software; you can redistribute it and/or
   modify it under the terms of the GNU Lesser General Public
   License as published by the Free Software Foundation; either
   version 2.1 of the License, or (at your option) any later version.

   The GNU C Library is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
   Lesser General Public License for more details.

   You should have received a copy of the GNU Lesser General Public
   License along with the GNU C Library; if not, write to the Free
   Software Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA
   02111-1307 USA.  */

#ifndef _BITS_WCHAR_H
#define _BITS_WCHAR_H	1

/* 2026 (H4): the compiler's own limits when it gives them.  GCC's
   wchar_t on ARM is unsigned int (0 to 0xffffffff), so the old signed
   limits were wrong there: Boost's integer_traits<wchar_t> failed to
   compile (a narrowing conversion of WCHAR_MIN).  */
#if defined __WCHAR_MIN__ && defined __WCHAR_MAX__
# define __WCHAR_MIN	__WCHAR_MIN__
# define __WCHAR_MAX	__WCHAR_MAX__
#else
# define __WCHAR_MIN	(-2147483647 - 1)
# define __WCHAR_MAX	(2147483647)
#endif

#endif	/* bits/wchar.h */
