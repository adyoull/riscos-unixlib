/* UnixLib modifications made:
   - Disabled all function calls and defines which we don't support yet.
   - 2026 (P65): all of them supported again (not for SCL), and musl's
     __freadahead, __freadptr, __freadptrinc and __fseterr added.
 */

/* Functions to access FILE structure internals.
   Copyright (C) 2000, 2001, 2003 Free Software Foundation, Inc.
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

/* This header contains the same definitions as the header of the same name
   on Sun's Solaris OS.  */

#ifndef _STDIO_EXT_H
#define _STDIO_EXT_H	1

#include <stdio.h>

enum
{
  /* Query current state of the locking status.  */
  FSETLOCKING_QUERY = 0,
#define FSETLOCKING_QUERY	FSETLOCKING_QUERY
  /* The library protects all uses of the stream functions, except for
     uses of the *_unlocked functions, by calls equivalent to flockfile().  */
  FSETLOCKING_INTERNAL,
#define FSETLOCKING_INTERNAL	FSETLOCKING_INTERNAL
  /* The user will take care of locking.  */
  FSETLOCKING_BYCALLER
#define FSETLOCKING_BYCALLER	FSETLOCKING_BYCALLER
};


__BEGIN_DECLS

/* 2026 (P65): all of glibc's functions here, and musl's four, so that a
   program (gnulib's freading, fseterr, freadahead, freadptr, fpending,
   fpurge, close_stdout ...) need not know UnixLib's FILE.  Requested by
   the GNU Octave port.

   UnixLib keeps a stream's input and output buffers apart and doesn't
   record which kind of operation came last.  So "the last operation was
   a read" (__freading) means: opened read-only, or there is input
   buffered (or pushed back by ungetc); "the last operation was a write"
   (__fwriting): opened write-only (or append-only), or there is output
   buffered and not yet written.  */

#ifndef __TARGET_SCL__
/* Return the size of the buffer of FP in bytes currently in use by
   the given stream.  */
extern size_t __fbufsize (FILE *__fp) __THROW;


/* Return non-zero value iff the stream FP is opened readonly, or if the
   last operation on the stream was a read operation.  */
extern int __freading (FILE *__fp) __THROW;

/* Return non-zero value iff the stream FP is opened write-only or
   append-only, or if the last operation on the stream was a write
   operation.  */
extern int __fwriting (FILE *__fp) __THROW;


/* Return non-zero value iff stream FP is not opened write-only or
   append-only.  */
extern int __freadable (FILE *__fp) __THROW;

/* Return non-zero value iff stream FP is not opened read-only.  */
extern int __fwritable (FILE *__fp) __THROW;


/* Return non-zero value iff the stream FP is line-buffered.  */
extern int __flbf (FILE *__fp) __THROW;
#endif


/* Discard all pending buffered I/O on the stream FP.  */
extern void __fpurge (FILE *__fp) __THROW;

#ifndef __TARGET_SCL__
/* Return amount of output in bytes pending on a stream FP.  */
extern size_t __fpending (FILE *__fp) __THROW;

/* Flush all line-buffered files.  */
extern void _flushlbf (void);


/* Set locking status of stream FP to TYPE.  UnixLib's streams always
   lock themselves: this returns FSETLOCKING_INTERNAL and changes
   nothing (glibc allows that).  */
extern int __fsetlocking (FILE *__fp, int __type) __THROW;

/* As musl: the number of bytes buffered for reading on FP (a character
   pushed back by ungetc included).  */
extern size_t __freadahead (FILE *__fp) __THROW;

/* As musl: the bytes buffered for reading on FP, and their number in
   *SIZEP; NULL (and *SIZEP not set) if there are none.  */
extern const char *__freadptr (FILE *__fp, size_t *__sizep) __THROW;

/* As musl: consume INC of the bytes __freadptr gave.  */
extern void __freadptrinc (FILE *__fp, size_t __inc) __THROW;

/* As musl: set FP's error indicator.  */
extern void __fseterr (FILE *__fp) __THROW;
#endif

__END_DECLS

#endif	/* stdio_ext.h */
