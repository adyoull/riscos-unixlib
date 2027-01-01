/* Doug Lea's malloc, modified for UnixLib.
   Copyright (c) 2005-2008 UnixLib Devlopers.
   Copyright (c) 2026 Andrew Youll.  */

/* Original version is public domain.  */

/* #define DEBUG 1 */

/*
   Functions for the malloc family.  See below for implementation details.

   Modified for UnixLib C library implementation for RISC OS by P.J.Burwood.
   (pjb@arcangel.dircon.co.uk).

   The following important changes have been made which require applying if
   a new version of this malloc is obtained from Doug Lea.
   HAVE_MREMAP is 1 rather than the default 0
   MORECORE_CLEARS is 0 rather than the default 1

   See the definitions of these macros for how I have changed them.

   Some notes about defaults silently overridden by other parts of UnixLib.
   These are not guaranteed correct, since that part of UnixLib may have
   changed, but examing the relevant part of UnixLib will reveal the picture.

   DEFAULT_MMAP_MAX has a default value of 64, but the mmap implementation
   will limit mmap allocations to 8.

   malloc_stats is commented out to removed stdio dependency, unless DEBUG
   is defined.

   Changes to reduce compiler warnings, without affecting the functionality.

*/

#include <internal/unix.h>
#include <internal/riscos-address.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <pthread.h>
#include <stdint.h>

#define HAVE_MMAP 1
#define HAVE_MREMAP 1

#define MMAP_CLEARS 0
#define MORECORE_CLEARS 0

#define malloc_getpagesize __ul_global.pagesize

#define MORECORE __internal_sbrk

/* Support multiple threads.  */
#define USE_MALLOC_LOCK 1

/*
  This is a version (aka dlmalloc) of malloc/free/realloc written by
  Doug Lea and released to the public domain.  Use, modify, and
  redistribute this code without permission or acknowledgement in any
  way you wish.  Send questions, comments, complaints, performance
  data, etc to dl@cs.oswego.edu

* VERSION 2.7.2 Sat Aug 17 09:07:30 2002  Doug Lea  (dl at gee)

   Note: There may be an updated version of this malloc obtainable at
           ftp://gee.cs.oswego.edu/pub/misc/malloc.c
         Check before installing!

* Quickstart

  This library is all in one file to simplify the most common usage:
  ftp it, compile it (-O), and link it into another program. All
  of the compile-time options default to reasonable values for use on
  most unix platforms. Compile -DWIN32 for reasonable defaults on windows.
  You might later want to step through various compile-time and dynamic
  tuning options.

  For convenience, an include file for code using this malloc is at:
     ftp://gee.cs.oswego.edu/pub/misc/malloc-2.7.1.h
  You don't really need this .h file unless you call functions not
  defined in your system include files.  The .h file contains only the
  excerpts from this file needed for using this malloc on ANSI C/C++
  systems, so long as you haven't changed compile-time options about
  naming and tuning parameters.  If you do, then you can create your
  own malloc.h that does include all settings by cutting at the point
  indicated below.

* Why use this malloc?

  This is not the fastest, most space-conserving, most portable, or
  most tunable malloc ever written. However it is among the fastest
  while also being among the most space-conserving, portable and tunable.
  Consistent balance across these factors results in a good general-purpose
  allocator for malloc-intensive programs.

  The main properties of the algorithms are:
  * For large (>= 512 bytes) requests, it is a pure best-fit allocator,
    with ties normally decided via FIFO (i.e. least recently used).
  * For small (<= 64 bytes by default) requests, it is a caching
    allocator, that maintains pools of quickly recycled chunks.
  * In between, and for combinations of large and small requests, it does
    the best it can trying to meet both goals at once.
  * For very large requests (>= 128KB by default), it relies on system
    memory mapping facilities, if supported.

  For a longer but slightly out of date high-level description, see
     http://gee.cs.oswego.edu/dl/html/malloc.html

  You may already by default be using a C library containing a malloc
  that is  based on some version of this malloc (for example in
  linux). You might still want to use the one in this file in order to
  customize settings or to avoid overheads associated with library
  versions.

* Contents, described in more detail in "description of public routines" below.

  Standard (ANSI/SVID/...)  functions:
    malloc(size_t n);
    calloc(size_t n_elements, size_t element_size);
    free(Void_t* p);
    realloc(Void_t* p, size_t n);
    memalign(size_t alignment, size_t n);
    valloc(size_t n);
    mallinfo()
    mallopt(int parameter_number, int parameter_value)

  Additional functions:
    independent_calloc(size_t n_elements, size_t size, Void_t* chunks[]);
    independent_comalloc(size_t n_elements, size_t sizes[], Void_t* chunks[]);
    pvalloc(size_t n);
    cfree(Void_t* p);
    malloc_trim(size_t pad);
    malloc_usable_size(Void_t* p);
    malloc_stats();

* Vital statistics:

  Supported pointer representation:       4 or 8 bytes
  Supported size_t  representation:       4 or 8 bytes
       Note that size_t is allowed to be 4 bytes even if pointers are 8.
       You can adjust this by defining INTERNAL_SIZE_T

  Alignment:                              2 * sizeof(size_t) (default)
       (i.e., 8 byte alignment with 4byte size_t). This suffices for
       nearly all current machines and C compilers. However, you can
       define MALLOC_ALIGNMENT to be wider than this if necessary.

  Minimum overhead per allocated chunk:   4 or 8 bytes
       Each malloced chunk has a hidden word of overhead holding size
       and status information.

  Minimum allocated size: 4-byte ptrs:  16 bytes    (including 4 overhead)
                          8-byte ptrs:  24/32 bytes (including, 4/8 overhead)

       When a chunk is freed, 12 (for 4byte ptrs) or 20 (for 8 byte
       ptrs but 4 byte size) or 24 (for 8/8) additional bytes are
       needed; 4 (8) for a trailing size field and 8 (16) bytes for
       free list pointers. Thus, the minimum allocatable size is
       16/24/32 bytes.

       Even a request for zero bytes (i.e., malloc(0)) returns a
       pointer to something of the minimum allocatable size.

       The maximum overhead wastage (i.e., number of extra bytes
       allocated than were requested in malloc) is less than or equal
       to the minimum size, except for requests >= mmap_threshold that
       are serviced via mmap(), where the worst case wastage is 2 *
       sizeof(size_t) bytes plus the remainder from a system page (the
       minimal mmap unit); typically 4096 or 8192 bytes.

  Maximum allocated size:  4-byte size_t: 2^32 minus about two pages
                           8-byte size_t: 2^64 minus about two pages

       It is assumed that (possibly signed) size_t values suffice to
       represent chunk sizes. `Possibly signed' is due to the fact
       that `size_t' may be defined on a system as either a signed or
       an unsigned type. The ISO C standard says that it must be
       unsigned, but a few systems are known not to adhere to this.
       Additionally, even when size_t is unsigned, sbrk (which is by
       default used to obtain memory from system) accepts signed
       arguments, and may not be able to handle size_t-wide arguments
       with negative sign bit.  Generally, values that would
       appear as negative after accounting for overhead and alignment
       are supported only via mmap(), which does not have this
       limitation.

       Requests for sizes outside the allowed range will perform an optional
       failure action and then return null. (Requests may also
       also fail because a system is out of memory.)

  Thread-safety: NOT thread-safe unless USE_MALLOC_LOCK defined

       When USE_MALLOC_LOCK is defined, wrappers are created to
       surround every public call with either a pthread mutex or
       a win32 spinlock (depending on WIN32). This is not
       especially fast, and can be a major bottleneck.
       It is designed only to provide minimal protection
       in concurrent environments, and to provide a basis for
       extensions.  If you are using malloc in a concurrent program,
       you would be far better off obtaining ptmalloc, which is
       derived from a version of this malloc, and is well-tuned for
       concurrent programs. (See http://www.malloc.de) Note that
       even when USE_MALLOC_LOCK is defined, you can can guarantee
       full thread-safety only if no threads acquire memory through
       direct calls to MORECORE or other system-level allocators.

  Compliance: I believe it is compliant with the 1997 Single Unix Specification
       (See http://www.opennc.org). Also SVID/XPG, ANSI C, and probably
       others as well.

* Synopsis of compile-time options:

    People have reported using previous versions of this malloc on all
    versions of Unix, sometimes by tweaking some of the defines
    below. It has been tested most extensively on Solaris and
    Linux. It is also reported to work on WIN32 platforms.
    People also report using it in stand-alone embedded systems.

    The implementation is in straight, hand-tuned ANSI C.  It is not
    at all modular. (Sorry!)  It uses a lot of macros.  To be at all
    usable, this code should be compiled using an optimizing compiler
    (for example gcc -O3) that can simplify expressions and control
    paths. (FAQ: some macros import variables as arguments rather than
    declare locals because people reported that some debuggers
    otherwise get confused.)

    OPTION                     DEFAULT VALUE

    Compilation Environment options:

    __STD_C                    derived from C compiler defines
    WIN32                      NOT defined
    HAVE_MEMCPY                defined
    USE_MEMCPY                 1 if HAVE_MEMCPY is defined
    HAVE_MMAP                  defined as 1
    MMAP_CLEARS                1
    HAVE_MREMAP                0 unless linux defined
    malloc_getpagesize         derived from system #includes, or 4096 if not
    HAVE_USR_INCLUDE_MALLOC_H  NOT defined
    LACKS_UNISTD_H             NOT defined unless WIN32
    LACKS_SYS_PARAM_H          NOT defined unless WIN32
    LACKS_SYS_MMAN_H           NOT defined unless WIN32
    LACKS_FCNTL_H              NOT defined

    Changing default word sizes:

    INTERNAL_SIZE_T            size_t
    MALLOC_ALIGNMENT           2 * sizeof(INTERNAL_SIZE_T)
    PTR_UINT                   unsigned long
    CHUNK_SIZE_T               unsigned long

    Configuration and functionality options:

    USE_DL_PREFIX              NOT defined
    USE_PUBLIC_MALLOC_WRAPPERS NOT defined
    USE_MALLOC_LOCK            NOT defined
    DEBUG                      NOT defined
    REALLOC_ZERO_BYTES_FREES   NOT defined
    MALLOC_FAILURE_ACTION      errno = ENOMEM, if __STD_C defined, else no-op
    TRIM_FASTBINS              0
    FIRST_SORTED_BIN_SIZE      512

    Options for customizing MORECORE:

    MORECORE                   sbrk
    MORECORE_CONTIGUOUS        1
    MORECORE_CANNOT_TRIM       NOT defined
    MMAP_AS_MORECORE_SIZE      (1024 * 1024)

    Tuning options that are also dynamically changeable via mallopt:

    DEFAULT_MXFAST             64
    DEFAULT_TRIM_THRESHOLD     256 * 1024
    DEFAULT_TOP_PAD            0
    DEFAULT_MMAP_THRESHOLD     256 * 1024
    DEFAULT_MMAP_MAX           65536

    There are several other #defined constants and macros that you
    probably don't want to touch unless you are extending or adapting malloc.
*/


#define __STD_C     1

/*
  Void_t* is the pointer type that malloc should say it returns
*/

#ifndef Void_t
#define Void_t      void
#endif /*Void_t*/

#include <stddef.h>   /* for size_t */

#ifdef __cplusplus
extern "C" {
#endif

/* define LACKS_UNISTD_H if your system does not have a <unistd.h>. */

/* #define  LACKS_UNISTD_H */

#include <unistd.h>

/* define LACKS_SYS_PARAM_H if your system does not have a <sys/param.h>. */

/* #define  LACKS_SYS_PARAM_H */


#if defined(DEBUG) || !defined(__riscos)
#include <stdio.h>    /* needed for malloc_stats */
#endif
#include <errno.h>    /* needed for optional MALLOC_FAILURE_ACTION */


/*
  Debugging:

  Because freed chunks may be overwritten with bookkeeping fields, this
  malloc will often die when freed memory is overwritten by user
  programs.  This can be very effective (albeit in an annoying way)
  in helping track down dangling pointers.

  If you compile with -DDEBUG, a number of assertion checks are
  enabled that will catch more memory errors. You probably won't be
  able to make much sense of the actual assertion errors, but they
  should help you locate incorrectly overwritten memory.  The
  checking is fairly extensive, and will slow down execution
  noticeably. Calling malloc_stats or mallinfo with DEBUG set will
  attempt to check every non-mmapped allocated and free chunk in the
  course of computing the summmaries. (By nature, mmapped regions
  cannot be checked very much automatically.)

  Setting DEBUG may also be helpful if you are trying to modify
  this code. The assertions in the check routines spell out in more
  detail the assumptions and invariants underlying the algorithms.

  Setting DEBUG does NOT provide an automated mechanism for checking
  that all accesses to malloced memory stay within their
  bounds. However, there are several add-ons and adaptations of this
  or other mallocs available that do this.
*/

#ifndef DEBUG
#define DEBUG 0
#endif

#if DEBUG
#include <assert.h>
#else
#define assert(x) ((void)0)
#endif

/*
  The unsigned integer type used for comparing any two chunk sizes.
  This should be at least as wide as size_t, but should not be signed.
*/

#ifndef CHUNK_SIZE_T
#define CHUNK_SIZE_T unsigned long
#endif

/*
  The unsigned integer type used to hold addresses when they are are
  manipulated as integers. Except that it is not defined on all
  systems, intptr_t would suffice.
*/
#ifndef PTR_UINT
#define PTR_UINT unsigned long
#endif


/*
  INTERNAL_SIZE_T is the word-size used for internal bookkeeping
  of chunk sizes.

  The default version is the same as size_t.

  While not strictly necessary, it is best to define this as an
  unsigned type, even if size_t is a signed type. This may avoid some
  artificial size limitations on some systems.

  On a 64-bit machine, you may be able to reduce malloc overhead by
  defining INTERNAL_SIZE_T to be a 32 bit `unsigned int' at the
  expense of not being able to handle more than 2^32 of malloced
  space. If this limitation is acceptable, you are encouraged to set
  this unless you are on a platform requiring 16byte alignments. In
  this case the alignment requirements turn out to negate any
  potential advantages of decreasing size_t word size.

  Implementors: Beware of the possible combinations of:
     - INTERNAL_SIZE_T might be signed or unsigned, might be 32 or 64 bits,
       and might be the same width as int or as long
     - size_t might have different width and signedness as INTERNAL_SIZE_T
     - int and long might be 32 or 64 bits, and might be the same width
  To deal with this, most comparisons and difference computations
  among INTERNAL_SIZE_Ts should cast them to CHUNK_SIZE_T, being
  aware of the fact that casting an unsigned int to a wider long does
  not sign-extend. (This also makes checking for negative numbers
  awkward.) Some of these casts result in harmless compiler warnings
  on some systems.
*/

#ifndef INTERNAL_SIZE_T
#define INTERNAL_SIZE_T size_t
#endif

/* The corresponding word size */
#define SIZE_SZ                (sizeof(INTERNAL_SIZE_T))



/*
  MALLOC_ALIGNMENT is the minimum alignment for malloc'ed chunks.
  It must be a power of two at least 2 * SIZE_SZ, even on machines
  for which smaller alignments would suffice. It may be defined as
  larger than this though. Note however that code and data structures
  are optimized for the case of 8-byte alignment.
*/


#ifndef MALLOC_ALIGNMENT
#define MALLOC_ALIGNMENT       (2 * SIZE_SZ)
#endif

/* The corresponding bit mask value */
#define MALLOC_ALIGN_MASK      (MALLOC_ALIGNMENT - 1)



/*
  REALLOC_ZERO_BYTES_FREES should be set if a call to
  realloc with zero bytes should be the same as a call to free.
  Some people think it should. Otherwise, since this malloc
  returns a unique pointer for malloc(0), so does realloc(p, 0).
*/

/*   #define REALLOC_ZERO_BYTES_FREES */

/*
  TRIM_FASTBINS controls whether free() of a very small chunk can
  immediately lead to trimming. Setting to true (1) can reduce memory
  footprint, but will almost always slow down programs that use a lot
  of small chunks.

  Define this only if you are willing to give up some speed to more
  aggressively reduce system-level memory footprint when releasing
  memory in programs that use many small chunks.  You can get
  essentially the same effect by setting MXFAST to 0, but this can
  lead to even greater slowdowns in programs using many small chunks.
  TRIM_FASTBINS is an in-between compile-time option, that disables
  only those chunks bordering topmost memory from being placed in
  fastbins.
*/

#ifndef TRIM_FASTBINS
#define TRIM_FASTBINS  0
#endif


/*
  USE_DL_PREFIX will prefix all public routines with the string 'dl'.
  This is necessary when you only want to use this malloc in one part
  of a program, using your regular system malloc elsewhere.
*/

/* #define USE_DL_PREFIX */


/*
  USE_MALLOC_LOCK causes wrapper functions to surround each
  callable routine with pthread mutex lock/unlock.

  USE_MALLOC_LOCK forces USE_PUBLIC_MALLOC_WRAPPERS to be defined
*/


/* #define USE_MALLOC_LOCK */


/*
  If USE_PUBLIC_MALLOC_WRAPPERS is defined, every public routine is
  actually a wrapper function that first calls MALLOC_PREACTION, then
  calls the internal routine, and follows it with
  MALLOC_POSTACTION. This is needed for locking, but you can also use
  this, without USE_MALLOC_LOCK, for purposes of interception,
  instrumentation, etc. It is a sad fact that using wrappers often
  noticeably degrades performance of malloc-intensive programs.
*/

#ifdef USE_MALLOC_LOCK
#define USE_PUBLIC_MALLOC_WRAPPERS
#else
/* #define USE_PUBLIC_MALLOC_WRAPPERS */
#endif


/*
   Two-phase name translation.
   All of the actual routines are given mangled names.
   When wrappers are used, they become the public callable versions.
   When DL_PREFIX is used, the callable names are prefixed.
*/

#ifndef USE_PUBLIC_MALLOC_WRAPPERS
#define cALLOc      public_cALLOc
#define fREe        public_fREe
#define cFREe       public_cFREe
#define mALLOc      public_mALLOc
#define mEMALIGn    public_mEMALIGn
#define rEALLOc     public_rEALLOc
#define vALLOc      public_vALLOc
#define pVALLOc     public_pVALLOc
#define mALLINFo    public_mALLINFo
#define mALLOPt     public_mALLOPt
#define mTRIm       public_mTRIm
#define mSTATs      public_mSTATs
#define mUSABLe     public_mUSABLe
#define iCALLOc     public_iCALLOc
#define iCOMALLOc   public_iCOMALLOc
#endif

#ifdef USE_DL_PREFIX
#define public_cALLOc    dlcalloc
#define public_fREe      dlfree
#define public_cFREe     dlcfree
#define public_mALLOc    dlmalloc
#define public_mEMALIGn  dlmemalign
#define public_rEALLOc   dlrealloc
#define public_vALLOc    dlvalloc
#define public_pVALLOc   dlpvalloc
#define public_mALLINFo  dlmallinfo
#define public_mALLOPt   dlmallopt
#define public_mTRIm     dlmalloc_trim
#define public_mSTATs    dlmalloc_stats
#define public_mUSABLe   dlmalloc_usable_size
#define public_iCALLOc   dlindependent_calloc
#define public_iCOMALLOc dlindependent_comalloc
#else /* USE_DL_PREFIX */
#define public_cALLOc    calloc
#define public_fREe      free
#define public_cFREe     cfree
#define public_mALLOc    malloc
#define public_mEMALIGn  memalign
#define public_rEALLOc   realloc
#define public_vALLOc    valloc
#define public_pVALLOc   pvalloc
#define public_mALLINFo  mallinfo
#define public_mALLOPt   mallopt
#define public_mTRIm     malloc_trim
#define public_mSTATs    malloc_stats
#define public_mUSABLe   malloc_usable_size
#define public_iCALLOc   independent_calloc
#define public_iCOMALLOc independent_comalloc
#endif /* USE_DL_PREFIX */


/*
  HAVE_MEMCPY should be defined if you are not otherwise using
  ANSI STD C, but still have memcpy and memset in your C library
  and want to use them in calloc and realloc. Otherwise simple
  macro versions are defined below.

  USE_MEMCPY should be defined as 1 if you actually want to
  have memset and memcpy called. People report that the macro
  versions are faster than libc versions on some systems.

  Even if USE_MEMCPY is set to 1, loops to copy/clear small chunks
  (of <= 36 bytes) are manually unrolled in realloc and calloc.
*/

#define HAVE_MEMCPY

#ifndef USE_MEMCPY
#ifdef HAVE_MEMCPY
#define USE_MEMCPY 1
#else
#define USE_MEMCPY 0
#endif
#endif

#include <stdlib.h>

/*
  MALLOC_FAILURE_ACTION is the action to take before "return 0" when
  malloc fails to be able to return memory, either because memory is
  exhausted or because of illegal arguments.

  By default, sets errno if running on STD_C platform, else does nothing.
*/

#ifndef MALLOC_FAILURE_ACTION
#define MALLOC_FAILURE_ACTION errno = ENOMEM;
#else
#define MALLOC_FAILURE_ACTION
#endif

/*
  MORECORE-related declarations. By default, rely on sbrk
*/


/*
  MORECORE is the name of the routine to call to obtain more memory
  from the system.  See below for general guidance on writing
  alternative MORECORE functions, as well as a version for WIN32 and a
  sample version for pre-OSX macos.
*/

#ifndef MORECORE
#define MORECORE sbrk
#endif

/*
  MORECORE_FAILURE is the value returned upon failure of MORECORE
  as well as mmap. Since it cannot be an otherwise valid memory address,
  and must reflect values of standard sys calls, you probably ought not
  try to redefine it.
*/

#ifndef MORECORE_FAILURE
#define MORECORE_FAILURE (-1)
#endif

/*
  If MORECORE_CONTIGUOUS is true, take advantage of fact that
  consecutive calls to MORECORE with positive arguments always return
  contiguous increasing addresses.  This is true of unix sbrk.  Even
  if not defined, when regions happen to be contiguous, malloc will
  permit allocations spanning regions obtained from different
  calls. But defining this when applicable enables some stronger
  consistency checks and space efficiencies.
*/

#ifndef MORECORE_CONTIGUOUS
#define MORECORE_CONTIGUOUS 1
#endif

/*
  Define MORECORE_CANNOT_TRIM if your version of MORECORE
  cannot release space back to the system when given negative
  arguments. This is generally necessary only if you are using
  a hand-crafted MORECORE function that cannot handle negative arguments.
*/

/* #define MORECORE_CANNOT_TRIM */


/*
  Define HAVE_MMAP as true to optionally make malloc() use mmap() to
  allocate very large blocks.  These will be returned to the
  operating system immediately after a free(). Also, if mmap
  is available, it is used as a backup strategy in cases where
  MORECORE fails to provide space from system.

  This malloc is best tuned to work with mmap for large requests.
  If you do not have mmap, operations involving very large chunks (1MB
  or so) may be slower than you'd like.
*/

#ifndef HAVE_MMAP
#define HAVE_MMAP 1
#endif

#if HAVE_MMAP
/*
   Standard unix mmap using /dev/zero clears memory so calloc doesn't
   need to.
*/

#ifndef MMAP_CLEARS
#define MMAP_CLEARS 1
#endif

#else /* no mmap */
#ifndef MMAP_CLEARS
#define MMAP_CLEARS 0
#endif
#endif


/*
   MMAP_AS_MORECORE_SIZE is the minimum mmap size argument to use if
   sbrk fails, and mmap is used as a backup (which is done only if
   HAVE_MMAP).  The value must be a multiple of page size.  This
   backup strategy generally applies only when systems have "holes" in
   address space, so sbrk cannot perform contiguous expansion, but
   there is still space available on system.  On systems for which
   this is known to be useful (i.e. most linux kernels), this occurs
   only when programs allocate huge amounts of memory.  Between this,
   and the fact that mmap regions tend to be limited, the size should
   be large, to avoid too many mmap calls and thus avoid running out
   of kernel resources.
*/

#ifndef MMAP_AS_MORECORE_SIZE
#define MMAP_AS_MORECORE_SIZE (1024 * 1024)
#endif

/*
  Define HAVE_MREMAP to make realloc() use mremap() to re-allocate
  large blocks.  This is currently only possible on Linux with
  kernel versions newer than 1.3.77.
*/

#ifndef HAVE_MREMAP
#ifdef linux
#define HAVE_MREMAP 1
#else
#define HAVE_MREMAP 0
#endif

#endif /* HAVE_MMAP */

/*
  This version of malloc supports the standard SVID/XPG mallinfo
  routine that returns a struct containing usage properties and
  statistics. It should work on any SVID/XPG compliant system that has
  a /usr/include/malloc.h defining struct mallinfo. (If you'd like to
  install such a thing yourself, cut out the preliminary declarations
  as described above and below and save them in a malloc.h file. But
  there's no compelling reason to bother to do this.)

  The main declaration needed is the mallinfo struct that is returned
  (by-copy) by mallinfo().  The SVID/XPG malloinfo struct contains a
  bunch of fields that are not even meaningful in this version of
  malloc.  These fields are are instead filled by mallinfo() with
  other numbers that might be of interest.

  HAVE_USR_INCLUDE_MALLOC_H should be set if you have a
  /usr/include/malloc.h file that includes a declaration of struct
  mallinfo.  If so, it is included; else an SVID2/XPG2 compliant
  version is declared below.  These must be precisely the same for
  mallinfo() to work.  The original SVID version of this struct,
  defined on most systems with mallinfo, declares all fields as
  ints. But some others define as unsigned long. If your system
  defines the fields using a type of different width than listed here,
  you must #include your system version and #define
  HAVE_USR_INCLUDE_MALLOC_H.
*/

/* #define HAVE_USR_INCLUDE_MALLOC_H */


/* SVID2/XPG mallinfo structure: 2026 (P52), in <malloc.h>.  */

/*
  SVID/XPG defines four standard parameter numbers for mallopt,
  normally defined in malloc.h.  Only one of these (M_MXFAST) is used
  in this malloc. The others (M_NLBLKS, M_GRAIN, M_KEEP) don't apply,
  so setting them has no effect. But this malloc also supports other
  options in mallopt described below.
*/


/* ---------- description of public routines ------------ */

/*
  malloc(size_t n)
  Returns a pointer to a newly allocated chunk of at least n bytes, or null
  if no space is available. Additionally, on failure, errno is
  set to ENOMEM on ANSI C systems.

  If n is zero, malloc returns a minumum-sized chunk. (The minimum
  size is 16 bytes on most 32bit systems, and 24 or 32 bytes on 64bit
  systems.)  On most systems, size_t is an unsigned type, so calls
  with negative arguments are interpreted as requests for huge amounts
  of space, which will often fail. The maximum supported value of n
  differs across systems, but is in all cases less than the maximum
  representable value of a size_t.
*/
Void_t*  public_mALLOc(size_t);

/*
  free(Void_t* p)
  Releases the chunk of memory pointed to by p, that had been previously
  allocated using malloc or a related routine such as realloc.
  It has no effect if p is null. It can have arbitrary (i.e., bad!)
  effects if p has already been freed.

  Unless disabled (using mallopt), freeing very large spaces will
  when possible, automatically trigger operations that give
  back unused memory to the system, thus reducing program footprint.
*/
void     public_fREe(Void_t*);

/*
  calloc(size_t n_elements, size_t element_size);
  Returns a pointer to n_elements * element_size bytes, with all locations
  set to zero.
*/
Void_t*  public_cALLOc(size_t, size_t);

/*
  realloc(Void_t* p, size_t n)
  Returns a pointer to a chunk of size n that contains the same data
  as does chunk p up to the minimum of (n, p's size) bytes, or null
  if no space is available.

  The returned pointer may or may not be the same as p. The algorithm
  prefers extending p when possible, otherwise it employs the
  equivalent of a malloc-copy-free sequence.

  If p is null, realloc is equivalent to malloc.

  If space is not available, realloc returns null, errno is set (if on
  ANSI) and p is NOT freed.

  if n is for fewer bytes than already held by p, the newly unused
  space is lopped off and freed if possible.  Unless the #define
  REALLOC_ZERO_BYTES_FREES is set, realloc with a size argument of
  zero (re)allocates a minimum-sized chunk.

  Large chunks that were internally obtained via mmap will always
  be reallocated using malloc-copy-free sequences unless
  the system supports MREMAP (currently only linux).

  The old unix realloc convention of allowing the last-free'd chunk
  to be used as an argument to realloc is not supported.
*/
Void_t*  public_rEALLOc(Void_t*, size_t);

/*
  memalign(size_t alignment, size_t n);
  Returns a pointer to a newly allocated chunk of n bytes, aligned
  in accord with the alignment argument.

  The alignment argument should be a power of two. If the argument is
  not a power of two, the nearest greater power is used.
  8-byte alignment is guaranteed by normal malloc calls, so don't
  bother calling memalign with an argument of 8 or less.

  Overreliance on memalign is a sure way to fragment space.
*/
Void_t*  public_mEMALIGn(size_t, size_t);

/*
  valloc(size_t n);
  Equivalent to memalign(pagesize, n), where pagesize is the page
  size of the system. If the pagesize is unknown, 4096 is used.
*/
Void_t*  public_vALLOc(size_t);


/*
  mallopt(int parameter_number, int parameter_value)
  Sets tunable parameters The format is to provide a
  (parameter-number, parameter-value) pair.  mallopt then sets the
  corresponding parameter to the argument value if it can (i.e., so
  long as the value is meaningful), and returns 1 if successful else
  0.  SVID/XPG/ANSI defines four standard param numbers for mallopt,
  normally defined in malloc.h.  Only one of these (M_MXFAST) is used
  in this malloc. The others (M_NLBLKS, M_GRAIN, M_KEEP) don't apply,
  so setting them has no effect. But this malloc also supports four
  other options in mallopt. See below for details.  Briefly, supported
  parameters are as follows (listed defaults are for "typical"
  configurations).

  Symbol            param #   default    allowed param values
  M_MXFAST          1         64         0-80  (0 disables fastbins)
  M_TRIM_THRESHOLD -1         256*1024   any   (-1U disables trimming)
  M_TOP_PAD        -2         0          any
  M_MMAP_THRESHOLD -3         256*1024   any   (or 0 if no MMAP support)
  M_MMAP_MAX       -4         65536      any   (0 disables use of mmap)
*/
int      public_mALLOPt(int, int);


/*
  mallinfo()
  Returns (by copy) a struct containing various summary statistics:

  arena:     current total non-mmapped bytes allocated from system
  ordblks:   the number of free chunks
  smblks:    the number of fastbin blocks (i.e., small chunks that
               have been freed but not use resused or consolidated)
  hblks:     current number of mmapped regions
  hblkhd:    total bytes held in mmapped regions
  usmblks:   the maximum total allocated space. This will be greater
                than current total if trimming has occurred.
  fsmblks:   total bytes held in fastbin blocks
  uordblks:  current total allocated space (normal or mmapped)
  fordblks:  total free space
  keepcost:  the maximum number of bytes that could ideally be released
               back to system via malloc_trim. ("ideally" means that
               it ignores page restrictions etc.)

  Because these fields are ints, but internal bookkeeping may
  be kept as longs, the reported values may wrap around zero and
  thus be inaccurate.
*/
struct mallinfo public_mALLINFo(void);

/*
  independent_calloc(size_t n_elements, size_t element_size, Void_t* chunks[]);

  independent_calloc is similar to calloc, but instead of returning a
  single cleared space, it returns an array of pointers to n_elements
  independent elements that can hold contents of size elem_size, each
  of which starts out cleared, and can be independently freed,
  realloc'ed etc. The elements are guaranteed to be adjacently
  allocated (this is not guaranteed to occur with multiple callocs or
  mallocs), which may also improve cache locality in some
  applications.

  The "chunks" argument is optional (i.e., may be null, which is
  probably the most typical usage). If it is null, the returned array
  is itself dynamically allocated and should also be freed when it is
  no longer needed. Otherwise, the chunks array must be of at least
  n_elements in length. It is filled in with the pointers to the
  chunks.

  In either case, independent_calloc returns this pointer array, or
  null if the allocation failed.  If n_elements is zero and "chunks"
  is null, it returns a chunk representing an array with zero elements
  (which should be freed if not wanted).

  Each element must be individually freed when it is no longer
  needed. If you'd like to instead be able to free all at once, you
  should instead use regular calloc and assign pointers into this
  space to represent elements.  (In this case though, you cannot
  independently free elements.)

  independent_calloc simplifies and speeds up implementations of many
  kinds of pools.  It may also be useful when constructing large data
  structures that initially have a fixed number of fixed-sized nodes,
  but the number is not known at compile time, and some of the nodes
  may later need to be freed. For example:

  struct Node { int item; struct Node* next; };

  struct Node* build_list() {
    struct Node** pool;
    int n = read_number_of_nodes_needed();
    if (n <= 0) return 0;
    pool = (struct Node**)(independent_calloc(n, sizeof(struct Node), 0);
    if (pool == 0) die();
    // organize into a linked list...
    struct Node* first = pool[0];
    for (i = 0; i < n-1; ++i)
      pool[i]->next = pool[i+1];
    free(pool);     // Can now free the array (or not, if it is needed later)
    return first;
  }
*/
Void_t** public_iCALLOc(size_t, size_t, Void_t**);

/*
  independent_comalloc(size_t n_elements, size_t sizes[], Void_t* chunks[]);

  independent_comalloc allocates, all at once, a set of n_elements
  chunks with sizes indicated in the "sizes" array.    It returns
  an array of pointers to these elements, each of which can be
  independently freed, realloc'ed etc. The elements are guaranteed to
  be adjacently allocated (this is not guaranteed to occur with
  multiple callocs or mallocs), which may also improve cache locality
  in some applications.

  The "chunks" argument is optional (i.e., may be null). If it is null
  the returned array is itself dynamically allocated and should also
  be freed when it is no longer needed. Otherwise, the chunks array
  must be of at least n_elements in length. It is filled in with the
  pointers to the chunks.

  In either case, independent_comalloc returns this pointer array, or
  null if the allocation failed.  If n_elements is zero and chunks is
  null, it returns a chunk representing an array with zero elements
  (which should be freed if not wanted).

  Each element must be individually freed when it is no longer
  needed. If you'd like to instead be able to free all at once, you
  should instead use a single regular malloc, and assign pointers at
  particular offsets in the aggregate space. (In this case though, you
  cannot independently free elements.)

  independent_comallac differs from independent_calloc in that each
  element may have a different size, and also that it does not
  automatically clear elements.

  independent_comalloc can be used to speed up allocation in cases
  where several structs or objects must always be allocated at the
  same time.  For example:

  struct Head { ... }
  struct Foot { ... }

  void send_message(char* msg) {
    int msglen = strlen(msg);
    size_t sizes[3] = { sizeof(struct Head), msglen, sizeof(struct Foot) };
    void* chunks[3];
    if (independent_comalloc(3, sizes, chunks) == 0)
      die();
    struct Head* head = (struct Head*)(chunks[0]);
    char*        body = (char*)(chunks[1]);
    struct Foot* foot = (struct Foot*)(chunks[2]);
    // ...
  }

  In general though, independent_comalloc is worth using only for
  larger values of n_elements. For small values, you probably won't
  detect enough difference from series of malloc calls to bother.

  Overuse of independent_comalloc can increase overall memory usage,
  since it cannot reuse existing noncontiguous small chunks that
  might be available for some of the elements.
*/
Void_t** public_iCOMALLOc(size_t, size_t*, Void_t**);


/*
  pvalloc(size_t n);
  Equivalent to valloc(minimum-page-that-holds(n)), that is,
  round up n to nearest pagesize.
 */
Void_t*  public_pVALLOc(size_t);

/*
  cfree(Void_t* p);
  Equivalent to free(p).

  cfree is needed/defined on some systems that pair it with calloc,
  for odd historical reasons (such as: cfree is used in example
  code in the first edition of K&R).
*/
void     public_cFREe(Void_t*);

/*
  malloc_trim(size_t pad);

  If possible, gives memory back to the system (via negative
  arguments to sbrk) if there is unused memory at the `high' end of
  the malloc pool. You can call this after freeing large blocks of
  memory to potentially reduce the system-level memory requirements
  of a program. However, it cannot guarantee to reduce memory. Under
  some allocation patterns, some large free blocks of memory will be
  locked between two used chunks, so they cannot be given back to
  the system.

  The `pad' argument to malloc_trim represents the amount of free
  trailing space to leave untrimmed. If this argument is zero,
  only the minimum amount of memory to maintain internal data
  structures will be left (one page or less). Non-zero arguments
  can be supplied to maintain enough trailing space to service
  future expected allocations without having to re-obtain memory
  from the system.

  Malloc_trim returns 1 if it actually released any memory, else 0.
  On systems that do not support "negative sbrks", it will always
  rreturn 0.
*/
int      public_mTRIm(size_t);

/*
  malloc_usable_size(Void_t* p);

  Returns the number of bytes you can actually use in
  an allocated chunk, which may be more than you requested (although
  often not) due to alignment and minimum size constraints.
  You can use this many bytes without worrying about
  overwriting other allocated objects. This is not a particularly great
  programming practice. malloc_usable_size can be more useful in
  debugging and assertions, for example:

  p = malloc(n);
  assert(malloc_usable_size(p) >= 256);

*/
size_t   public_mUSABLe(Void_t*);

/*
  malloc_stats();
  Prints on stderr the amount of space obtained from the system (both
  via sbrk and mmap), the maximum amount (which may be more than
  current if malloc_trim and/or munmap got called), and the current
  number of bytes allocated via malloc (or realloc, etc) but not yet
  freed. Note that this is the number of bytes allocated, not the
  number requested. It will be larger than the number requested
  because of alignment and bookkeeping overhead. Because it includes
  alignment wastage as being in use, this figure may be greater than
  zero even when no user-level chunks are allocated.

  The reported current and maximum system memory can be inaccurate if
  a program makes other calls to system memory allocation functions
  (normally sbrk) outside of malloc.

  malloc_stats prints only the most commonly interesting statistics.
  More information can be obtained by calling mallinfo.

*/
void     public_mSTATs(void);

/* mallopt tuning options */

/*
  M_MXFAST is the maximum request size used for "fastbins", special bins
  that hold returned chunks without consolidating their spaces. This
  enables future requests for chunks of the same size to be handled
  very quickly, but can increase fragmentation, and thus increase the
  overall memory footprint of a program.

  This malloc manages fastbins very conservatively yet still
  efficiently, so fragmentation is rarely a problem for values less
  than or equal to the default.  The maximum supported value of MXFAST
  is 80. You wouldn't want it any higher than this anyway.  Fastbins
  are designed especially for use with many small structs, objects or
  strings -- the default handles structs/objects/arrays with sizes up
  to 16 4byte fields, or small strings representing words, tokens,
  etc. Using fastbins for larger objects normally worsens
  fragmentation without improving speed.

  M_MXFAST is set in REQUEST size units. It is internally used in
  chunksize units, which adds padding and alignment.  You can reduce
  M_MXFAST to 0 to disable all use of fastbins.  This causes the malloc
  algorithm to be a closer approximation of fifo-best-fit in all cases,
  not just for larger requests, but will generally cause it to be
  slower.
*/


/* M_MXFAST is a standard SVID/XPG tuning option, usually listed in malloc.h */
#ifndef M_MXFAST
#define M_MXFAST            1
#endif

#ifndef DEFAULT_MXFAST
#define DEFAULT_MXFAST     64
#endif


/*
  M_TRIM_THRESHOLD is the maximum amount of unused top-most memory
  to keep before releasing via malloc_trim in free().

  Automatic trimming is mainly useful in long-lived programs.
  Because trimming via sbrk can be slow on some systems, and can
  sometimes be wasteful (in cases where programs immediately
  afterward allocate more large chunks) the value should be high
  enough so that your overall system performance would improve by
  releasing this much memory.

  The trim threshold and the mmap control parameters (see below)
  can be traded off with one another. Trimming and mmapping are
  two different ways of releasing unused memory back to the
  system. Between these two, it is often possible to keep
  system-level demands of a long-lived program down to a bare
  minimum. For example, in one test suite of sessions measuring
  the XF86 X server on Linux, using a trim threshold of 128K and a
  mmap threshold of 192K led to near-minimal long term resource
  consumption.

  If you are using this malloc in a long-lived program, it should
  pay to experiment with these values.  As a rough guide, you
  might set to a value close to the average size of a process
  (program) running on your system.  Releasing this much memory
  would allow such a process to run in memory.  Generally, it's
  worth it to tune for trimming rather tham memory mapping when a
  program undergoes phases where several large chunks are
  allocated and released in ways that can reuse each other's
  storage, perhaps mixed with phases where there are no such
  chunks at all.  And in well-behaved long-lived programs,
  controlling release of large blocks via trimming versus mapping
  is usually faster.

  However, in most programs, these parameters serve mainly as
  protection against the system-level effects of carrying around
  massive amounts of unneeded memory. Since frequent calls to
  sbrk, mmap, and munmap otherwise degrade performance, the default
  parameters are set to relatively high values that serve only as
  safeguards.

  The trim value must be greater than page size to have any useful
  effect.  To disable trimming completely, you can set to
  (unsigned long)(-1)

  Trim settings interact with fastbin (MXFAST) settings: Unless
  TRIM_FASTBINS is defined, automatic trimming never takes place upon
  freeing a chunk with size less than or equal to MXFAST. Trimming is
  instead delayed until subsequent freeing of larger chunks. However,
  you can still force an attempted trim by calling malloc_trim.

  Also, trimming is not generally possible in cases where
  the main arena is obtained via mmap.

  Note that the trick some people use of mallocing a huge space and
  then freeing it at program startup, in an attempt to reserve system
  memory, doesn't have the intended effect under automatic trimming,
  since that memory will immediately be returned to the system.
*/

#define M_TRIM_THRESHOLD       -1

#ifndef DEFAULT_TRIM_THRESHOLD
#define DEFAULT_TRIM_THRESHOLD (256 * 1024)
#endif

/*
  M_TOP_PAD is the amount of extra `padding' space to allocate or
  retain whenever sbrk is called. It is used in two ways internally:

  * When sbrk is called to extend the top of the arena to satisfy
  a new malloc request, this much padding is added to the sbrk
  request.

  * When malloc_trim is called automatically from free(),
  it is used as the `pad' argument.

  In both cases, the actual amount of padding is rounded
  so that the end of the arena is always a system page boundary.

  The main reason for using padding is to avoid calling sbrk so
  often. Having even a small pad greatly reduces the likelihood
  that nearly every malloc request during program start-up (or
  after trimming) will invoke sbrk, which needlessly wastes
  time.

  Automatic rounding-up to page-size units is normally sufficient
  to avoid measurable overhead, so the default is 0.  However, in
  systems where sbrk is relatively slow, it can pay to increase
  this value, at the expense of carrying around more memory than
  the program needs.
*/

#define M_TOP_PAD              -2

#ifndef DEFAULT_TOP_PAD
#define DEFAULT_TOP_PAD        (0)
#endif

/*
  M_MMAP_THRESHOLD is the request size threshold for using mmap()
  to service a request. Requests of at least this size that cannot
  be allocated using already-existing space will be serviced via mmap.
  (If enough normal freed space already exists it is used instead.)

  Using mmap segregates relatively large chunks of memory so that
  they can be individually obtained and released from the host
  system. A request serviced through mmap is never reused by any
  other request (at least not directly; the system may just so
  happen to remap successive requests to the same locations).

  Segregating space in this way has the benefits that:

   1. Mmapped space can ALWAYS be individually released back
      to the system, which helps keep the system level memory
      demands of a long-lived program low.
   2. Mapped memory can never become `locked' between
      other chunks, as can happen with normally allocated chunks, which
      means that even trimming via malloc_trim would not release them.
   3. On some systems with "holes" in address spaces, mmap can obtain
      memory that sbrk cannot.

  However, it has the disadvantages that:

   1. The space cannot be reclaimed, consolidated, and then
      used to service later requests, as happens with normal chunks.
   2. It can lead to more wastage because of mmap page alignment
      requirements
   3. It causes malloc performance to be more dependent on host
      system memory management support routines which may vary in
      implementation quality and may impose arbitrary
      limitations. Generally, servicing a request via normal
      malloc steps is faster than going through a system's mmap.

  The advantages of mmap nearly always outweigh disadvantages for
  "large" chunks, but the value of "large" varies across systems.  The
  default is an empirically derived value that works well in most
  systems.
*/

#define M_MMAP_THRESHOLD      -3

#ifndef DEFAULT_MMAP_THRESHOLD
#define DEFAULT_MMAP_THRESHOLD (256 * 1024)
#endif

/*
  M_MMAP_MAX is the maximum number of requests to simultaneously
  service using mmap. This parameter exists because
. Some systems have a limited number of internal tables for
  use by mmap, and using more than a few of them may degrade
  performance.

  The default is set to a value that serves only as a safeguard.
  Setting to 0 disables use of mmap for servicing large requests.  If
  HAVE_MMAP is not set, the default value is 0, and attempts to set it
  to non-zero values in mallopt will fail.
*/

#define M_MMAP_MAX             -4

/* 2026: for ARMEABI (GCC 10) builds, don't service large requests with
   mmap().  Each mapping lives in an ARMEABISupport "mmap#N" dynamic area,
   and those were observed to leak (and not be released at program exit).
   Large blocks now come from the normal heap (the <prog>$Heap dynamic
   area), which UnixLib removes when the program exits.  */
/* 2026 (P37): ... but with the heap in a dynamic area, a request of at
   least __heap_big_threshold () bytes (16 MB) gets dynamic areas of its
   own from UnixLib (sys/brk.c), removed by free () and at exit; not
   ARMEABISupport's mmap.  Up to 32 such blocks at once.  If the areas
   can't be made, the request comes from the heap as before.  */
#if defined(__ARM_EABI__) && !defined(DEFAULT_MMAP_MAX)
#define DEFAULT_MMAP_MAX       (32)
#define UL_BIG_AREAS 1
/* 2026 (P54, from riscos-unixlib-web W42): and blocks of UL_MAP_MIN
   bytes and over that the heap's top can't take are mapped in UnixLib's
   own mmap area (sys/mman-pmp.c), so that free gives their memory back
   (the heap's areas never shrink but at the top); its cache of freed
   pages makes most such maps and frees cost no SWI.  Not with
   *Set UnixLib$MMap armeabi, nor if the area can't be made.  */
#define UL_MAP_MIN (64 * 1024)
extern int __pmp_available (void);
extern int __heap_big_blocks;	/* sys/brk.c (P37) */
extern int __pmp_mmap_holds (const void *addr, size_t len);
static int ul_map_state;	/* 0 not decided, 1 on, -1 off */
static CHUNK_SIZE_T ul_map_min = UL_MAP_MIN;
static int
ul_map_on (void)
{
  if (ul_map_state == 0)
    ul_map_state = __pmp_available () ? 1 : -1;
  return ul_map_state > 0;
}
/* 2026 (P152): the block's pages from the own area without zeroing them
   (malloc's memory needn't be zero; calloc zeroes what it hands out).
   If the area can't, mmap as before (which zeroes).  */
extern void *__pmp_mmap_nozero (size_t len);
static void *ul_map_nozero (size_t size);	/* below MMAP */
#endif

#ifndef DEFAULT_MMAP_MAX
#if HAVE_MMAP
#define DEFAULT_MMAP_MAX       (65536)
#else
#define DEFAULT_MMAP_MAX       (0)
#endif
#endif

#ifdef __cplusplus
};  /* end of extern "C" */
#endif

/*
  ========================================================================
  To make a fully customizable malloc.h header file, cut everything
  above this line, put into file malloc.h, edit to suit, and #include it
  on the next line, as well as in programs that use this malloc.
  ========================================================================
*/

/* #include "malloc.h" */

/* --------------------- public wrappers ---------------------- */

/*
  MALLOC_PREACTION and MALLOC_POSTACTION should be
  defined to return 0 on success, and nonzero on failure.
  The return value of MALLOC_POSTACTION is currently ignored
  in wrapper functions since there is no reasonable default
  action to take on failure.
*/

/* ------------- Optional versions of memcopy ---------------- */


/*
  Note: memcpy is ONLY invoked with non-overlapping regions,
  so the (usually slower) memmove is not needed.
*/

#define MALLOC_COPY(dest, src, nbytes)  memcpy(dest, src, nbytes)
#define MALLOC_ZERO(dest, nbytes)       memset(dest, 0,   nbytes)

/* ------------------ MMAP support ------------------  */


#if HAVE_MMAP

#ifndef LACKS_FCNTL_H
#include <fcntl.h>
#endif

#ifndef LACKS_SYS_MMAN_H
#include <sys/mman.h>
#endif

#if !defined(MAP_ANONYMOUS) && defined(MAP_ANON)
#define MAP_ANONYMOUS MAP_ANON
#endif

/*
   Nearly all versions of mmap support MAP_ANONYMOUS,
   so the following is unlikely to be needed, but is
   supplied just in case.
*/

#ifndef MAP_ANONYMOUS

static int dev_zero_fd = -1; /* Cached file descriptor for /dev/zero. */

#define MMAP(addr, size, prot, flags) ((dev_zero_fd < 0) ? \
 (dev_zero_fd = open("/dev/zero", O_RDWR), \
  mmap((addr), (size), (prot), (flags), dev_zero_fd, 0)) : \
   mmap((addr), (size), (prot), (flags), dev_zero_fd, 0))

#else

#define MMAP(addr, size, prot, flags) \
 (mmap((addr), (size), (prot), (flags)|MAP_ANONYMOUS, -1, 0))

#endif


#endif /* HAVE_MMAP */

#ifdef UL_BIG_AREAS
static int ul_malloc_zero_wanted (void);	/* (P158) below */

static void *
ul_map_nozero (size_t size)
{
  /* (P160) Zeroed, as before P152, unless *Set UnixLib$MallocZero 0
     (P158 made it a switch; P160 makes zeroed the default again).  */
  if (ul_malloc_zero_wanted ())
    return MMAP(0, size, PROT_READ|PROT_WRITE, MAP_PRIVATE);
  void *p = __pmp_mmap_nozero (size);
  if (p != (void *) -1 && p != (void *) -2)
    return p;
  return MMAP(0, size, PROT_READ|PROT_WRITE, MAP_PRIVATE);
}
#endif


/*
  -----------------------  Chunk representations -----------------------
*/


/*
  This struct declaration is misleading (but accurate and necessary).
  It declares a "view" into memory allowing access to necessary
  fields at known offsets from a given base. See explanation below.
*/

struct malloc_chunk {

  INTERNAL_SIZE_T      prev_size;  /* Size of previous chunk (if free).  */
  INTERNAL_SIZE_T      size;       /* Size in bytes, including overhead. */

  struct malloc_chunk* fd;         /* double links -- used only if free. */
  struct malloc_chunk* bk;

  /* 2026 (P53): large free chunks (MIN_LARGE_SIZE and over) only, so
     not part of MIN_CHUNK_SIZE.  In a large bin, the first chunk of each
     size links to the first of the next smaller and larger sizes (a ring
     through the bin's sizes), as in glibc; every other large free chunk,
     in a bin or the unsorted list, has fd_nextsize 0.  */
  struct malloc_chunk* fd_nextsize;
  struct malloc_chunk* bk_nextsize;
};


typedef struct malloc_chunk* mchunkptr;

/*
   malloc_chunk details:

    (The following includes lightly edited explanations by Colin Plumb.)

    Chunks of memory are maintained using a `boundary tag' method as
    described in e.g., Knuth or Standish.  (See the paper by Paul
    Wilson ftp://ftp.cs.utexas.edu/pub/garbage/allocsrv.ps for a
    survey of such techniques.)  Sizes of free chunks are stored both
    in the front of each chunk and at the end.  This makes
    consolidating fragmented chunks into bigger chunks very fast.  The
    size fields also hold bits representing whether chunks are free or
    in use.

    An allocated chunk looks like this:


    chunk-> +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
            |             Size of previous chunk, if allocated            | |
            +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
            |             Size of chunk, in bytes                         |P|
      mem-> +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
            |             User data starts here...                          .
            .                                                               .
            .             (malloc_usable_space() bytes)                     .
            .                                                               |
nextchunk-> +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
            |             Size of chunk                                     |
            +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+


    Where "chunk" is the front of the chunk for the purpose of most of
    the malloc code, but "mem" is the pointer that is returned to the
    user.  "Nextchunk" is the beginning of the next contiguous chunk.

    Chunks always begin on even word boundries, so the mem portion
    (which is returned to the user) is also on an even word boundary, and
    thus at least double-word aligned.

    Free chunks are stored in circular doubly-linked lists, and look like this:

    chunk-> +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
            |             Size of previous chunk                            |
            +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
    `head:' |             Size of chunk, in bytes                         |P|
      mem-> +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
            |             Forward pointer to next chunk in list             |
            +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
            |             Back pointer to previous chunk in list            |
            +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
            |             Unused space (may be 0 bytes long)                .
            .                                                               .
            .                                                               |
nextchunk-> +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
    `foot:' |             Size of chunk, in bytes                           |
            +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+

    The P (PREV_INUSE) bit, stored in the unused low-order bit of the
    chunk size (which is always a multiple of two words), is an in-use
    bit for the *previous* chunk.  If that bit is *clear*, then the
    word before the current chunk size contains the previous chunk
    size, and can be used to find the front of the previous chunk.
    The very first chunk allocated always has this bit set,
    preventing access to non-existent (or non-owned) memory. If
    prev_inuse is set for any given chunk, then you CANNOT determine
    the size of the previous chunk, and might even get a memory
    addressing fault when trying to do so.

    Note that the `foot' of the current chunk is actually represented
    as the prev_size of the NEXT chunk. This makes it easier to
    deal with alignments etc but can be very confusing when trying
    to extend or adapt this code.

    The two exceptions to all this are

     1. The special chunk `top' doesn't bother using the
        trailing size field since there is no next contiguous chunk
        that would have to index off it. After initialization, `top'
        is forced to always exist.  If it would become less than
        MINSIZE bytes long, it is replenished.

     2. Chunks allocated via mmap, which have the second-lowest-order
        bit (IS_MMAPPED) set in their size fields.  Because they are
        allocated one-by-one, each must contain its own trailing size field.

*/

/*
  ---------- Size and alignment checks and conversions ----------
*/

/* conversion from malloc headers to user pointers, and back */

#define chunk2mem(p)   ((Void_t*)((char*)(p) + 2*SIZE_SZ))
#define mem2chunk(mem) ((mchunkptr)(void*)((char*)(mem) - 2*SIZE_SZ))

/* The smallest possible chunk */
#define MIN_CHUNK_SIZE        (offsetof(struct malloc_chunk, fd_nextsize))

/* The smallest size we can malloc is an aligned minimal chunk */

#define MINSIZE  \
  (CHUNK_SIZE_T)(((MIN_CHUNK_SIZE+MALLOC_ALIGN_MASK) & ~MALLOC_ALIGN_MASK))

/* Check if m has acceptable alignment */

#define aligned_OK(m)  (((PTR_UINT)((m)) & (MALLOC_ALIGN_MASK)) == 0)


/*
   Check if a request is so large that it would wrap around zero when
   padded and aligned. To simplify some other code, the bound is made
   low enough so that adding MINSIZE will also not wrap around sero.
*/

#define REQUEST_OUT_OF_RANGE(req)                                 \
  ((CHUNK_SIZE_T)(req) >=                                        \
   (CHUNK_SIZE_T)(INTERNAL_SIZE_T)(-2 * MINSIZE))

/* pad request bytes into a usable size -- internal version */

#define request2size(req)                                         \
  (((req) + SIZE_SZ + MALLOC_ALIGN_MASK < MINSIZE)  ?             \
   MINSIZE :                                                      \
   ((req) + SIZE_SZ + MALLOC_ALIGN_MASK) & ~MALLOC_ALIGN_MASK)

/*  Same, except also perform argument check */

#define checked_request2size(req, sz)                             \
  if (REQUEST_OUT_OF_RANGE(req)) {                                \
    MALLOC_FAILURE_ACTION;                                        \
    return 0;                                                     \
  }                                                               \
  (sz) = request2size(req);

/*
  --------------- Physical chunk operations ---------------
*/


/* size field is or'ed with PREV_INUSE when previous adjacent chunk in use */
#define PREV_INUSE 0x1

/* extract inuse bit of previous chunk */
#define prev_inuse(p)       ((p)->size & PREV_INUSE)


/* size field is or'ed with IS_MMAPPED if the chunk was obtained with mmap() */
#define IS_MMAPPED 0x2

/* check for mmap()'ed chunk */
#define chunk_is_mmapped(p) ((p)->size & IS_MMAPPED)

/*
  Bits to mask off when extracting size

  Note: IS_MMAPPED is intentionally not masked off from size field in
  macros for which mmapped chunks should never be seen. This should
  cause helpful core dumps to occur if it is tried by accident by
  people extending or adapting this malloc.
*/
#define SIZE_BITS (PREV_INUSE|IS_MMAPPED)

/* Get size, ignoring use bits */
#define chunksize(p)         ((p)->size & ~(SIZE_BITS))


/* Ptr to next physical malloc_chunk. */
#define next_chunk(p) \
  ((mchunkptr)(void*)( ((char*)(p)) + ((p)->size & ~PREV_INUSE) ))

/* Ptr to previous physical malloc_chunk */
#define prev_chunk(p) \
  ((mchunkptr)(void*)( ((char*)(p)) - ((p)->prev_size) ))

/* Treat space at ptr + offset as a chunk */
#define chunk_at_offset(p, s)  ((mchunkptr)(void*)(((char*)(p)) + (s)))

/* extract p's inuse bit */
#define inuse(p)\
((((mchunkptr)(void*)(((char*)(p))+((p)->size & ~PREV_INUSE)))->size) & PREV_INUSE)

/* set/clear chunk as being inuse without otherwise disturbing */
#define set_inuse(p)\
  ((mchunkptr)(void*)(((char*)(p)) + \
  ((p)->size & ~PREV_INUSE)))->size |= PREV_INUSE

#define clear_inuse(p)\
  ((mchunkptr)(void*)(((char*)(p)) + \
  ((p)->size & ~PREV_INUSE)))->size &= ~(PREV_INUSE)


/* check/set/clear inuse bits in known places */
#define inuse_bit_at_offset(p, s)\
 (((mchunkptr)(void*)(((char*)(p)) + (s)))->size & PREV_INUSE)

#define set_inuse_bit_at_offset(p, s)\
 (((mchunkptr)(void*)(((char*)(p)) + (s)))->size |= PREV_INUSE)

#define clear_inuse_bit_at_offset(p, s)\
 (((mchunkptr)(void*)(((char*)(p)) + (s)))->size &= ~(PREV_INUSE))


/* Set size at head, without disturbing its use bit */
#define set_head_size(p, s)  ((p)->size = (((p)->size & PREV_INUSE) | (s)))

/* Set size/use field */
#define set_head(p, s)       ((p)->size = (s))

/* Set size at footer (only when chunk is not in use) */
#define set_foot(p, s) \
  (((mchunkptr)(void*)((char*)(p) + (s)))->prev_size = (s))


/*
  -------------------- Internal data structures --------------------

   All internal state is held in an instance of malloc_state defined
   below. There are no other static variables, except in two optional
   cases:
   * If USE_MALLOC_LOCK is defined, the mALLOC_MUTEx declared above.
   * If HAVE_MMAP is true, but mmap doesn't support
     MAP_ANONYMOUS, a dummy file descriptor for mmap.

   Beware of lots of tricks that minimize the total bookkeeping space
   requirements. The result is a little over 1K bytes (for 4byte
   pointers and size_t.)
*/

/*
  Bins

    An array of bin headers for free chunks. Each bin is doubly
    linked.  The bins are approximately proportionally (log) spaced.
    There are a lot of these bins (128). This may look excessive, but
    works very well in practice.  Most bins hold sizes that are
    unusual as malloc request sizes, but are more usual for fragments
    and consolidated sets of chunks, which is what these bins hold, so
    they can be found quickly.  All procedures maintain the invariant
    that no consolidated chunk physically borders another one, so each
    chunk in a list is known to be preceeded and followed by either
    inuse chunks or the ends of memory.

    Chunks in bins are kept in size order, with ties going to the
    approximately least recently used chunk. Ordering isn't needed
    for the small bins, which all contain the same-sized chunks, but
    facilitates best-fit allocation for larger chunks. These lists
    are just sequential. Keeping them in order almost never requires
    enough traversal to warrant using fancier ordered data
    structures.

    Chunks of the same size are linked with the most
    recently freed at the front, and allocations are taken from the
    back.  This results in LRU (FIFO) allocation order, which tends
    to give each chunk an equal opportunity to be consolidated with
    adjacent freed chunks, resulting in larger free chunks and less
    fragmentation.

    To simplify use in double-linked lists, each bin header acts
    as a malloc_chunk. This avoids special-casing for headers.
    But to conserve space and improve locality, we allocate
    only the fd/bk pointers of bins, and then use repositioning tricks
    to treat these as the fields of a malloc_chunk*.
*/

typedef struct malloc_chunk* mbinptr;

/* addressing -- note that bin_at(0) does not exist */
#define bin_at(m, i) ((mbinptr)(void*)((char*)&((m)->bins[(i)<<1]) - (SIZE_SZ<<1)))

/* analog of ++bin */
#define next_bin(b)  ((mbinptr)(void*)((char*)(b) + (sizeof(mchunkptr)<<1)))

/* Reminders about list directionality within bins */
#define first(b)     ((b)->fd)
#define last(b)      ((b)->bk)

/* Take a chunk off a bin list */
#define unlink(P, BK, FD) {                                            \
  FD = P->fd;                                                          \
  BK = P->bk;                                                          \
  FD->bk = BK;                                                         \
  BK->fd = FD;                                                         \
  if (!in_smallbin_range (chunksize (P)) && P->fd_nextsize != 0)       \
    unlink_nextsize (av, P, FD);                                       \
}

/* 2026 (P53): a large chunk going into the unsorted list (or anywhere
   but a large bin's size ring) has no size links.  */
#define clear_nextsize(P, SZ)                                          \
  do { if (!in_smallbin_range (SZ)) (P)->fd_nextsize = 0; } while (0)

/*
  Indexing

    Bins for sizes < 512 bytes contain chunks of all the same size, spaced
    8 bytes apart. Larger bins are approximately logarithmically spaced:

    64 bins of size       8
    32 bins of size      64
    16 bins of size     512
     8 bins of size    4096
     4 bins of size   32768
     2 bins of size  262144
     1 bin  of size what's left

    The bins top out around 1MB because we expect to service large
    requests via mmap.
*/

/* 2026 (P53): 128 bins, not 96: 8 a power of two from 256 bytes to
   64 KB (bins 32 to 95), 4 from 64 KB to 16 MB (96 to 127), so the
   sizes WebKit's DOM, strings and styles churn are spread over twice as
   many bins.  */
#define NBINS             128
#define NSMALLBINS         32
#define SMALLBIN_WIDTH      8
#define MIN_LARGE_SIZE    256

#define in_smallbin_range(sz)  \
  ((CHUNK_SIZE_T)(sz) < (CHUNK_SIZE_T)MIN_LARGE_SIZE)

#define smallbin_index(sz)     (((unsigned)(sz)) >> 3)

/*
  Compute index for size. We expect this to be inlined when
  compiled with optimization, else not, which works out well.
*/
static int largebin_index(unsigned int sz) {
  unsigned int  x = sz >> SMALLBIN_WIDTH;
  unsigned int m;            /* bit position of highest set bit of m */

  if (x >= 0x10000) return NBINS-1;

  /* On intel, use BSRL instruction to find highest bit */
  {
    /*
      Based on branch-free nlz algorithm in chapter 5 of Henry
      S. Warren Jr's book "Hacker's Delight".
    */

    unsigned int n = ((x - 0x100) >> 16) & 8;
    x <<= n;
    m = ((x - 0x1000) >> 16) & 4;
    n += m;
    x <<= m;
    m = ((x - 0x4000) >> 16) & 2;
    n += m;
    x = (x << m) >> 14;
    m = 13 - n + (x & ~(x>>1));
  }

  /* 2026 (P53): the next 3 bits below 64 KB (m < 8), 2 above */
  if (m < 8)
    return NSMALLBINS + (m << 3) + ((sz >> (m + 5)) & 7);
  return NSMALLBINS + 64 + ((m - 8) << 2) + ((sz >> (m + 6)) & 3);
}

#define bin_index(sz) \
 ((in_smallbin_range(sz)) ? smallbin_index(sz) : largebin_index(sz))

/*
  FIRST_SORTED_BIN_SIZE is the chunk size corresponding to the
  first bin that is maintained in sorted order. This must
  be the smallest size corresponding to a given bin.

  Normally, this should be MIN_LARGE_SIZE. But you can weaken
  best fit guarantees to sometimes speed up malloc by increasing value.
  Doing this means that malloc may choose a chunk that is
  non-best-fitting by up to the width of the bin.

  Some useful cutoff values:
      512 - all bins sorted
     2560 - leaves bins <=     64 bytes wide unsorted
    12288 - leaves bins <=    512 bytes wide unsorted
    65536 - leaves bins <=   4096 bytes wide unsorted
   262144 - leaves bins <=  32768 bytes wide unsorted
       -1 - no bins sorted (not recommended!)
*/

#define FIRST_SORTED_BIN_SIZE MIN_LARGE_SIZE
/* #define FIRST_SORTED_BIN_SIZE 65536 */

/*
  Unsorted chunks

    All remainders from chunk splits, as well as all returned chunks,
    are first placed in the "unsorted" bin. They are then placed
    in regular bins after malloc gives them ONE chance to be used before
    binning. So, basically, the unsorted_chunks list acts as a queue,
    with chunks being placed on it in free (and malloc_consolidate),
    and taken off (to be either used or placed in bins) in malloc.
*/

/* The otherwise unindexable 1-bin is used to hold unsorted chunks. */
#define unsorted_chunks(M)          (bin_at(M, 1))

/*
  Top

    The top-most available chunk (i.e., the one bordering the end of
    available memory) is treated specially. It is never included in
    any bin, is used only if no other chunk is available, and is
    released back to the system if it is very large (see
    M_TRIM_THRESHOLD).  Because top initially
    points to its own bin with initial zero size, thus forcing
    extension on the first malloc request, we avoid having any special
    code in malloc to check whether it even exists yet. But we still
    need to do so when getting memory from system, so we make
    initial_top treat the bin as a legal but unusable chunk during the
    interval between initialization and the first call to
    sYSMALLOc. (This is somewhat delicate, since it relies on
    the 2 preceding words to be zero during this interval as well.)
*/

/* Conveniently, the unsorted bin can be used as dummy top on first call */
#define initial_top(M)              (unsorted_chunks(M))

/*
  Binmap

    To help compensate for the large number of bins, a one-level index
    structure is used for bin-by-bin searching.  `binmap' is a
    bitvector recording whether bins are definitely empty so they can
    be skipped over during during traversals.  The bits are NOT always
    cleared as soon as bins are empty, but instead only
    when they are noticed to be empty during traversal in malloc.
*/

/* Conservatively use 32 bits per map word, even if on 64bit system */
#define BINMAPSHIFT      5
#define BITSPERMAP       (1U << BINMAPSHIFT)
#define BINMAPSIZE       (NBINS / BITSPERMAP)

#define idx2block(i)     ((i) >> BINMAPSHIFT)
#define idx2bit(i)       ((1U << ((i) & ((1U << BINMAPSHIFT)-1))))

#define mark_bin(m,i)    ((m)->binmap[idx2block(i)] |=  idx2bit(i))
#define unmark_bin(m,i)  ((m)->binmap[idx2block(i)] &= ~(idx2bit(i)))
#define get_binmap(m,i)  ((m)->binmap[idx2block(i)] &   idx2bit(i))

/*
  Fastbins

    An array of lists holding recently freed small chunks.  Fastbins
    are not doubly linked.  It is faster to single-link them, and
    since chunks are never removed from the middles of these lists,
    double linking is not necessary. Also, unlike regular bins, they
    are not even processed in FIFO order (they use faster LIFO) since
    ordering doesn't much matter in the transient contexts in which
    fastbins are normally used.

    Chunks in fastbins keep their inuse bit set, so they cannot
    be consolidated with other free chunks. malloc_consolidate
    releases all chunks in fastbins and consolidates them with
    other free chunks.
*/

typedef struct malloc_chunk* mfastbinptr;

/* offset 2 to use otherwise unindexable first 2 bins */
#define fastbin_index(sz)        ((((unsigned int)(sz)) >> 3) - 2)

/* The maximum fastbin request size we support */
#define MAX_FAST_SIZE     80

#define NFASTBINS  (fastbin_index(request2size(MAX_FAST_SIZE))+1)

/*
  FASTBIN_CONSOLIDATION_THRESHOLD is the size of a chunk in free()
  that triggers automatic consolidation of possibly-surrounding
  fastbin chunks. This is a heuristic, so the exact value should not
  matter too much. It is defined at half the default trim threshold as a
  compromise heuristic to only attempt consolidation if it is likely
  to lead to trimming. However, it is not dynamically tunable, since
  consolidation reduces fragmentation surrounding loarge chunks even
  if trimming is not used.
*/

#define FASTBIN_CONSOLIDATION_THRESHOLD  \
  ((unsigned long)(DEFAULT_TRIM_THRESHOLD) >> 1)

/*
  Since the lowest 2 bits in max_fast don't matter in size comparisons,
  they are used as flags.
*/

/*
  ANYCHUNKS_BIT held in max_fast indicates that there may be any
  freed chunks at all. It is set true when entering a chunk into any
  bin.
*/

#define ANYCHUNKS_BIT        (1U)

#define have_anychunks(M)     (((M)->max_fast &  ANYCHUNKS_BIT))
#define set_anychunks(M)      ((M)->max_fast |=  ANYCHUNKS_BIT)
#define clear_anychunks(M)    ((M)->max_fast &= ~ANYCHUNKS_BIT)

/*
  FASTCHUNKS_BIT held in max_fast indicates that there are probably
  some fastbin chunks. It is set true on entering a chunk into any
  fastbin, and cleared only in malloc_consolidate.
*/

#define FASTCHUNKS_BIT        (2U)

#define have_fastchunks(M)   (((M)->max_fast &  FASTCHUNKS_BIT))
#define set_fastchunks(M)    ((M)->max_fast |=  (FASTCHUNKS_BIT|ANYCHUNKS_BIT))
#define clear_fastchunks(M)  ((M)->max_fast &= ~(FASTCHUNKS_BIT))

/*
   Set value of max_fast.
   Use impossibly small value if 0.
*/

#define set_max_fast(M, s) \
  (M)->max_fast = (((s) == 0)? SMALLBIN_WIDTH: request2size(s)) | \
  ((M)->max_fast &  (FASTCHUNKS_BIT|ANYCHUNKS_BIT))

#define get_max_fast(M) \
  ((M)->max_fast & ~(FASTCHUNKS_BIT | ANYCHUNKS_BIT))


/*
  morecore_properties is a status word holding dynamically discovered
  or controlled properties of the morecore function
*/

#define MORECORE_CONTIGUOUS_BIT  (1U)

#define contiguous(M) \
        (((M)->morecore_properties &  MORECORE_CONTIGUOUS_BIT))
#define noncontiguous(M) \
        (((M)->morecore_properties &  MORECORE_CONTIGUOUS_BIT) == 0)
#define set_contiguous(M) \
        ((M)->morecore_properties |=  MORECORE_CONTIGUOUS_BIT)
#define set_noncontiguous(M) \
        ((M)->morecore_properties &= ~MORECORE_CONTIGUOUS_BIT)


/*
   ----------- Internal state representation and initialization -----------
*/

struct malloc_state {

  /* The maximum chunk size to be eligible for fastbin */
  INTERNAL_SIZE_T  max_fast;   /* low 2 bits used as flags */

  /* Fastbins */
  mfastbinptr      fastbins[NFASTBINS];

  /* Base of the topmost chunk -- not otherwise kept in a bin */
  mchunkptr        top;

  /* The remainder from the most recent split of a small request */
  mchunkptr        last_remainder;

  /* Normal bins packed as described above */
  mchunkptr        bins[NBINS * 2];

  /* Bitmap of bins. Trailing zero map handles cases of largest binned size */
  unsigned int     binmap[BINMAPSIZE+1];

  /* Tunable parameters */
  CHUNK_SIZE_T     trim_threshold;
  INTERNAL_SIZE_T  top_pad;
  INTERNAL_SIZE_T  mmap_threshold;

  /* Memory map support */
  int              n_mmaps;
  int              n_mmaps_max;
  int              max_n_mmaps;

  /* Cache malloc_getpagesize */
  unsigned int     pagesize;

  /* Track properties of MORECORE */
  unsigned int     morecore_properties;

  /* Statistics */
  INTERNAL_SIZE_T  mmapped_mem;
  INTERNAL_SIZE_T  sbrked_mem;
  INTERNAL_SIZE_T  max_sbrked_mem;
  INTERNAL_SIZE_T  max_mmapped_mem;
  INTERNAL_SIZE_T  max_total_mem;
};

typedef struct malloc_state *mstate;

static void malloc_consolidate (mstate av);

/* 2026 (P53): P, the first chunk of its size in its large bin, has been
   taken off the bin's list (FD was after it).  The next chunk of the
   same size, if any, takes its place in the ring of sizes; otherwise
   the size leaves the ring.  */
static void
unlink_nextsize (mstate av, mchunkptr p, mchunkptr fd)
{
  mbinptr bin = bin_at (av, largebin_index (chunksize (p)));

  if (fd != bin && fd->fd_nextsize == 0)
    {
      if (p->fd_nextsize == p)
	fd->fd_nextsize = fd->bk_nextsize = fd;
      else
	{
	  fd->fd_nextsize = p->fd_nextsize;
	  fd->bk_nextsize = p->bk_nextsize;
	  p->fd_nextsize->bk_nextsize = fd;
	  p->bk_nextsize->fd_nextsize = fd;
	}
    }
  else if (p->fd_nextsize != p)
    {
      p->fd_nextsize->bk_nextsize = p->bk_nextsize;
      p->bk_nextsize->fd_nextsize = p->fd_nextsize;
    }
  p->fd_nextsize = p->bk_nextsize = 0;
}

/* 2026 (P52): counts of the work malloc does, for UnixLib$MallocStats
   (see the end of this file).  Kept always (a few increments, with
   malloc's lock held); the stats print the change since the last line.
   For telling whether a long-running program slows down because the
   heap fragments (Strada's Speedometer runs, 6 Dec): the steps taken to
   keep large bins sorted and to search them, and how often the fast
   bins are merged (on a large request, and on a free that makes a chunk
   of 128 KB or more: FASTBIN_CONSOLIDATION_THRESHOLD).  */
static struct
{
  unsigned int mallocs, frees;
  unsigned int consol_malloc, consol_free, consol_chunks;
  unsigned int unsorted, sort_ins, sort_steps, scans, scan_steps;
  unsigned int sbrks, sbrk_fails, fails, fail_size;
} mst;
#define MST(f) (mst.f++)
static int mst_state;
static void mst_maybe (mstate av);

/*
   All uses of av_ are via get_malloc_state().
   At most one "call" to get_malloc_state is made per invocation of
   the public versions of malloc and free, but other routines
   that in turn invoke malloc and/or free may call more then once.
   Also, it is called in check* routines if DEBUG is set.
*/

#define get_malloc_state() (__ul_global.malloc_state)

/*
  Initialize a malloc_state struct.

  This is called only by __ul_malloc_init, during initialisation
  of UnixLib.  */

static __inline void malloc_init_state(mstate av)
{
  int     i;
  mbinptr bin;

  /* Establish circular links for normal bins */
  for (i = 1; i < NBINS; ++i) {
    bin = bin_at(av,i);
    bin->fd = bin->bk = bin;
  }

  av->top_pad        = DEFAULT_TOP_PAD;
  av->n_mmaps_max    = DEFAULT_MMAP_MAX;
  av->mmap_threshold = DEFAULT_MMAP_THRESHOLD;
#ifdef UL_BIG_AREAS
  av->mmap_threshold = __heap_big_threshold ();
  if (av->mmap_threshold == 0)
    av->n_mmaps_max = 0;
#endif
  av->trim_threshold = DEFAULT_TRIM_THRESHOLD;

#if MORECORE_CONTIGUOUS
  set_contiguous(av);
#else
  set_noncontiguous(av);
#endif


  set_max_fast(av, DEFAULT_MXFAST);

  av->top            = initial_top(av);
  av->pagesize       = malloc_getpagesize;
}

/*
   Other internal utilities operating on mstates
*/

/*
  Debugging support

  These routines make a number of assertions about the states
  of data structures that should be true at all times. If any
  are not true, it's very likely that a user program has somehow
  trashed memory. (It's also possible that there is a coding error
  in malloc. In which case, please report it!)
*/

#if ! DEBUG

#define check_chunk(P)
#define check_free_chunk(P)
#define check_inuse_chunk(P)
#define check_remalloced_chunk(P,N)
#define check_malloced_chunk(P,N)
#define check_malloc_state()

#else
#define check_chunk(P)              do_check_chunk(P)
#define check_free_chunk(P)         do_check_free_chunk(P)
#define check_inuse_chunk(P)        do_check_inuse_chunk(P)
#define check_remalloced_chunk(P,N) do_check_remalloced_chunk(P,N)
#define check_malloced_chunk(P,N)   do_check_malloced_chunk(P,N)
#define check_malloc_state()        do_check_malloc_state()

/*
  Properties of all chunks
*/

#if __STD_C
static void do_check_chunk(mchunkptr p)
#else
static void do_check_chunk(p) mchunkptr p;
#endif
{
  mstate av = get_malloc_state();
  CHUNK_SIZE_T  sz = chunksize(p);
  /* min and max possible addresses assuming contiguous allocation */
  char* max_address = (char*)(av->top) + chunksize(av->top);
  char* min_address = max_address - av->sbrked_mem;

  if (!chunk_is_mmapped(p)) {

    /* Has legal address ... */
    if (p != av->top) {
      if (contiguous(av)) {
        assert(((char*)p) >= min_address);
        assert(((char*)p + sz) <= ((char*)(av->top)));
      }
    }
    else {
      /* top size is always at least MINSIZE */
      assert((CHUNK_SIZE_T)(sz) >= MINSIZE);
      /* top predecessor always marked inuse */
      assert(prev_inuse(p));
    }

  }
  else {
#if HAVE_MMAP
    /* address is outside main heap  */
    if (contiguous(av) && av->top != initial_top(av)) {
      assert(((char*)p) < min_address || ((char*)p) > max_address);
    }
    /* chunk is page-aligned */
    assert(((p->prev_size + sz) & (av->pagesize-1)) == 0);
    /* mem is aligned */
    assert(aligned_OK(chunk2mem(p)));
#else
    /* force an appropriate assert violation if debug set */
    assert(!chunk_is_mmapped(p));
#endif
  }
}

/*
  Properties of free chunks
*/

#if __STD_C
static void do_check_free_chunk(mchunkptr p)
#else
static void do_check_free_chunk(p) mchunkptr p;
#endif
{
  mstate av = get_malloc_state();

  INTERNAL_SIZE_T sz = p->size & ~PREV_INUSE;
  mchunkptr next = chunk_at_offset(p, sz);

  do_check_chunk(p);

  /* Chunk must claim to be free ... */
  assert(!inuse(p));
  assert (!chunk_is_mmapped(p));

  /* Unless a special marker, must have OK fields */
  if ((CHUNK_SIZE_T)(sz) >= MINSIZE)
  {
    assert((sz & MALLOC_ALIGN_MASK) == 0);
    assert(aligned_OK(chunk2mem(p)));
    /* ... matching footer field */
    assert(next->prev_size == sz);
    /* ... and is fully consolidated */
    assert(prev_inuse(p));
    assert (next == av->top || inuse(next));

    /* ... and has minimally sane links */
    assert(p->fd->bk == p);
    assert(p->bk->fd == p);
  }
  else /* markers are always of size SIZE_SZ */
    assert(sz == SIZE_SZ);
}

/*
  Properties of inuse chunks
*/

#if __STD_C
static void do_check_inuse_chunk(mchunkptr p)
#else
static void do_check_inuse_chunk(p) mchunkptr p;
#endif
{
  mstate av = get_malloc_state();
  mchunkptr next;
  do_check_chunk(p);

  if (chunk_is_mmapped(p))
    return; /* mmapped chunks have no next/prev */

  /* Check whether it claims to be in use ... */
  assert(inuse(p));

  next = next_chunk(p);

  /* ... and is surrounded by OK chunks.
    Since more things can be checked with free chunks than inuse ones,
    if an inuse chunk borders them and debug is on, it's worth doing them.
  */
  if (!prev_inuse(p))  {
    /* Note that we cannot even look at prev unless it is not inuse */
    mchunkptr prv = prev_chunk(p);
    assert(next_chunk(prv) == p);
    do_check_free_chunk(prv);
  }

  if (next == av->top) {
    assert(prev_inuse(next));
    assert(chunksize(next) >= MINSIZE);
  }
  else if (!inuse(next))
    do_check_free_chunk(next);
}

/*
  Properties of chunks recycled from fastbins
*/

#if __STD_C
static void do_check_remalloced_chunk(mchunkptr p, INTERNAL_SIZE_T s)
#else
static void do_check_remalloced_chunk(p, s) mchunkptr p; INTERNAL_SIZE_T s;
#endif
{
  INTERNAL_SIZE_T sz = p->size & ~PREV_INUSE;

  do_check_inuse_chunk(p);

  /* Legal size ... */
  assert((sz & MALLOC_ALIGN_MASK) == 0);
  assert((CHUNK_SIZE_T)(sz) >= MINSIZE);
  /* ... and alignment */
  assert(aligned_OK(chunk2mem(p)));
  /* chunk is less than MINSIZE more than request */
  assert((long)(sz) - (long)(s) >= 0);
  assert((long)(sz) - (long)(s + MINSIZE) < 0);
}

/*
  Properties of nonrecycled chunks at the point they are malloced
*/

#if __STD_C
static void do_check_malloced_chunk(mchunkptr p, INTERNAL_SIZE_T s)
#else
static void do_check_malloced_chunk(p, s) mchunkptr p; INTERNAL_SIZE_T s;
#endif
{
  /* same as recycled case ... */
  do_check_remalloced_chunk(p, s);

  /*
    ... plus,  must obey implementation invariant that prev_inuse is
    always true of any allocated chunk; i.e., that each allocated
    chunk borders either a previously allocated and still in-use
    chunk, or the base of its memory arena. This is ensured
    by making all allocations from the the `lowest' part of any found
    chunk.  This does not necessarily hold however for chunks
    recycled via fastbins.
  */

  assert(prev_inuse(p));
}


/*
  Properties of malloc_state.

  This may be useful for debugging malloc, as well as detecting user
  programmer errors that somehow write into malloc_state.

  If you are extending or experimenting with this malloc, you can
  probably figure out how to hack this routine to print out or
  display chunk addresses, sizes, bins, and other instrumentation.
*/

static void do_check_malloc_state()
{
  mstate av = get_malloc_state();
  int i;
  mchunkptr p;
  mchunkptr q;
  mbinptr b;
  unsigned int binbit;
  int empty;
  unsigned int idx;
  INTERNAL_SIZE_T size;
  CHUNK_SIZE_T  total = 0;
  int max_fast_bin;

  /* internal size_t must be no wider than pointer type */
  assert(sizeof(INTERNAL_SIZE_T) <= sizeof(char*));

  /* alignment is a power of 2 */
  assert((MALLOC_ALIGNMENT & (MALLOC_ALIGNMENT-1)) == 0);

  /* cannot run remaining checks until fully initialized */
  if (av->top == 0 || av->top == initial_top(av))
    return;

  /* pagesize is a power of 2 */
  assert((av->pagesize & (av->pagesize-1)) == 0);

  /* properties of fastbins */

  /* max_fast is in allowed range */
  assert(get_max_fast(av) <= request2size(MAX_FAST_SIZE));

  max_fast_bin = fastbin_index(av->max_fast);

  for (i = 0; i < NFASTBINS; ++i) {
    p = av->fastbins[i];

    /* all bins past max_fast are empty */
    if (i > max_fast_bin)
      assert(p == 0);

    while (p != 0) {
      /* each chunk claims to be inuse */
      do_check_inuse_chunk(p);
      total += chunksize(p);
      /* chunk belongs in this bin */
      assert(fastbin_index(chunksize(p)) == i);
      p = p->fd;
    }
  }

  if (total != 0)
    assert(have_fastchunks(av));
  else if (!have_fastchunks(av))
    assert(total == 0);

  /* check normal bins */
  for (i = 1; i < NBINS; ++i) {
    b = bin_at(av,i);

    /* binmap is accurate (except for bin 1 == unsorted_chunks) */
    if (i >= 2) {
      binbit = get_binmap(av,i);
      empty = last(b) == b;
      if (!binbit)
        assert(empty);
      else if (!empty)
        assert(binbit);
    }

    for (p = last(b); p != b; p = p->bk) {
      /* each chunk claims to be free */
      do_check_free_chunk(p);
      size = chunksize(p);
      total += size;
      if (i >= 2) {
        /* chunk belongs in bin */
        idx = bin_index(size);
        assert(idx == i);
        /* lists are sorted */
        if ((CHUNK_SIZE_T) size >= (CHUNK_SIZE_T)(FIRST_SORTED_BIN_SIZE)) {
          assert(p->bk == b ||
                 (CHUNK_SIZE_T)chunksize(p->bk) >=
                 (CHUNK_SIZE_T)chunksize(p));
        }
      }
      /* chunk is followed by a legal chain of inuse chunks */
      for (q = next_chunk(p);
           (q != av->top && inuse(q) &&
             (CHUNK_SIZE_T)(chunksize(q)) >= MINSIZE);
           q = next_chunk(q))
        do_check_inuse_chunk(q);
    }
  }

  /* top chunk is OK */
  check_chunk(av->top);

  /* sanity checks for statistics */

  assert(total <= (CHUNK_SIZE_T)(av->max_total_mem));
  assert(av->n_mmaps >= 0);
  assert(av->n_mmaps <= av->max_n_mmaps);

  assert((CHUNK_SIZE_T)(av->sbrked_mem) <=
         (CHUNK_SIZE_T)(av->max_sbrked_mem));

  assert((CHUNK_SIZE_T)(av->mmapped_mem) <=
         (CHUNK_SIZE_T)(av->max_mmapped_mem));

  assert((CHUNK_SIZE_T)(av->max_total_mem) >=
         (CHUNK_SIZE_T)(av->mmapped_mem) + (CHUNK_SIZE_T)(av->sbrked_mem));
}
#endif /* DEBUG */


/* ----------- Routines dealing with system allocation -------------- */

/*
  sysmalloc handles malloc cases requiring more memory from the system.
  On entry, it is assumed that av->top does not have enough
  space to service request for nb bytes, thus requiring that av->top
  be extended or replaced.
*/

static void *sysmalloc(INTERNAL_SIZE_T nb, mstate av)
{
  mchunkptr       old_top;        /* incoming value of av->top */
  INTERNAL_SIZE_T old_size;       /* its size */
  char*           old_end;        /* its end address */

  long            size;           /* arg to first MORECORE or mmap call */
  char*           fst_brk;        /* return value from MORECORE */

  long            correction;     /* arg to 2nd MORECORE call */
  char*           snd_brk;        /* 2nd return val */

  INTERNAL_SIZE_T front_misalign; /* unusable bytes at front of new space */
  INTERNAL_SIZE_T end_misalign;   /* partial page left at end of new space */
  char*           aligned_brk;    /* aligned offset into brk */

  mchunkptr       p;              /* the allocated/returned chunk */
  mchunkptr       remainder;      /* remainder from allocation */
  CHUNK_SIZE_T    remainder_size; /* its size */

  CHUNK_SIZE_T    sum;            /* for updating stats */

  size_t          pagemask  = av->pagesize - 1;
  int             areas_made_before = __heap_areas_made; /* 2026 */
  int             new_area_contiguous = 0;               /* 2026 */

  /*
    If there is space available in fastbins, consolidate and retry
    malloc from scratch rather than getting memory from system.  This
    can occur only if nb is in smallbin range so we didn't consolidate
    upon entry to malloc. It is much easier to handle this case here
    than in malloc proper.
  */

  if (have_fastchunks(av)) {
    assert(in_smallbin_range(nb));
    malloc_consolidate(av);
    return malloc_unlocked (av, nb - MALLOC_ALIGN_MASK);
  }


#if HAVE_MMAP

  /*
    If have mmap, and the request size meets the mmap threshold, and
    the system supports mmap, and there are few enough currently
    allocated mmapped regions, try to directly map this request
    rather than expanding top.
  */

#ifdef UL_BIG_AREAS
  /* 2026 (P37, P54): an area of its own for a block of
     __heap_big_threshold () (16 MB) and over (P37 counts them against
     n_mmaps_max); else the own mmap area for one of ul_map_min (64 KB)
     and over.  */
  int ul_big = (CHUNK_SIZE_T)(nb) >= (CHUNK_SIZE_T)(av->mmap_threshold)
	       && __heap_big_blocks < av->n_mmaps_max;
  if (ul_big
      || ((CHUNK_SIZE_T)(nb) >= ul_map_min && ul_map_on ())) {
#else
  if ((CHUNK_SIZE_T)(nb) >= (CHUNK_SIZE_T)(av->mmap_threshold) &&
      (av->n_mmaps < av->n_mmaps_max)) {
#endif

    char* mm;             /* return value from mmap call*/

    /*
      Round up size to nearest page.  For mmapped chunks, the overhead
      is one SIZE_SZ unit larger than for normal chunks, because there
      is no following chunk whose prev_size field could be used.
    */
    size = (nb + SIZE_SZ + MALLOC_ALIGN_MASK + pagemask) & ~pagemask;

    /* Don't try if size wraps around 0 */
    if ((CHUNK_SIZE_T)(size) > (CHUNK_SIZE_T)(nb)) {

#ifdef UL_BIG_AREAS
      mm = ul_big ? (char*)__heap_big_map(size) : (char*)(MORECORE_FAILURE);
      if (mm == (char*)(MORECORE_FAILURE) && ul_map_on ())
        mm = (char*)(ul_map_nozero(size));	/* (P152) */
#else
      mm = (char*)(MMAP(0, size, PROT_READ|PROT_WRITE, MAP_PRIVATE));
#endif

      if (mm != (char*)(MORECORE_FAILURE)) {

        /*
          The offset to the start of the mmapped region is stored
          in the prev_size field of the chunk. This allows us to adjust
          returned start address to meet alignment requirements here
          and in memalign(), and still be able to compute proper
          address argument for later munmap in free() and realloc().
        */

        front_misalign = (INTERNAL_SIZE_T)chunk2mem(mm) & MALLOC_ALIGN_MASK;
        if (front_misalign > 0) {
          correction = MALLOC_ALIGNMENT - front_misalign;
          p = (mchunkptr)(void*)(mm + correction);
          p->prev_size = correction;
          set_head(p, (size - correction) |IS_MMAPPED);
        }
        else {
          p = (mchunkptr)(void*)mm;
          p->prev_size = 0;
          set_head(p, size|IS_MMAPPED);
        }

        /* update statistics */

        if (++av->n_mmaps > av->max_n_mmaps)
          av->max_n_mmaps = av->n_mmaps;

        sum = av->mmapped_mem += size;
        if (sum > (CHUNK_SIZE_T)(av->max_mmapped_mem))
          av->max_mmapped_mem = sum;
        sum += av->sbrked_mem;
        if (sum > (CHUNK_SIZE_T)(av->max_total_mem))
          av->max_total_mem = sum;

        check_chunk(p);

        return chunk2mem(p);
      }
    }
  }
#endif

  /* Record incoming configuration of top */

  old_top  = av->top;
  old_size = chunksize(old_top);
  old_end  = (char*)(chunk_at_offset(old_top, old_size));

  fst_brk = snd_brk = (char*)(MORECORE_FAILURE);

  /*
     If not the first time through, we require old_size to be
     at least MINSIZE and to have prev_inuse set.
  */

  assert((old_top == initial_top(av) && old_size == 0) ||
         ((CHUNK_SIZE_T) (old_size) >= MINSIZE &&
          prev_inuse(old_top)));

  /* Precondition: not enough current space to satisfy nb request */
  assert((CHUNK_SIZE_T)(old_size) < (CHUNK_SIZE_T)(nb + MINSIZE));

  /* Precondition: all fastbins are consolidated */
  assert(!have_fastchunks(av));


  /* Request enough space for nb + pad + overhead */

  size = nb + av->top_pad + MINSIZE;

  /*
    If contiguous, we can subtract out existing space that we hope to
    combine with new space. We add it back later only if
    we don't actually get contiguous space.
  */

  if (contiguous(av))
    size -= old_size;

  /* 2026: if the heap's dynamic area is full, the space comes from a new
     area and can't be merged with the old top, so ask for all of it.  */
  if (contiguous(av) && old_size != 0
      && __heap_needs_new_area((int)((size + pagemask) & ~pagemask)))
    size += old_size;

  /*
    Round to a multiple of page size.
    If MORECORE is not contiguous, this ensures that we only call it
    with whole-page arguments.  And if MORECORE is contiguous and
    this is not first time through, this preserves page-alignment of
    previous calls. Otherwise, we correct to page-align below.
  */

  size = (size + pagemask) & ~pagemask;

  /*
    Don't try to call MORECORE if argument is so big as to appear
    negative. Note that since mmap takes size_t arg, it may succeed
    below even if we cannot call MORECORE.
  */

  if (size > 0) {
    __heap_new_area_ok = 1;	/* 2026: only this call may start a new area */
    fst_brk = (char*)(MORECORE(size));
    __heap_new_area_ok = 0;
    MST (sbrks);
    if (fst_brk == (char*)(MORECORE_FAILURE))
      MST (sbrk_fails);
  }

  /* 2026: the space is in a new heap area.  Handle it as non-contiguous
     for this call (no follow-up sbrk to merge with the old top; it gets
     fenceposts), then carry on as contiguous within the new area.  */
  if (__heap_areas_made != areas_made_before
      && fst_brk != (char*)(MORECORE_FAILURE)) {
    new_area_contiguous = contiguous(av);
    set_noncontiguous(av);
  }

  /*
    If have mmap, try using it as a backup when MORECORE fails or
    cannot be used. This is worth doing on systems that have "holes" in
    address space, so sbrk cannot extend to give contiguous space, but
    space is available elsewhere.  Note that we ignore mmap max count
    and threshold limits, since the space will not be used as a
    segregated mmap region.
  */

#if HAVE_MMAP
  /* 2026: not when the heap is in dynamic areas: __internal_sbrk carries
     on in a new area when one is full, and the ARMEABISupport "mmap#N"
     areas this made were left behind (OpenTTD, 2026-10-01).  */
  if (fst_brk == (char*)(MORECORE_FAILURE)
      && __ul_global.dynamic_num == -1) {

    /* Cannot merge with old top, so add its size back in */
    if (contiguous(av))
      size = (size + old_size + pagemask) & ~pagemask;

    /* If we are relying on mmap as backup, then use larger units */
    if ((CHUNK_SIZE_T)(size) < (CHUNK_SIZE_T)(MMAP_AS_MORECORE_SIZE))
      size = MMAP_AS_MORECORE_SIZE;

    /* Don't try if size wraps around 0 */
    if ((CHUNK_SIZE_T)(size) > (CHUNK_SIZE_T)(nb)) {

      fst_brk = (char*)(MMAP(0, size, PROT_READ|PROT_WRITE, MAP_PRIVATE));

      if (fst_brk != (char*)(MORECORE_FAILURE)) {

        /* We do not need, and cannot use, another sbrk call to find end */
        snd_brk = fst_brk + size;

        /*
           Record that we no longer have a contiguous sbrk region.
           After the first time mmap is used as backup, we do not
           ever rely on contiguous space since this could incorrectly
           bridge regions.
        */
        set_noncontiguous(av);
      }
    }
  }
#endif

  if (fst_brk != (char*)(MORECORE_FAILURE)) {
    av->sbrked_mem += size;

    /*
      If MORECORE extends previous space, we can likewise extend top size.
    */

    if (fst_brk == old_end && snd_brk == (char*)(MORECORE_FAILURE)) {
      set_head(old_top, (size + old_size) | PREV_INUSE);
    }

    /*
      Otherwise, make adjustments:

      * If the first time through or noncontiguous, we need to call sbrk
        just to find out where the end of memory lies.

      * We need to ensure that all returned chunks from malloc will meet
        MALLOC_ALIGNMENT

      * If there was an intervening foreign sbrk, we need to adjust sbrk
        request size to account for fact that we will not be able to
        combine new space with existing space in old_top.

      * Almost all systems internally allocate whole pages at a time, in
        which case we might as well use the whole last page of request.
        So we allocate enough more memory to hit a page boundary now,
        which in turn causes future contiguous calls to page-align.
    */

    else {
      front_misalign = 0;
      end_misalign = 0;
      correction = 0;
      aligned_brk = fst_brk;

      /*
        If MORECORE returns an address lower than we have seen before,
        we know it isn't really contiguous.  This and some subsequent
        checks help cope with non-conforming MORECORE functions and
        the presence of "foreign" calls to MORECORE from outside of
        malloc or by other threads.  We cannot guarantee to detect
        these in all cases, but cope with the ones we do detect.
      */
      if (contiguous(av) && old_size != 0 && fst_brk < old_end) {
        set_noncontiguous(av);
      }

      /* handle contiguous cases */
      if (contiguous(av)) {

        /*
           We can tolerate forward non-contiguities here (usually due
           to foreign calls) but treat them as part of our space for
           stats reporting.
        */
        if (old_size != 0)
          av->sbrked_mem += fst_brk - old_end;

        /* Guarantee alignment of first new chunk made from this space */

        front_misalign = (INTERNAL_SIZE_T)chunk2mem(fst_brk) & MALLOC_ALIGN_MASK;
        if (front_misalign > 0) {

          /*
            Skip over some bytes to arrive at an aligned position.
            We don't need to specially mark these wasted front bytes.
            They will never be accessed anyway because
            prev_inuse of av->top (and any chunk created from its start)
            is always true after initialization.
          */

          correction = MALLOC_ALIGNMENT - front_misalign;
          aligned_brk += correction;
        }

        /*
          If this isn't adjacent to existing space, then we will not
          be able to merge with old_top space, so must add to 2nd request.
        */

        correction += old_size;

        /* Extend the end address to hit a page boundary */
        end_misalign = (INTERNAL_SIZE_T)(fst_brk + size + correction);
        correction += ((end_misalign + pagemask) & ~pagemask) - end_misalign;

        assert(correction >= 0);
        snd_brk = (char*)(MORECORE(correction));

        if (snd_brk == (char*)(MORECORE_FAILURE)) {
          /*
            If can't allocate correction, try to at least find out current
            brk.  It might be enough to proceed without failing.
          */
          correction = 0;
          snd_brk = (char*)(MORECORE(0));
        }
        else if (snd_brk < fst_brk) {
          /*
            If the second call gives noncontiguous space even though
            it says it won't, the only course of action is to ignore
            results of second call, and conservatively estimate where
            the first call left us. Also set noncontiguous, so this
            won't happen again, leaving at most one hole.

            Note that this check is intrinsically incomplete.  Because
            MORECORE is allowed to give more space than we ask for,
            there is no reliable way to detect a noncontiguity
            producing a forward gap for the second call.
          */
          snd_brk = fst_brk + size;
          correction = 0;
          set_noncontiguous(av);
        }

      }

      /* handle non-contiguous cases */
      else {
        /* MORECORE/mmap must correctly align */
        assert(aligned_OK(chunk2mem(fst_brk)));

        /* Find out current end of memory */
        if (snd_brk == (char*)(MORECORE_FAILURE)) {
          snd_brk = (char*)(MORECORE(0));
          av->sbrked_mem += snd_brk - fst_brk - size;
        }
      }

      /* Adjust top based on results of second sbrk */
      if (snd_brk != (char*)(MORECORE_FAILURE)) {
        av->top = (mchunkptr)(void*)aligned_brk;
        set_head(av->top, (snd_brk - aligned_brk + correction) | PREV_INUSE);
        av->sbrked_mem += correction;

        /*
          If not the first time through, we either have a
          gap due to foreign sbrk or a non-contiguous region.  Insert a
          double fencepost at old_top to prevent consolidation with space
          we don't own. These fenceposts are artificial chunks that are
          marked as inuse and are in any case too small to use.  We need
          two to make sizes and alignments work out.
        */

        if (old_size != 0) {
          /*
             Shrink old_top to insert fenceposts, keeping size a
             multiple of MALLOC_ALIGNMENT. We know there is at least
             enough space in old_top to do this.
          */
          old_size = (old_size - 3*SIZE_SZ) & ~MALLOC_ALIGN_MASK;
          set_head(old_top, old_size | PREV_INUSE);

          /*
            Note that the following assignments completely overwrite
            old_top when old_size was previously MINSIZE.  This is
            intentional. We need the fencepost, even if old_top otherwise gets
            lost.
          */
          chunk_at_offset(old_top, old_size          )->size =
            SIZE_SZ|PREV_INUSE;

          chunk_at_offset(old_top, old_size + SIZE_SZ)->size =
            SIZE_SZ|PREV_INUSE;

          /*
             If possible, release the rest, suppressing trimming.
          */
          if (old_size >= MINSIZE) {
            INTERNAL_SIZE_T tt = av->trim_threshold;
            av->trim_threshold = (INTERNAL_SIZE_T)(-1);
            free_unlocked(av, chunk2mem(old_top));
            av->trim_threshold = tt;
          }
        }
      }
    }

    if (new_area_contiguous)	/* 2026, see above */
      set_contiguous(av);

    /* Update statistics */
    sum = av->sbrked_mem;
    if (sum > (CHUNK_SIZE_T)(av->max_sbrked_mem))
      av->max_sbrked_mem = sum;

    sum += av->mmapped_mem;
    if (sum > (CHUNK_SIZE_T)(av->max_total_mem))
      av->max_total_mem = sum;

    check_malloc_state();

    /* finally, do the allocation */

    p = av->top;
    size = chunksize(p);

    /* check that one of the above allocation paths succeeded */
    if ((CHUNK_SIZE_T)(size) >= (CHUNK_SIZE_T)(nb + MINSIZE)) {
      remainder_size = size - nb;
      remainder = chunk_at_offset(p, nb);
      av->top = remainder;
      set_head(p, nb | PREV_INUSE);
      set_head(remainder, remainder_size | PREV_INUSE);
      check_malloced_chunk(p, nb);
      return chunk2mem(p);
    }

  }

  /* catch all failure paths */
  MST (fails);
  mst.fail_size = nb;
  MALLOC_FAILURE_ACTION;
  return 0;
}




/*
  sYSTRIm is an inverse of sorts to sysmalloc.  It gives memory back
  to the system (via negative arguments to sbrk) if there is unused
  memory at the `high' end of the malloc pool. It is called
  automatically by free() when top space exceeds the trim
  threshold. It is also called by the public malloc_trim routine.  It
  returns 1 if it actually released any memory, else 0.
*/

static int systrim(size_t pad, mstate av)
{
  long  top_size;        /* Amount of top-most memory */
  long  extra;           /* Amount to release */
  long  released;        /* Amount actually released */
  char* current_brk;     /* address returned by pre-check sbrk call */
  char* new_brk;         /* address returned by post-check sbrk call */
  size_t pagesz;

  pagesz = av->pagesize;
  top_size = chunksize(av->top);

  /* Release in pagesize units, keeping at least one page */
  extra = ((top_size - pad - MINSIZE + (pagesz-1)) / pagesz - 1) * pagesz;

  if (extra > 0) {

    /*
      Only proceed if end of memory is where we last set it.
      This avoids problems if there were foreign sbrk calls.
    */
    current_brk = (char*)(MORECORE(0));
    if (current_brk == (char*)(av->top) + top_size) {

      /*
        Attempt to release memory. We ignore MORECORE return value,
        and instead call again to find out where new end of memory is.
        This avoids problems if first call releases less than we asked,
        of if failure somehow altered brk value. (We could still
        encounter problems if it altered brk in some very bad way,
        but the only thing we can do is adjust anyway, which will cause
        some downstream failure.)
      */

      MORECORE(-extra);
      new_brk = (char*)(MORECORE(0));

      if (new_brk != (char*)MORECORE_FAILURE) {
        released = (long)(current_brk - new_brk);

        if (released != 0) {
          /* Success. Adjust top. */
          av->sbrked_mem -= released;
          set_head(av->top, (top_size - released) | PREV_INUSE);
          check_malloc_state();
          return 1;
        }
      }
    }
  }
  return 0;
}

/*
  ------------------------------ malloc ------------------------------
*/


void *malloc_unlocked (void *state, size_t bytes)
{
  mstate av = (mstate) state;
  INTERNAL_SIZE_T nb;               /* normalized request size */
  unsigned int    idx;              /* associated bin index */
  mbinptr         bin;              /* associated bin */
  mfastbinptr*    fb;               /* associated fastbin */

  mchunkptr       victim;           /* inspected/selected chunk */
  INTERNAL_SIZE_T size;             /* its size */
  int             victim_index;     /* its bin index */

  mchunkptr       remainder;        /* remainder from a split */
  CHUNK_SIZE_T    remainder_size;   /* its size */

  unsigned int    block;            /* bit map traverser */
  unsigned int    bit;              /* bit map traverser */
  unsigned int    map;              /* current word of binmap */

  mchunkptr       fwd;              /* misc temp for linking */
  mchunkptr       bck;              /* misc temp for linking */

  /*
    Convert request size to internal form by adding SIZE_SZ bytes
    overhead plus possibly more to obtain necessary alignment and/or
    to obtain a size of at least MINSIZE, the smallest allocatable
    size. Also, checked_request2size traps (returning 0) request sizes
    that are so large that they wrap around zero when padded and
    aligned.
  */

  checked_request2size(bytes, nb);
  MST (mallocs);
  if (__builtin_expect (mst_state == 2, 0))
    mst_maybe (av);	/* (P52) */

  /*
    Bypass search if no frees yet
   */
  if (!have_anychunks(av)) {
    goto use_top;
  }

  /*
    If the size qualifies as a fastbin, first check corresponding bin.
  */

  if ((CHUNK_SIZE_T)(nb) <= (CHUNK_SIZE_T)(av->max_fast)) {
    fb = &(av->fastbins[(fastbin_index(nb))]);
    if ( (victim = *fb) != 0) {
      *fb = victim->fd;
      check_remalloced_chunk(victim, nb);
      return chunk2mem(victim);
    }
  }

  /*
    If a small request, check regular bin.  Since these "smallbins"
    hold one size each, no searching within bins is necessary.
    (For a large request, we need to wait until unsorted chunks are
    processed to find best fit. But for small ones, fits are exact
    anyway, so we can check now, which is faster.)
  */

  if (in_smallbin_range(nb)) {
    idx = smallbin_index(nb);
    bin = bin_at(av,idx);

    if ( (victim = last(bin)) != bin) {
      bck = victim->bk;
      set_inuse_bit_at_offset(victim, nb);
      bin->bk = bck;
      bck->fd = bin;

      check_malloced_chunk(victim, nb);
      return chunk2mem(victim);
    }
  }

  /*
     If this is a large request, consolidate fastbins before continuing.
     While it might look excessive to kill all fastbins before
     even seeing if there is space available, this avoids
     fragmentation problems normally associated with fastbins.
     Also, in practice, programs tend to have runs of either small or
     large requests, but less often mixtures, so consolidation is not
     invoked all that often in most programs. And the programs that
     it is called frequently in otherwise tend to fragment.
  */

  else {
    idx = largebin_index(nb);
    if (have_fastchunks(av)) {
      MST (consol_malloc);
      malloc_consolidate(av);
    }
  }

  /*
    Process recently freed or remaindered chunks, taking one only if
    it is exact fit, or, if this a small request, the chunk is remainder from
    the most recent non-exact fit.  Place other traversed chunks in
    bins.  Note that this step is the only place in any routine where
    chunks are placed in bins.
  */

  while ( (victim = unsorted_chunks(av)->bk) != unsorted_chunks(av)) {
    bck = victim->bk;
    size = chunksize(victim);
    MST (unsorted);

    /*
       If a small request, try to use last remainder if it is the
       only chunk in unsorted bin.  This helps promote locality for
       runs of consecutive small requests. This is the only
       exception to best-fit, and applies only when there is
       no exact fit for a small chunk.
    */

    if (in_smallbin_range(nb) &&
        bck == unsorted_chunks(av) &&
        victim == av->last_remainder &&
        (CHUNK_SIZE_T)(size) > (CHUNK_SIZE_T)(nb + MINSIZE)) {

      /* split and reattach remainder */
      remainder_size = size - nb;
      remainder = chunk_at_offset(victim, nb);
      unsorted_chunks(av)->bk = unsorted_chunks(av)->fd = remainder;
      av->last_remainder = remainder;
      remainder->bk = remainder->fd = unsorted_chunks(av);
      clear_nextsize(remainder, remainder_size);

      set_head(victim, nb | PREV_INUSE);
      set_head(remainder, remainder_size | PREV_INUSE);
      set_foot(remainder, remainder_size);

      check_malloced_chunk(victim, nb);
      return chunk2mem(victim);
    }

    /* remove from unsorted list */
    unsorted_chunks(av)->bk = bck;
    bck->fd = unsorted_chunks(av);

    /* Take now instead of binning if exact fit */

    if (size == nb) {
      set_inuse_bit_at_offset(victim, size);
      check_malloced_chunk(victim, nb);
      return chunk2mem(victim);
    }

    /* place chunk in bin */

    if (in_smallbin_range(size)) {
      victim_index = smallbin_index(size);
      bck = bin_at(av, victim_index);
      fwd = bck->fd;
    }
    else {
      victim_index = largebin_index(size);
      bck = bin_at(av, victim_index);
      fwd = bck->fd;

      /* 2026 (P53): kept in order (largest first) through the ring of
         sizes (fd_nextsize), which visits each size once, not each
         chunk; a chunk of a size already there goes second in its
         size, so the first stays as the ring's member (glibc's way).
         Strada's Speedometer runs took up to 1,750 steps a chunk the
         old way (rc36's stats, 7 Dec).  */
      MST (sort_ins);
      if (fwd != bck) {
        if ((CHUNK_SIZE_T)(size) < (CHUNK_SIZE_T)(chunksize(bck->bk))) {
          /* smaller than the smallest: last, and a new size */
          fwd = bck;
          bck = bck->bk;
          victim->fd_nextsize = fwd->fd;
          victim->bk_nextsize = fwd->fd->bk_nextsize;
          fwd->fd->bk_nextsize = victim;
          victim->bk_nextsize->fd_nextsize = victim;
        }
        else {
          while ((CHUNK_SIZE_T)(size) < (CHUNK_SIZE_T)(chunksize(fwd))) {
            MST (sort_steps);
            fwd = fwd->fd_nextsize;
          }
          if (size == chunksize(fwd)) {
            /* second in its size */
            victim->fd_nextsize = victim->bk_nextsize = 0;
            fwd = fwd->fd;
          }
          else {
            victim->fd_nextsize = fwd;
            victim->bk_nextsize = fwd->bk_nextsize;
            fwd->bk_nextsize = victim;
            victim->bk_nextsize->fd_nextsize = victim;
          }
          bck = fwd->bk;
        }
      }
      else
        victim->fd_nextsize = victim->bk_nextsize = victim;
    }

    mark_bin(av, victim_index);
    victim->bk = bck;
    victim->fd = fwd;
    fwd->bk = victim;
    bck->fd = victim;
  }

  /*
    If a large request, scan through the chunks of current bin to
    find one that fits.  (This will be the smallest that fits unless
    FIRST_SORTED_BIN_SIZE has been changed from default.)  This is
    the only step where an unbounded number of chunks might be
    scanned without doing anything useful with them. However the
    lists tend to be short.
  */

  if (!in_smallbin_range(nb)) {
    bin = bin_at(av, idx);

    /* 2026 (P53): up the ring of sizes from the smallest, to the
       smallest that fits; a chunk after the first of its size if there
       is one, so the ring needn't change.  */
    MST (scans);
    if ((victim = first(bin)) != bin
        && (CHUNK_SIZE_T)(chunksize(victim)) >= (CHUNK_SIZE_T)(nb)) {
      victim = victim->bk_nextsize;
      while ((CHUNK_SIZE_T)(size = chunksize(victim)) < (CHUNK_SIZE_T)(nb)) {
        MST (scan_steps);
        victim = victim->bk_nextsize;
      }
      if (victim != last(bin) && chunksize(victim->fd) == size)
        victim = victim->fd;
      {
        remainder_size = size - nb;
        unlink(victim, bck, fwd);

        /* Exhaust */
        if (remainder_size < MINSIZE)  {
          set_inuse_bit_at_offset(victim, size);
          check_malloced_chunk(victim, nb);
          return chunk2mem(victim);
        }
        /* Split */
        else {
          remainder = chunk_at_offset(victim, nb);
          unsorted_chunks(av)->bk = unsorted_chunks(av)->fd = remainder;
          remainder->bk = remainder->fd = unsorted_chunks(av);
          clear_nextsize(remainder, remainder_size);
          set_head(victim, nb | PREV_INUSE);
          set_head(remainder, remainder_size | PREV_INUSE);
          set_foot(remainder, remainder_size);
          check_malloced_chunk(victim, nb);
          return chunk2mem(victim);
        }
      }
    }
  }

  /*
    Search for a chunk by scanning bins, starting with next largest
    bin. This search is strictly by best-fit; i.e., the smallest
    (with ties going to approximately the least recently used) chunk
    that fits is selected.

    The bitmap avoids needing to check that most blocks are nonempty.
  */

  ++idx;
  bin = bin_at(av,idx);
  block = idx2block(idx);
  map = av->binmap[block];
  bit = idx2bit(idx);

  for (;;) {

    /* Skip rest of block if there are no more set bits in this block.  */
    if (bit > map || bit == 0) {
      do {
        if (++block >= BINMAPSIZE)  /* out of bins */
          goto use_top;
      } while ( (map = av->binmap[block]) == 0);

      bin = bin_at(av, (block << BINMAPSHIFT));
      bit = 1;
    }

    /* Advance to bin with set bit. There must be one. */
    while ((bit & map) == 0) {
      bin = next_bin(bin);
      bit <<= 1;
      assert(bit != 0);
    }

    /* Inspect the bin. It is likely to be non-empty */
    victim = last(bin);

    /*  If a false alarm (empty bin), clear the bit. */
    if (victim == bin) {
      av->binmap[block] = map &= ~bit; /* Write through */
      bin = next_bin(bin);
      bit <<= 1;
    }

    else {
      size = chunksize(victim);

      /*  We know the first chunk in this bin is big enough to use. */
      assert((CHUNK_SIZE_T)(size) >= (CHUNK_SIZE_T)(nb));

      remainder_size = size - nb;

      /* unlink (2026, P53: and from the ring of sizes) */
      unlink(victim, bck, fwd);

      /* Exhaust */
      if (remainder_size < MINSIZE) {
        set_inuse_bit_at_offset(victim, size);
        check_malloced_chunk(victim, nb);
        return chunk2mem(victim);
      }

      /* Split */
      else {
        remainder = chunk_at_offset(victim, nb);

        unsorted_chunks(av)->bk = unsorted_chunks(av)->fd = remainder;
        remainder->bk = remainder->fd = unsorted_chunks(av);
        clear_nextsize(remainder, remainder_size);
        /* advertise as last remainder */
        if (in_smallbin_range(nb))
          av->last_remainder = remainder;

        set_head(victim, nb | PREV_INUSE);
        set_head(remainder, remainder_size | PREV_INUSE);
        set_foot(remainder, remainder_size);
        check_malloced_chunk(victim, nb);
        return chunk2mem(victim);
      }
    }
  }

  use_top:
  /*
    If large enough, split off the chunk bordering the end of memory
    (held in av->top). Note that this is in accord with the best-fit
    search rule.  In effect, av->top is treated as larger (and thus
    less well fitting) than any other available chunk since it can
    be extended to be as large as necessary (up to system
    limitations).

    We require that av->top always exists (i.e., has size >=
    MINSIZE) after initialization, so if it would otherwise be
    exhuasted by current request, it is replenished. (The main
    reason for ensuring it exists is that we may need MINSIZE space
    to put in fenceposts in sysmalloc.)
  */

  victim = av->top;
  size = chunksize(victim);

  if ((CHUNK_SIZE_T)(size) >= (CHUNK_SIZE_T)(nb + MINSIZE)) {
    remainder_size = size - nb;
    remainder = chunk_at_offset(victim, nb);
    av->top = remainder;
    set_head(victim, nb | PREV_INUSE);
    set_head(remainder, remainder_size | PREV_INUSE);

    check_malloced_chunk(victim, nb);
    return chunk2mem(victim);
  }

  /*
     If no space in top, relay to handle system-dependent cases
  */
  return sysmalloc(nb, av);
}

/*
  ------------------------------ free ------------------------------
*/

void free_unlocked (void *state, void * mem)
{
  mstate av = (mstate) state;
  mchunkptr       p;           /* chunk corresponding to mem */
  INTERNAL_SIZE_T size;        /* its size */
  mfastbinptr*    fb;          /* associated fastbin */
  mchunkptr       nextchunk;   /* next contiguous chunk */
  INTERNAL_SIZE_T nextsize;    /* its size */
  int             nextinuse;   /* true if nextchunk is used */
  INTERNAL_SIZE_T prevsize;    /* size of previous contiguous chunk */
  mchunkptr       bck;         /* misc temp for linking */
  mchunkptr       fwd;         /* misc temp for linking */

  /* free(0) has no effect */
  if (mem != 0) {
    p = mem2chunk(mem);
    size = chunksize(p);
    MST (frees);

    check_inuse_chunk(p);
    /*
      If eligible, place chunk on a fastbin so it can be found
      and used quickly in malloc.
    */

    if ((CHUNK_SIZE_T)(size) <= (CHUNK_SIZE_T)(av->max_fast)

#if TRIM_FASTBINS
        /*
           If TRIM_FASTBINS set, don't place chunks
           bordering top into fastbins
        */
        && (chunk_at_offset(p, size) != av->top)
#endif
        ) {

      set_fastchunks(av);
      fb = &(av->fastbins[fastbin_index(size)]);
      p->fd = *fb;
      *fb = p;
    }

    /*
       Consolidate other non-mmapped chunks as they arrive.
    */

    else if (!chunk_is_mmapped(p)) {
      set_anychunks(av);

      nextchunk = chunk_at_offset(p, size);
      nextsize = chunksize(nextchunk);

      /* consolidate backward */
      if (!prev_inuse(p)) {
        prevsize = p->prev_size;
        size += prevsize;
        p = chunk_at_offset(p, -((long) prevsize));
        unlink(p, bck, fwd);
      }

      if (nextchunk != av->top) {
        /* get and clear inuse bit */
        nextinuse = inuse_bit_at_offset(nextchunk, nextsize);
        set_head(nextchunk, nextsize);

        /* consolidate forward */
        if (!nextinuse) {
          unlink(nextchunk, bck, fwd);
          size += nextsize;
        }

        /*
          Place the chunk in unsorted chunk list. Chunks are
          not placed into regular bins until after they have
          been given one chance to be used in malloc.
        */

        bck = unsorted_chunks(av);
        fwd = bck->fd;
        p->bk = bck;
        p->fd = fwd;
        bck->fd = p;
        fwd->bk = p;
        clear_nextsize(p, size);	/* (P53) */

        set_head(p, size | PREV_INUSE);
        set_foot(p, size);

        check_free_chunk(p);
      }

      /*
         If the chunk borders the current high end of memory,
         consolidate into top
      */

      else {
        size += nextsize;
        set_head(p, size | PREV_INUSE);
        av->top = p;
        check_chunk(p);
      }

      /*
        If freeing a large space, consolidate possibly-surrounding
        chunks. Then, if the total unused topmost memory exceeds trim
        threshold, ask malloc_trim to reduce top.

        Unless max_fast is 0, we don't know if there are fastbins
        bordering top, so we cannot tell for sure whether threshold
        has been reached unless fastbins are consolidated.  But we
        don't want to consolidate on each free.  As a compromise,
        consolidation is performed if FASTBIN_CONSOLIDATION_THRESHOLD
        is reached.
      */

      if ((CHUNK_SIZE_T)(size) >= FASTBIN_CONSOLIDATION_THRESHOLD) {
        if (have_fastchunks(av)) {
          MST (consol_free);
          malloc_consolidate(av);
        }

#ifndef MORECORE_CANNOT_TRIM
        if ((CHUNK_SIZE_T)(chunksize(av->top)) >=
            (CHUNK_SIZE_T)(av->trim_threshold))
          systrim(av->top_pad, av);
#endif
      }

    }
    /*
      If the chunk was allocated via mmap, release via munmap()
      Note that if HAVE_MMAP is false but chunk_is_mmapped is
      true, then user must have overwritten memory. There's nothing
      we can do to catch this error unless DEBUG is set, in which case
      check_inuse_chunk (above) will have triggered error.
    */

    else {
#if HAVE_MMAP
      int ret;
      INTERNAL_SIZE_T offset = p->prev_size;
      av->n_mmaps--;
      av->mmapped_mem -= (size + offset);
#ifdef UL_BIG_AREAS
      ret = __heap_big_unmap((char*)p - offset);
      if (ret != 0)	/* (P54) not a P37 block: the own mmap area's */
        ret = munmap((char*)p - offset, size + offset);
#else
      ret = munmap((char*)p - offset, size + offset);
#endif
      /* munmap returns non-zero on failure */
      assert(ret == 0);
#endif
    }
  }
}

/*
  ------------------------- malloc_consolidate -------------------------

  malloc_consolidate is a specialized version of free() that tears
  down chunks held in fastbins.  Free itself cannot be used for this
  purpose since, among other things, it might place chunks back onto
  fastbins.  So, instead, we need to use a minor variant of the same
  code.

  Also, because this routine needs to be called the first time through
  malloc anyway, it turns out to be the perfect place to trigger
  initialization code.
*/

static void malloc_consolidate(mstate av)
{
  mfastbinptr*    fb;                 /* current fastbin being consolidated */
  mfastbinptr*    maxfb;              /* last fastbin (for loop control) */
  mchunkptr       p;                  /* current chunk being consolidated */
  mchunkptr       nextp;              /* next chunk to consolidate */
  mchunkptr       unsorted_bin;       /* bin header */
  mchunkptr       first_unsorted;     /* chunk to link to */

  /* These have same use as in free() */
  mchunkptr       nextchunk;
  INTERNAL_SIZE_T size;
  INTERNAL_SIZE_T nextsize;
  INTERNAL_SIZE_T prevsize;
  int             nextinuse;
  mchunkptr       bck;
  mchunkptr       fwd;

  /*
    If max_fast is 0, we know that av hasn't
    yet been initialized, in which case do so below
  */

    clear_fastchunks(av);

    unsorted_bin = unsorted_chunks(av);

    /*
      Remove each chunk from fast bin and consolidate it, placing it
      then in unsorted bin. Among other reasons for doing this,
      placing in unsorted bin avoids needing to calculate actual bins
      until malloc is sure that chunks aren't immediately going to be
      reused anyway.
    */

    maxfb = &(av->fastbins[fastbin_index(av->max_fast)]);
    fb = &(av->fastbins[0]);
    do {
      if ( (p = *fb) != 0) {
        *fb = 0;

        do {
          check_inuse_chunk(p);
          nextp = p->fd;
          MST (consol_chunks);

          /* Slightly streamlined version of consolidation code in free() */
          size = p->size & ~PREV_INUSE;
          nextchunk = chunk_at_offset(p, size);
          nextsize = chunksize(nextchunk);

          if (!prev_inuse(p)) {
            prevsize = p->prev_size;
            size += prevsize;
            p = chunk_at_offset(p, -((long) prevsize));
            unlink(p, bck, fwd);
          }

          if (nextchunk != av->top) {
            nextinuse = inuse_bit_at_offset(nextchunk, nextsize);
            set_head(nextchunk, nextsize);

            if (!nextinuse) {
              size += nextsize;
              unlink(nextchunk, bck, fwd);
            }

            first_unsorted = unsorted_bin->fd;
            unsorted_bin->fd = p;
            first_unsorted->bk = p;

            set_head(p, size | PREV_INUSE);
            p->bk = unsorted_bin;
            p->fd = first_unsorted;
            clear_nextsize(p, size);	/* (P53) */
            set_foot(p, size);
          }

          else {
            size += nextsize;
            set_head(p, size | PREV_INUSE);
            av->top = p;
          }

        } while ( (p = nextp) != 0);

      }
    } while (fb++ != maxfb);
}

/*
  ------------------------------ realloc ------------------------------
*/

void *realloc_unlocked (void *state, void * oldmem, size_t bytes)
{
  mstate av = (mstate) state;
  INTERNAL_SIZE_T  nb;              /* padded request size */

  mchunkptr        oldp;            /* chunk corresponding to oldmem */
  INTERNAL_SIZE_T  oldsize;         /* its size */

  mchunkptr        newp;            /* chunk to return */
  INTERNAL_SIZE_T  newsize;         /* its size */
  Void_t*          newmem;          /* corresponding user mem */

  mchunkptr        next;            /* next contiguous chunk after oldp */

  mchunkptr        remainder;       /* extra space at end of newp */
  CHUNK_SIZE_T     remainder_size;  /* its size */

  mchunkptr        bck;             /* misc temp for linking */
  mchunkptr        fwd;             /* misc temp for linking */

  CHUNK_SIZE_T     copysize;        /* bytes to copy */
  unsigned int     ncopies;         /* INTERNAL_SIZE_T words to copy */
  INTERNAL_SIZE_T* s;               /* copy source */
  INTERNAL_SIZE_T* d;               /* copy destination */

#ifdef REALLOC_ZERO_BYTES_FREES
  if (bytes == 0) {
    fREe(oldmem);
    return 0;
  }
#endif

  /* realloc of null is supposed to be same as malloc */
  if (oldmem == 0)
    return malloc_unlocked (av, bytes);

  checked_request2size(bytes, nb);

  oldp    = mem2chunk(oldmem);
  oldsize = chunksize(oldp);

  check_inuse_chunk(oldp);

  if (!chunk_is_mmapped(oldp)) {

    if ((CHUNK_SIZE_T)(oldsize) >= (CHUNK_SIZE_T)(nb)) {
      /* already big enough; split below */
      newp = oldp;
      newsize = oldsize;
    }

    else {
      next = chunk_at_offset(oldp, oldsize);

      /* Try to expand forward into top */
      if (next == av->top &&
          (CHUNK_SIZE_T)(newsize = oldsize + chunksize(next)) >=
          (CHUNK_SIZE_T)(nb + MINSIZE)) {
        set_head_size(oldp, nb);
        av->top = chunk_at_offset(oldp, nb);
        set_head(av->top, (newsize - nb) | PREV_INUSE);
        return chunk2mem(oldp);
      }

      /* Try to expand forward into next chunk;  split off remainder below */
      else if (next != av->top &&
               !inuse(next) &&
               (CHUNK_SIZE_T)(newsize = oldsize + chunksize(next)) >=
               (CHUNK_SIZE_T)(nb)) {
        newp = oldp;
        unlink(next, bck, fwd);
      }

      /* allocate, copy, free */
      else {
        newmem = malloc_unlocked (av, nb - MALLOC_ALIGN_MASK);
        if (newmem == 0)
          return 0; /* propagate failure */

        newp = mem2chunk(newmem);
        newsize = chunksize(newp);

        /*
          Avoid copy if newp is next chunk after oldp.
        */
        if (newp == next) {
          newsize += oldsize;
          newp = oldp;
        }
        else {
          /*
            Unroll copy of <= 36 bytes (72 if 8byte sizes)
            We know that contents have an odd number of
            INTERNAL_SIZE_T-sized words; minimally 3.
          */

          copysize = oldsize - SIZE_SZ;
          s = (INTERNAL_SIZE_T*)(oldmem);
          d = (INTERNAL_SIZE_T*)(newmem);
          ncopies = copysize / sizeof(INTERNAL_SIZE_T);
          assert(ncopies >= 3);

          if (ncopies > 9)
            MALLOC_COPY(d, s, copysize);

          else {
            *(d+0) = *(s+0);
            *(d+1) = *(s+1);
            *(d+2) = *(s+2);
            if (ncopies > 4) {
              *(d+3) = *(s+3);
              *(d+4) = *(s+4);
              if (ncopies > 6) {
                *(d+5) = *(s+5);
                *(d+6) = *(s+6);
                if (ncopies > 8) {
                  *(d+7) = *(s+7);
                  *(d+8) = *(s+8);
                }
              }
            }
          }

          free_unlocked (av, oldmem);
          check_inuse_chunk(newp);
          return chunk2mem(newp);
        }
      }
    }

    /* If possible, free extra space in old or extended chunk */

    assert((CHUNK_SIZE_T)(newsize) >= (CHUNK_SIZE_T)(nb));

    remainder_size = newsize - nb;

    if (remainder_size < MINSIZE) { /* not enough extra to split off */
      set_head_size(newp, newsize);
      set_inuse_bit_at_offset(newp, newsize);
    }
    else { /* split remainder */
      remainder = chunk_at_offset(newp, nb);
      set_head_size(newp, nb);
      set_head(remainder, remainder_size | PREV_INUSE);
      /* Mark remainder as inuse so free() won't complain */
      set_inuse_bit_at_offset(remainder, remainder_size);
      free_unlocked (av, chunk2mem(remainder));
    }

    check_inuse_chunk(newp);
    return chunk2mem(newp);
  }

  /*
    Handle mmap cases
  */

  else {
#if HAVE_MMAP

#if HAVE_MREMAP
    INTERNAL_SIZE_T offset = oldp->prev_size;
    size_t pagemask = av->pagesize - 1;
    char *cp;
    CHUNK_SIZE_T  sum;

    /* Note the extra SIZE_SZ overhead */
    newsize = (nb + offset + SIZE_SZ + pagemask) & ~pagemask;

    /* don't need to remap if still within same page */
    if (oldsize == newsize - offset)
      return oldmem;

#ifdef UL_BIG_AREAS
    cp = (char*)__heap_big_remap((char*)oldp - offset, newsize);
    /* (P54) a block in the own mmap area grows or shrinks there */
    if (cp == (char*)MORECORE_FAILURE
        && __pmp_mmap_holds ((char*)oldp - offset, oldsize + offset))
      cp = (char*)mremap((char*)oldp - offset, oldsize + offset, newsize,
                         MREMAP_MAYMOVE);
#else
    cp = (char*)mremap((char*)oldp - offset, oldsize + offset, newsize, MREMAP_MAYMOVE);
#endif

    if (cp != (char*)MORECORE_FAILURE) {

      newp = (mchunkptr)(void*)(cp + offset);
      set_head(newp, (newsize - offset)|IS_MMAPPED);

      assert(aligned_OK(chunk2mem(newp)));
      assert((newp->prev_size == offset));

      /* update statistics */
      sum = av->mmapped_mem += newsize - oldsize;
      if (sum > (CHUNK_SIZE_T)(av->max_mmapped_mem))
        av->max_mmapped_mem = sum;
      sum += av->sbrked_mem;
      if (sum > (CHUNK_SIZE_T)(av->max_total_mem))
        av->max_total_mem = sum;

      return chunk2mem(newp);
    }
#endif

    /* Note the extra SIZE_SZ overhead. */
    if ((CHUNK_SIZE_T)(oldsize) >= (CHUNK_SIZE_T)(nb + SIZE_SZ))
      newmem = oldmem; /* do nothing */
    else {
      /* Must alloc, copy, free. */
      newmem = malloc_unlocked (av, nb - MALLOC_ALIGN_MASK);
      if (newmem != 0) {
        MALLOC_COPY(newmem, oldmem, oldsize - 2*SIZE_SZ);
        free_unlocked (av, oldmem);
      }
    }
    return newmem;

#else
    /* If !HAVE_MMAP, but chunk_is_mmapped, user must have overwritten mem */
    check_malloc_state();
    MALLOC_FAILURE_ACTION;
    return 0;
#endif
  }
}

/*
  ------------------------------ memalign ------------------------------
*/

static void *memalign_unlocked (mstate av, size_t alignment, size_t bytes)
{
  INTERNAL_SIZE_T nb;             /* padded  request size */
  char*           m;              /* memory returned by malloc call */
  mchunkptr       p;              /* corresponding chunk */
  char*           abrk;           /* alignment point within p */
  mchunkptr       newp;           /* chunk to return */
  INTERNAL_SIZE_T newsize;        /* its size */
  INTERNAL_SIZE_T leadsize;       /* leading space before alignment point */
  mchunkptr       remainder;      /* spare room at end to split off */
  CHUNK_SIZE_T    remainder_size; /* its size */
  INTERNAL_SIZE_T size;

  /* If need less alignment than we give anyway, just relay to malloc */

  if (alignment <= MALLOC_ALIGNMENT)
    return malloc_unlocked (av, bytes);

  /* Otherwise, ensure that it is at least a minimum chunk size */

  if (alignment <  MINSIZE)
    alignment = MINSIZE;

  /* Make sure alignment is power of 2 (in case MINSIZE is not).  */
  if ((alignment & (alignment - 1)) != 0) {
    size_t a = MALLOC_ALIGNMENT * 2;
    while ((CHUNK_SIZE_T)a < (CHUNK_SIZE_T)alignment) a <<= 1;
    alignment = a;
  }

  checked_request2size(bytes, nb);

  /*
    Strategy: find a spot within that chunk that meets the alignment
    request, and then possibly free the leading and trailing space.
  */


  /* Call malloc with worst case padding to hit alignment. */

  m  = (char*)(malloc_unlocked (av, nb + alignment + MINSIZE));

  if (m == 0) return 0; /* propagate failure */

  p = mem2chunk(m);

  if ((((PTR_UINT)(m)) % alignment) != 0) { /* misaligned */

    /*
      Find an aligned spot inside chunk.  Since we need to give back
      leading space in a chunk of at least MINSIZE, if the first
      calculation places us at a spot with less than MINSIZE leader,
      we can move to the next aligned spot -- we've allocated enough
      total room so that this is always possible.
    */

    abrk = (char*)mem2chunk((PTR_UINT)(((PTR_UINT)(m + alignment - 1)) &
                           -((signed long) alignment)));
    if ((CHUNK_SIZE_T)(abrk - (char*)(p)) < MINSIZE)
      abrk += alignment;

    newp = (mchunkptr)(void*)abrk;
    leadsize = abrk - (char*)(p);
    newsize = chunksize(p) - leadsize;

    /* For mmapped chunks, just adjust offset */
    if (chunk_is_mmapped(p)) {
      newp->prev_size = p->prev_size + leadsize;
      set_head(newp, newsize|IS_MMAPPED);
      return chunk2mem(newp);
    }

    /* Otherwise, give back leader, use the rest */
    set_head(newp, newsize | PREV_INUSE);
    set_inuse_bit_at_offset(newp, newsize);
    set_head_size(p, leadsize);
    free_unlocked (av, chunk2mem(p));
    p = newp;

    assert (newsize >= nb &&
            (((PTR_UINT)(chunk2mem(p))) % alignment) == 0);
  }

  /* Also give back spare room at the end */
  if (!chunk_is_mmapped(p)) {
    size = chunksize(p);
    if ((CHUNK_SIZE_T)(size) > (CHUNK_SIZE_T)(nb + MINSIZE)) {
      remainder_size = size - nb;
      remainder = chunk_at_offset(p, nb);
      set_head(remainder, remainder_size | PREV_INUSE);
      set_head_size(p, nb);
      free_unlocked (av, chunk2mem(remainder));
    }
  }

  check_inuse_chunk(p);
  return chunk2mem(p);
}

/*
  ------------------------------ calloc ------------------------------
*/

static void *int_calloc (mstate av, size_t n_elements, size_t elem_size)
{
  mchunkptr p;
  CHUNK_SIZE_T  clearsize;
  CHUNK_SIZE_T  nclears;
  INTERNAL_SIZE_T* d;
  uint64_t total_size;

  /* Check for size_t overflow.  */
  total_size = (uint64_t)n_elements * elem_size;
  if (total_size > SIZE_MAX)
    return NULL;

  void *mem = malloc_unlocked (av, total_size);
  if (mem != 0) {
    p = mem2chunk(mem);

    if (!chunk_is_mmapped(p))
    {
      /*
        Unroll clear of <= 36 bytes (72 if 8byte sizes)
        We know that contents have an odd number of
        INTERNAL_SIZE_T-sized words; minimally 3.
      */

      d = (INTERNAL_SIZE_T*)mem;
      clearsize = chunksize(p) - SIZE_SZ;
      nclears = clearsize / sizeof(INTERNAL_SIZE_T);
      assert(nclears >= 3);

      if (nclears > 9)
        MALLOC_ZERO(d, clearsize);

      else {
        *(d+0) = 0;
        *(d+1) = 0;
        *(d+2) = 0;
        if (nclears > 4) {
          *(d+3) = 0;
          *(d+4) = 0;
          if (nclears > 6) {
            *(d+5) = 0;
            *(d+6) = 0;
            if (nclears > 8) {
              *(d+7) = 0;
              *(d+8) = 0;
            }
          }
        }
      }
    }
#if ! MMAP_CLEARS
    else
    {
      d = (INTERNAL_SIZE_T*)mem;
      /*
        Note the additional SIZE_SZ
      */
      clearsize = chunksize(p) - 2*SIZE_SZ;
      MALLOC_ZERO(d, clearsize);
    }
#endif
  }
  return mem;
}

/*
  ------------------------------ cfree ------------------------------
*/
static void int_cfree (mstate av, void *mem)
{
  free_unlocked (av, mem);
}


/*
  ------------------------------ valloc ------------------------------
*/
static void *int_valloc (mstate av, size_t bytes)
{
  return memalign_unlocked (av, av->pagesize, bytes);
}

/*
  ------------------------------ pvalloc ------------------------------
*/

static void * int_pvalloc (mstate av, size_t bytes)
{
  size_t pagesz;

  pagesz = av->pagesize;
  return memalign_unlocked (av, pagesz, (bytes + pagesz - 1) & ~(pagesz - 1));
}


/*
  ------------------------------ malloc_trim ------------------------------
*/

void *malloc_trim_unlocked (void *state, size_t pad)
{
#ifndef MORECORE_CANNOT_TRIM
  return (void *) (__INTPTR_TYPE__) systrim(pad, state);
#else
  return (void *) 0;
#endif
}

/* 2026 (P17): no trimming in free () from now on (once threads run on
   other cores: agreed with MWC, so the heap's pages never go away under
   them).  An explicit malloc_trim still trims.  With the hold taken.  */
void __ul_malloc_no_trim (void *state)
{
  ((mstate) state)->trim_threshold = (CHUNK_SIZE_T)(-1);
  /* 2026 (P48): and grow the heap by at least 1 MB more than asked
     (dlmalloc's top pad, 0 before): each growth is an
     OS_ChangeDynamicArea, and from a thread on another core that's a SWI
     carried out on core 0 with UnixLib's big lock held, every other
     thread waiting (Strada, 6 Dec: the heap grew 32 KB at a time).  Not
     trimmed, so it costs at most 1 MB of the heap's area.  Only with the
     heap in a dynamic area: in the wimpslot, near its limit, a padded
     growth could fail where the exact one fits.  */
  if (__ul_global.dynamic_num != -1
      && ((mstate) state)->top_pad < (1u << 20))
    ((mstate) state)->top_pad = 1u << 20;
}


#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
/* 2026 (P39): a small cache of freed blocks for each thread on another
   core (MWC aux threads), as glibc's tcache.

   malloc's lock is UnixLib's big lock, so with several aux threads
   calling malloc and free every call waited for the others: CuraEngine's
   slicing loop (5 Dec) spent 4-5 times as long per allocation with 4
   threads as with 1, and couldn't scale past about 1.3 times.  Now an
   aux thread's free of a small block (a chunk of up to TC_MAX_CHUNK
   bytes; P40: and larger ones, below) keeps it in the thread's own
   cache, a number of each size (tc_limit, P43), and its malloc of that
   size takes one back, without the lock.  A malloc that finds none takes
   the lock as before, and also takes more blocks of the size for the
   cache (tc_refill_unlocked).

   To dlmalloc a cached block is still in use, so nothing else changes:
   any thread may free or realloc a block from any other.  Only the
   thread itself touches its cache, so it needs no lock (a signal handler
   that mallocs isn't allowed for anyway).  Threads on core 0, and
   programs without MWC, don't use it.  The cache is given back to the
   heap when the thread's node is freed (pthread/mwcrun.c, aux_free).
   UnixLib$MallocCache set to 0 turns it off.  */
#include <stdio.h>
#include <time.h>
#include <internal/identity.h>
#include <internal/mwc.h>
#include <swis.h>

#define TC_BINS 64
#define TC_MAX_CHUNK (MINSIZE + (TC_BINS - 1) * MALLOC_ALIGNMENT)

/* 2026 (P40): and larger blocks, requests of up to 16 KB, in classes a
   quarter of a power of two apart (chunk sizes, so 8 more than the round
   request sizes std::vector growth tends to ask for).  A freed block goes
   in the largest class it can hold, and a request takes from the
   smallest class that holds it.  CuraEngine (5 Dec): 6.7% of its slicing
   loop's allocations were over 512 bytes, each a trip through the lock
   for the malloc and another for the free.  */
#define TC_LBINS 20
static const unsigned short tc_lbound[TC_LBINS] =
{
  640 + 8, 768 + 8, 896 + 8, 1024 + 8, 1280 + 8, 1536 + 8, 1792 + 8,
  2048 + 8, 2560 + 8, 3072 + 8, 3584 + 8, 4096 + 8, 5120 + 8, 6144 + 8,
  7168 + 8, 8192 + 8, 10240 + 8, 12288 + 8, 14336 + 8, 16384 + 8
};
#define TC_LMAX_CHUNK (16384 + 8)
#define TC_LMAX_REQ 16384

/* 2026 (P43): deeper, and moved to and from the heap in batches.
   CuraEngine (5 Dec, rc30's LockStats): it frees a layer's blocks in a
   burst, far more of one size than the cache kept (16, or 4 above 512
   bytes), so 1.9 million frees a slice went one by one through the lock,
   and the next layer's mallocs then missed.  Now each size keeps up to
   64 blocks (chunks up to 264 bytes), 32 (to 520) or 8 (above), and at
   most TC_BYTES_CAP bytes in all.  A free that finds its size full gives
   half of that size back to the heap under one taking of the lock, and
   a malloc that misses takes half a size's worth at once (as tcmalloc
   and jemalloc do).  */
#define TC_BYTES_CAP (1u << 20)

/* 2026 (P103): twice as deep again (128, 64, 16), so a batch moved
   under the lock is twice as big.  Strada's stage 2 (10 Dec, rc60's
   LockStats): 846,044 takings of the lock on the workers, 96% of them
   malloc's (245,466 misses, 160,845 frees that found their size full),
   with one thread mallocing and another freeing.  The byte cap is
   unchanged.  */
/* 2026 (P111, for Strada, 11 Dec): *Set UnixLib$MallocCacheDepth <n>
   (1 to 8; default 1, as above) multiplies both, for trying deeper
   caches: each size's limit by N (at most 255, the count's range), and
   the byte cap by N.  Read with UnixLib$MallocCache, when the first
   cache is made.  */
static unsigned int tc_depth = 1;
/* (P113) Or the program's own: `int __unixlib_malloc_cache_depth = <n>;',
   or set at run time before the first thread on another core frees (Strada
   sets 2 in its stage 2 only); UnixLib$MallocCacheDepth still overrides
   it.  */
extern int __unixlib_malloc_cache_depth __attribute__ ((weak));
static int tc_depth_var;	/* (P114) set by the variable */

/* 2026 (P114, from Strada, 11 Dec: 2 set in main had no effect, the
   first cache (core 0's, P62) having been made before main)  The
   program's int is looked at again whenever the lock is held for the
   cache (a cache made, a miss's refill, a full size given back), not
   only for the first cache, so a change at any time takes effect for
   every thread's cache from then on.  A change is safe: a size above
   its new limit, or a cache above the byte cap, is given back on its
   next free.  The variable, if set, still wins.  With the lock held.  */
static __inline void
tc_depth_update (void)
{
  if (!tc_depth_var && &__unixlib_malloc_cache_depth)
    {
      int d = __unixlib_malloc_cache_depth;
      if (d >= 1)
	tc_depth = d <= 8 ? (unsigned) d : 8;
    }
}

static __inline unsigned int
tc_limit (unsigned int idx)
{
  unsigned int l = (idx < 32 ? 128 : idx < TC_BINS ? 64 : 16) * tc_depth;
  return l < 255 ? l : 255;
}

struct __ul_tcache
{
  void *head[TC_BINS + TC_LBINS];
  unsigned char count[TC_BINS + TC_LBINS];
  unsigned int bytes;		/* (P43) the chunk sizes kept, in all */
};

static int tc_state;		/* 0 not read, 1 off, 2 on */

/* (P42) Counts for UnixLib$LockStats: hits, misses, blocks kept, frees
   that found their size full (P43: and gave half back), frees of blocks
   too big or mmapped, and (P43) blocks given back in those batches.
   Only counted when the stats are on.  */
extern int __ul_lock_stats_on;
static unsigned int tc_n[7];
#define TC_COUNT_EV(i) \
  do { if (__ul_lock_stats_on) __atomic_fetch_add (&tc_n[i], 1, __ATOMIC_RELAXED); } while (0)

void
__ul_tcache_stats (unsigned int *out)
{
  for (int i = 0; i < 7; i++)
    out[i] = tc_n[i];
  out[7] = tc_depth;		/* (P114) */
}

/* The calling thread, if it has (or may have) a cache.

   2026 (P62): threads on core 0 too (the main thread included), not only
   aux threads.  Strada (7 Dec): core 0's malloc/free pairs took 3 to 6
   times as long as a worker's, every one taking the lock (and, once MWC
   had run a thread in the task, the big cross-core lock as well), where
   a worker's mostly hit its cache.  A core-0 thread can be switched by
   UnixLib's ticker at any point, but only the thread itself uses its
   cache (a finished thread's goes back to the heap in
   __pthread_cleanup_idle, when it can no longer run), and a thread that
   is switched away and back is still the running thread, so reading
   __pthread_running_thread and then using its cache is safe without the
   lock.  *Set UnixLib$MallocCache 0 turns the caches off, as before.  */
/* The switcher's own variable: __pthread_running_thread is a macro here
   that reads the MWC register again (incl-local/pthread.h).  */
extern pthread_t tc_core0_running __asm__ ("__pthread_running_thread");

/* 2026 (P63): the register is read once and an aux thread's answer comes
   first, in a straight line.  As P62 had it, an aux thread took two extra
   branches and a core-0 thread read the register twice (the second time
   through __pthread_running_thread's macro); Strada measured a worker's
   pairs 10-18% slower than before P62.  */
static __inline pthread_t
tc_thread (void)
{
  int reg = __ul_mwc_tpreg;
  if (__builtin_expect (reg > 0, 1))
    {
      pthread_t t;
      __asm__ volatile ("mrc p15, 0, %0, c13, c0, 2" : "=r" (t)); /* TPIDRURW */
      if (__builtin_expect (t != NULL, 1))
	return t;		/* an aux thread */
    }
  else if (reg == 0)
    {
      pthread_t t;
      __asm__ volatile ("mrc p15, 0, %0, c13, c0, 3" : "=r" (t)); /* TPIDRURO */
      if (t != NULL)
	return t;
    }
  return tc_core0_running;	/* (P62) on core 0; NULL early on */
}

/* The size a malloc of BYTES takes from, or -1; *REQ is the request to
   make of the heap for a block of it (for a large size, a whole class's
   worth, so the block goes back to the same size when freed).  */
static __inline int
tc_req_idx (size_t bytes, size_t *req)
{
  if (bytes > TC_LMAX_REQ)
    return -1;
  CHUNK_SIZE_T nb = request2size (bytes);
  if (nb <= TC_MAX_CHUNK)
    {
      *req = bytes;
      return (nb - MINSIZE) / MALLOC_ALIGNMENT;
    }
  unsigned int k = 0;
  while (k < TC_LBINS && tc_lbound[k] < nb)
    k++;
  if (k == TC_LBINS)
    return -1;
  *req = tc_lbound[k] - 2 * SIZE_SZ;
  return TC_BINS + k;
}

/* The size a freed chunk of SIZE goes to, or -1.  */
static __inline int
tc_free_idx (CHUNK_SIZE_T size)
{
  if (size < MINSIZE)
    return -1;
  if (size <= TC_MAX_CHUNK)
    return (size - MINSIZE) / MALLOC_ALIGNMENT;
  /* (P40) The largest class it can serve.  Not blocks much bigger than
     the last class (dlmalloc may give a few bytes more).  */
  if (size < tc_lbound[0] || size > TC_LMAX_CHUNK + 64)
    return -1;
  unsigned int k = TC_LBINS - 1;
  while (tc_lbound[k] > size)
    k--;
  return TC_BINS + k;
}

static __inline void *
tc_pop (struct __ul_tcache *tc, int idx)
{
  void *m = tc->head[idx];
  if (m != NULL)
    {
      tc->head[idx] = *(void **) m;
      tc->count[idx]--;
      tc->bytes -= chunksize (mem2chunk (m));
    }
  return m;
}

static __inline void
tc_push (struct __ul_tcache *tc, int idx, void *mem, CHUNK_SIZE_T size)
{
  *(void **) mem = tc->head[idx];
  tc->head[idx] = mem;
  tc->count[idx]++;
  tc->bytes += size;
}

/* Room for one more of SIZE in IDX?  */
static __inline int
tc_room (const struct __ul_tcache *tc, int idx, CHUNK_SIZE_T size)
{
  return tc->count[idx] < tc_limit (idx)
	 && tc->bytes + size <= TC_BYTES_CAP * tc_depth;
}

#ifdef UL_BIG_AREAS
/* 2026 (P158, from Strada, 21 Dec): UnixLib$MallocZero chooses whether
   malloc's blocks from the own mmap area are zeroed, as before P152.
   (P160, 21 Dec) Zeroed is the default again, because code that wrongly
   relies on it is common in ported software; *Set UnixLib$MallocZero 0
   when the program starts gives P152's faster unzeroed blocks.  Read once
   (with malloc's lock held).  */
static int ul_malloc_zero = -1;

static int
ul_malloc_zero_wanted (void)
{
  if (ul_malloc_zero < 0)
    {
      char v[4];
      int len = 0;
      ul_malloc_zero = _swix (OS_ReadVarVal, _INR(0,4) | _OUT(2),
			      "UnixLib$MallocZero", v, sizeof (v) - 1, 0, 3,
			      &len) == NULL
		       && len == 1 && v[0] == '0' ? 0 : 1;
    }
  return ul_malloc_zero;
}
#endif

/* With the lock held: make the thread's cache if it has none yet.  */
static struct __ul_tcache *
tc_make_unlocked (mstate av, pthread_t t)
{
  if (tc_state == 0)
    {
      char v[4];
      int len = 0;
      tc_state = 2;
      if (_swix (OS_ReadVarVal, _INR(0,4) | _OUT(2), "UnixLib$MallocCache",
		 v, sizeof (v) - 1, 0, 3, &len) == NULL
	  && len == 1 && v[0] == '0')
	tc_state = 1;
      /* (P111) */
      len = 0;
      if (_swix (OS_ReadVarVal, _INR(0,4) | _OUT(2),
		 "UnixLib$MallocCacheDepth", v, sizeof (v) - 1, 0, 3, &len)
	  == NULL && len == 1 && v[0] >= '1' && v[0] <= '8')
	{
	  tc_depth = v[0] - '0';
	  tc_depth_var = 1;
	}
    }
  tc_depth_update ();
  if (tc_state != 2)
    return NULL;
  struct __ul_tcache *tc = malloc_unlocked (av, sizeof (*tc));
  if (tc != NULL)
    {
      memset (tc, 0, sizeof (*tc));
      t->mwc_tcache = tc;
    }
  return tc;
}

/* With the lock held, after a miss on IDX: take half a size's worth of
   blocks of REQ bytes from the heap for the cache.  */
static void
tc_refill_unlocked (mstate av, struct __ul_tcache *tc, int idx, size_t req)
{
  tc_depth_update ();	/* (P114) */
  unsigned int want = tc_limit (idx) / 2;
  for (unsigned int i = 0; i < want; i++)
    {
      void *m = malloc_unlocked (av, req);
      if (m == NULL)
	break;
      CHUNK_SIZE_T size = chunksize (mem2chunk (m));
      int j = tc_free_idx (size);
      if (j < 0 || !tc_room (tc, j, size))
	{
	  free_unlocked (av, m);
	  break;
	}
      tc_push (tc, j, m, size);
    }
}

/* With the lock held: MEM's size IDX is full (or the cache's bytes are):
   give half of IDX back to the heap, and more if the bytes still don't
   allow MEM, then keep MEM.  */
static void
tc_flush_put_unlocked (mstate av, struct __ul_tcache *tc, int idx,
		       void *mem, CHUNK_SIZE_T size)
{
  tc_depth_update ();	/* (P114) */
  unsigned int n = (tc->count[idx] + 1) / 2;
  while (n-- > 0)
    {
      void *m = tc_pop (tc, idx);
      if (m == NULL)
	break;
      free_unlocked (av, m);
      TC_COUNT_EV (6);
    }
  /* Over the byte limit: give back from the largest sizes first.  */
  for (int j = TC_BINS + TC_LBINS - 1;
       j >= 0 && tc->bytes + size > TC_BYTES_CAP * tc_depth; )
    {
      void *m = tc_pop (tc, j);
      if (m == NULL)
	{
	  j--;
	  continue;
	}
      free_unlocked (av, m);
      TC_COUNT_EV (6);
    }
  if (tc_room (tc, idx, size))
    tc_push (tc, idx, mem, size);
  else
    free_unlocked (av, mem);
}

void
__ul_tcache_release_unlocked (pthread_t t)
{
  struct __ul_tcache *tc = t->mwc_tcache;
  mstate av = __ul_global.malloc_state;

  if (tc == NULL)
    return;
  t->mwc_tcache = NULL;
  for (int i = 0; i < TC_BINS + TC_LBINS; i++)
    for (void *m = tc->head[i]; m != NULL; )
      {
	void *next = *(void **) m;
	free_unlocked (av, m);
	m = next;
      }
  free_unlocked (av, tc);
}
#endif


/* 2026 (P159, from Strada and GTK, 21 Dec): UnixLib$MallocCheck set to 1
   when the program starts, to find heap corruption nearer its cause:
   - the threads' malloc caches are off, so every free goes through the
     checks below;
   - fastbins are off (mallopt M_MXFAST 0), so every freed block is
     marked free at once;
   - a free checks the block's header: aligned, a sane size, and marked
     in use by the next chunk.  A bad pointer, a block freed twice, or a
     header written over makes it report (on stderr: the pointer, the
     size word, the caller) and abort, whose signal report gives the
     backtrace;
   - freed memory is filled with &55 and new memory with &AA, so a read
     after a free, or of memory never written, gives the same wrong
     values each time instead of whatever was there.
   Slow (every byte of every block is written twice); for testing only.
   calloc still zeroes what it returns.  Read once, at the first malloc
   or free (before main).  */
static int ul_mcheck = -1;

static void
ul_mcheck_read (void)
{
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  char v[4];
  int len = 0;
  ul_mcheck = _swix (OS_ReadVarVal, _INR(0,4) | _OUT(2), "UnixLib$MallocCheck",
		     v, sizeof (v) - 1, 0, 3, &len) == NULL
	      && len == 1 && v[0] == '1';
  if (ul_mcheck)
    {
      extern int __mallopt (int, int);
      tc_state = 1;		/* the caches off */
      /* No fastbins either: a block in one still looks in use to the
	 next chunk, so a second free of it wasn't seen (Pi 4, 21 Dec).  */
      (void) __mallopt (M_MXFAST, 0);
    }
#else
  ul_mcheck = 0;
#endif
}

static size_t
ul_mcheck_usable (mchunkptr p)
{
  return chunksize (p) - (chunk_is_mmapped (p) ? 2 * SIZE_SZ : SIZE_SZ);
}

static void *
ul_mcheck_malloc (size_t bytes)
{
  struct ul_global *gbl = &__ul_global;
  void *ptr;
  if (gbl->pthread_system_running)
    __pthread_disable_ints ();
  ptr = malloc_unlocked (gbl->malloc_state, bytes);
  if (gbl->pthread_system_running)
    __pthread_enable_ints ();
  if (ptr != NULL)
    memset (ptr, 0xAA, ul_mcheck_usable (mem2chunk (ptr)));
  return ptr;
}

static char *
ul_mcheck_hex (char *o, unsigned int v)
{
  *o++ = '&';
  for (int i = 28; i >= 0; i -= 4)
    *o++ = "0123456789ABCDEF"[(v >> i) & 15];
  return o;
}

static void __attribute__ ((noreturn))
ul_mcheck_bad (void *ptr, unsigned int size_word, unsigned int caller,
	       const char *why)
{
  char line[240], *o = line;
  for (const char *t = "UnixLib$MallocCheck: free of a bad block "; *t; )
    *o++ = *t++;
  o = ul_mcheck_hex (o, __RA (ptr));
  for (const char *t = " (size word "; *t; )
    *o++ = *t++;
  o = ul_mcheck_hex (o, size_word);
  for (const char *t = ") from "; *t; )
    *o++ = *t++;
  o = ul_mcheck_hex (o, caller);
  *o++ = ':';
  *o++ = ' ';
  while (*why && o < line + sizeof (line) - 2)
    *o++ = *why++;
  *o++ = '\n';
  (void) write (2, line, o - line);
  abort ();
}

static void
ul_mcheck_free (void *ptr, unsigned int caller)
{
  struct ul_global *gbl = &__ul_global;
  mchunkptr p = mem2chunk (ptr);
  if (!aligned_OK (ptr))
    ul_mcheck_bad (ptr, 0, caller, "not aligned (not from malloc)");
  CHUNK_SIZE_T size = chunksize (p);
  if (size < MINSIZE || (size & MALLOC_ALIGN_MASK) != 0
      || size > 0x40000000u)
    ul_mcheck_bad (ptr, p->size, caller,
		   "size isn't sane (not from malloc, or written over)");
  if (gbl->pthread_system_running)
    __pthread_disable_ints ();
  mstate av = (mstate) gbl->malloc_state;
  if (!chunk_is_mmapped (p)
      && (p == av->top
	  || ((char *) p < (char *) av->top
	      && (char *) p + size > (char *) av->top)))
    {
      if (gbl->pthread_system_running)
	__pthread_enable_ints ();
      ul_mcheck_bad (ptr, p->size, caller,
		     "freed already (it is the heap's free top now), or its"
		     " header written over");
    }
  if (!chunk_is_mmapped (p) && !inuse_bit_at_offset (p, size))
    {
      if (gbl->pthread_system_running)
	__pthread_enable_ints ();
      ul_mcheck_bad (ptr, p->size, caller,
		     "not in use (freed already, or its neighbour's header"
		     " written over)");
    }
  memset (ptr, 0x55, ul_mcheck_usable (p));
  free_unlocked (gbl->malloc_state, ptr);
  if (gbl->pthread_system_running)
    __pthread_enable_ints ();
}

/* Standard C malloc interface functions.  Note that we explicitly
   disable contexting switching rather than use a mutex here, because
   the internal pthread code uses the malloc functions to reserve space
   for pthread structures.  There is a race condition between the pthread
   context switcher and malloc, if a context switch occurs during a
   malloc call.  */
void *__malloc (size_t bytes)
{
  struct ul_global *gbl = &__ul_global;

  /* (P159) */
  if (__builtin_expect (ul_mcheck != 0, 0))
    {
      if (ul_mcheck < 0)
	ul_mcheck_read ();
      if (ul_mcheck > 0)
	return ul_mcheck_malloc (bytes);
    }

  void *ptr;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  pthread_t t = tc_thread ();
  if (t != NULL)
    {
      /* (P39) An aux thread: its own cache first, without the lock.  */
      size_t req = bytes;
      int idx = tc_req_idx (bytes, &req);
      struct __ul_tcache *tc = t->mwc_tcache;
      if (tc != NULL && idx >= 0)
	{
	  ptr = tc_pop (tc, idx);
	  if (ptr != NULL)
	    {
	      TC_COUNT_EV (0);
	      return ptr;
	    }
	  TC_COUNT_EV (1);
	}
      /* (P62: a core-0 thread may be the only thread: then no lock, as
	 below.  An aux thread means the thread system is running.)  */
      int lock = gbl->pthread_system_running;
      if (lock)
	__pthread_disable_ints ();
      if (tc == NULL && tc_state != 1)
	tc = tc_make_unlocked (gbl->malloc_state, t);
      if (tc != NULL && idx >= 0)
	{
	  ptr = malloc_unlocked (gbl->malloc_state, req);
	  if (ptr != NULL)
	    tc_refill_unlocked (gbl->malloc_state, tc, idx, req);	/* (P43) */
	}
      else
	ptr = malloc_unlocked (gbl->malloc_state, bytes);
      if (lock)
	__pthread_enable_ints ();
      return ptr;
    }
#endif
  if (gbl->pthread_system_running)
    __pthread_disable_ints ();
  ptr = malloc_unlocked (gbl->malloc_state, bytes);
  if (gbl->pthread_system_running)
    __pthread_enable_ints ();
  return ptr;
}
weak_alias (__malloc, malloc)

void __free (void *ptr)
{
  struct ul_global *gbl = &__ul_global;

  /* 2026 (P108): free (NULL) does nothing, without the lock.  It took
     the (big) lock every time: Strada's stage 2 (11 Dec), 277,318 of
     534,132 takings on the workers were free (NULL) (WebKit's fastFree
     of null pointers).  */
  if (ptr == NULL)
    return;

  /* (P159) */
  if (__builtin_expect (ul_mcheck != 0, 0))
    {
      if (ul_mcheck < 0)
	ul_mcheck_read ();
      if (ul_mcheck > 0)
	{
	  ul_mcheck_free (ptr, __RA (__builtin_return_address (0)));
	  return;
	}
    }

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* (P39) An aux thread keeps a small block in its own cache.  */
  if (ptr != NULL)
    {
      pthread_t t = tc_thread ();
      struct __ul_tcache *tc = t != NULL ? t->mwc_tcache : NULL;
      /* 2026 (P103): a thread on another core that frees before it has
	 malloced (one that frees what others made) gets its cache here,
	 as malloc makes one; every free of such a thread took the lock
	 (Strada: 277,440 takings at one free).  Not on core 0: there a
	 finished thread's node is freed while it is still the running
	 thread (__pthread_cleanup_idle), and a cache made for it then
	 was written after the node had gone (errnotest).  2026 (P107):
	 any thread running on another core, not only those made there
	 (Strada's stage 2: 278,934 takings at this free with rc64, from
	 threads on the workers without a cache).  */
      if (tc == NULL && t != NULL && tc_state != 1
	  && (t->mwc_aux || __ul_mwc_aux_self ()))
	{
	  int lock = gbl->pthread_system_running;
	  if (lock)
	    __pthread_disable_ints ();
	  tc = tc_make_unlocked (gbl->malloc_state, t);
	  if (tc == NULL)
	    free_unlocked (gbl->malloc_state, ptr);
	  if (lock)
	    __pthread_enable_ints ();
	  if (tc == NULL)
	    return;
	}
      if (tc != NULL)
	{
	  mchunkptr p = mem2chunk (ptr);
	  if (chunk_is_mmapped (p))
	    TC_COUNT_EV (5);
	  else
	    {
	      CHUNK_SIZE_T size = chunksize (p);
	      int idx = tc_free_idx (size);
	      if (idx < 0)
		TC_COUNT_EV (4);
	      else if (tc_room (tc, idx, size))
		{
		  tc_push (tc, idx, ptr, size);
		  TC_COUNT_EV (2);
		  return;
		}
	      else
		{
		  /* (P43) Full: give half back in one taking.  */
		  TC_COUNT_EV (3);
		  int lock = gbl->pthread_system_running;	/* (P62) */
		  if (lock)
		    __pthread_disable_ints ();
		  tc_flush_put_unlocked (gbl->malloc_state, tc, idx, ptr, size);
		  if (lock)
		    __pthread_enable_ints ();
		  return;
		}
	    }
	}
    }
#endif
  if (gbl->pthread_system_running)
    __pthread_disable_ints ();
  free_unlocked (gbl->malloc_state, ptr);
  if (gbl->pthread_system_running)
    __pthread_enable_ints ();
}
weak_alias (__free, free)

void *__realloc (void *ptr, size_t bytes)
{
  struct ul_global *gbl = &__ul_global;

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P103): a small block of a thread with a cache: a block that
     already fits (and dlmalloc wouldn't split) is kept; otherwise a new
     one through malloc, the contents copied and the old one freed, each
     from or to the cache when they can be, without the lock.  As
     dlmalloc's realloc, the old block's usable bytes are copied (up to
     the new size).  */
  if (ptr != NULL && bytes != 0 && bytes <= TC_LMAX_REQ)
    {
      pthread_t t = tc_thread ();
      if (t != NULL && t->mwc_tcache != NULL)
	{
	  mchunkptr p = mem2chunk (ptr);
	  CHUNK_SIZE_T oldsize = chunksize (p);
	  if (!chunk_is_mmapped (p) && oldsize <= TC_LMAX_CHUNK + 64)
	    {
	      CHUNK_SIZE_T nb = request2size (bytes);
	      if (oldsize >= nb && oldsize - nb < MINSIZE)
		return ptr;
	      void *n = __malloc (bytes);
	      if (n == NULL)
		return NULL;	/* (the old block is left as it was) */
	      size_t keep = oldsize - SIZE_SZ;
	      memcpy (n, ptr, keep < bytes ? keep : bytes);
	      __free (ptr);
	      return n;
	    }
	}
    }
#endif

  if (gbl->pthread_system_running)
    __pthread_disable_ints ();
  ptr = realloc_unlocked (gbl->malloc_state, ptr, bytes);
  if (gbl->pthread_system_running)
    __pthread_enable_ints ();
  return ptr;
}
weak_alias (__realloc, realloc)


void *__memalign (size_t alignment, size_t bytes)
{
  void *ptr;
  struct ul_global *gbl = &__ul_global;

  /* 2026 (P142): an alignment malloc gives anyway (memalign_unlocked would
     call it): through __malloc, so it uses the thread's cache and, on a
     hit, takes no lock.  C++'s aligned new and NEON code ask for 8.  */
  if (alignment <= MALLOC_ALIGNMENT)
    return __malloc (bytes);

  if (gbl->pthread_system_running)
    __pthread_disable_ints ();
  ptr = memalign_unlocked (gbl->malloc_state, alignment, bytes);
  if (gbl->pthread_system_running)
    __pthread_enable_ints ();
  return ptr;
}
weak_alias (__memalign, memalign)

int __posix_memalign(void **memptr, size_t alignment, size_t size)
{
  assert(memptr);

  /* If the alignment has more than 1 bit set, then it's not a power of 2.  */
  if (__builtin_popcount(alignment) != 1 || (alignment & 3) != 0)
    return EINVAL;

  void *ptr = __memalign(alignment, size);

  *memptr = ptr;

  return ptr ? 0 : ENOMEM;
}
weak_alias (__posix_memalign, posix_memalign)

/* 2026 (P142): C11's aligned_alloc (it was declared for the SharedCLibrary
   build only, and defined nowhere).  ALIGNMENT must be a power of 2;
   C17 dropped the rule that SIZE be a multiple of it.  */
void *__aligned_alloc (size_t alignment, size_t size)
{
  if (alignment == 0 || (alignment & (alignment - 1)) != 0)
    {
      errno = EINVAL;
      return NULL;
    }
  return __memalign (alignment, size);
}
/* Weak, as malloc's other names: a program with its own aligned_alloc
   (a common shim for C libraries without one) still links (review).  */
weak_alias (__aligned_alloc, aligned_alloc)

void *__valloc (size_t bytes)
{
  void *ptr;
  struct ul_global *gbl = &__ul_global;

  if (gbl->pthread_system_running)
    __pthread_disable_ints ();
  ptr = int_valloc (gbl->malloc_state, bytes);
  if (gbl->pthread_system_running)
    __pthread_enable_ints ();
  return ptr;
}
weak_alias (__valloc, valloc)

void *__pvalloc (size_t bytes)
{
  void *ptr;
  struct ul_global *gbl = &__ul_global;

  if (gbl->pthread_system_running)
    __pthread_disable_ints ();
  ptr = int_pvalloc (gbl->malloc_state, bytes);
  if (gbl->pthread_system_running)
    __pthread_enable_ints ();
  return ptr;
}
weak_alias (__pvalloc, pvalloc)

void *__calloc (size_t n, size_t elem_size)
{
  void *ptr;
  struct ul_global *gbl = &__ul_global;

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P103): a small block for a thread with a cache: malloc (from
     the cache if it can) and zero it.  */
  {
    size_t bytes = n * elem_size;
    if ((n == 0 || bytes / n == elem_size) && bytes != 0
	&& bytes <= TC_LMAX_REQ)
      {
	pthread_t t = tc_thread ();
	if (t != NULL && t->mwc_tcache != NULL)
	  {
	    ptr = __malloc (bytes);
	    if (ptr != NULL)
	      memset (ptr, 0, bytes);
	    return ptr;
	  }
      }
  }
#endif

  if (gbl->pthread_system_running)
    __pthread_disable_ints ();
  ptr = int_calloc (gbl->malloc_state, n, elem_size);
  if (gbl->pthread_system_running)
    __pthread_enable_ints ();
  return ptr;
}
weak_alias (__calloc, calloc)

void __cfree (void *ptr)
{
  struct ul_global *gbl = &__ul_global;

  if (gbl->pthread_system_running)
    __pthread_disable_ints ();
  int_cfree (gbl->malloc_state, ptr);
  if (gbl->pthread_system_running)
    __pthread_enable_ints ();
}
weak_alias (__cfree, cfree)

int __malloc_trim (size_t bytes)
{
  int result;
  struct ul_global *gbl = &__ul_global;

  if (gbl->pthread_system_running)
    __pthread_disable_ints ();
  result = (int) (__INTPTR_TYPE__) malloc_trim_unlocked (gbl->malloc_state, bytes);
  if (gbl->pthread_system_running)
    __pthread_enable_ints ();
  return result;
}
weak_alias (__malloc_trim, malloc_trim)

/* 2026 (P54, from riscos-unixlib-web W48): mallopt, declared above but
   never defined in UnixLib's copy of dlmalloc.  M_MMAP_THRESHOLD sets the
   size from which blocks are mapped in the own mmap area (64 KB;
   P54), M_MMAP_MAX the number of blocks in areas of their own (P37) and
   0 stops both.  Returns 1 if PARAM is known and VALUE acceptable.  */
int __mallopt (int param, int value)
{
  struct ul_global *gbl = &__ul_global;
  mstate av = (mstate) gbl->malloc_state;
  int ok = 1;

  if (av == NULL)
    return 0;
  if (gbl->pthread_system_running)
    __pthread_disable_ints ();
  malloc_consolidate (av);
  switch (param)
    {
    case M_MXFAST:
      if (value >= 0 && value <= MAX_FAST_SIZE)
	set_max_fast (av, value);
      else
	ok = 0;
      break;
    case M_TRIM_THRESHOLD:
      av->trim_threshold = value;
      break;
    case M_TOP_PAD:
      av->top_pad = value;
      break;
    case M_MMAP_THRESHOLD:
      if (value < 0)
	ok = 0;
#ifdef UL_BIG_AREAS
      else
	ul_map_min = value < (int) MINSIZE ? MINSIZE : value;
#else
      else
	av->mmap_threshold = value;
#endif
      break;
    case M_MMAP_MAX:
      av->n_mmaps_max = value;
#ifdef UL_BIG_AREAS
      if (value <= 0)
	ul_map_state = -1;
#endif
      break;
    default:
      ok = 0;
    }
  if (gbl->pthread_system_running)
    __pthread_enable_ints ();
  return ok;
}
weak_alias (__mallopt, mallopt)


#include <stdio.h>
#include <time.h>
#include <swis.h>

/* 2026 (P52): mallinfo () and malloc_stats (), and UnixLib$MallocStats.

   *Set UnixLib$MallocStats <file> before a program starts, and a line is
   added to the file every 5 seconds (UnixLib$MallocStatsEvery <seconds>
   sets the interval, 1 to 3600) while the program mallocs, and one at
   exit: the heap's areas (size, and the address space their maxima
   hold), the top chunk, what is in use and free, the free chunks by
   kind with the largest, and since the previous line the work done: the
   calls that took malloc's lock, fast bin merges (and the chunks they
   took), unsorted chunks binned, large-bin inserts and the steps their
   sorting took, large-bin scans and their steps, sbrk calls and
   failures, failed requests (and the last size), and the last error
   RISC OS gave the heap.  Written with the file SWIs (no stdio, no
   heap), with malloc's lock held.  Each line takes a walk of the free
   chunks.  */
/* (mst_state: 0 off, 2 on) */
static char mst_file[200];
static unsigned int mst_every_ns_hi;	/* interval, in 2^20 ns units */
static unsigned int mst_tick;
static long long mst_last, mst_t0;
static __typeof__ (mst) mst_prev;

static char *
mst_s (char *p, const char *t)
{
  while (*t)
    *p++ = *t++;
  return p;
}

static char *
mst_u (char *p, unsigned int v)
{
  char d[12];
  int m = 0;
  do
    d[m++] = '0' + v % 10;
  while ((v /= 10) != 0);
  while (m)
    *p++ = d[--m];
  return p;
}

/* V bytes as "N.NM" (or "NK" below 1 MB).  */
static char *
mst_m (char *p, unsigned int v)
{
  if (v < (1u << 20))
    return mst_s (mst_u (p, (v + 1023) >> 10), "K");
  p = mst_u (p, v >> 20);
  *p++ = '.';
  p = mst_u (p, ((v & 0xFFFFF) * 10) >> 20);
  return mst_s (p, "M");
}

/* The free chunks: OUT [0] fast count, [1] bytes, [2] small count,
   [3] bytes, [4] large count, [5] bytes, [6] unsorted count, [7] bytes,
   [8] largest (top not included), [9] top.  */
static void
mst_walk (mstate av, unsigned int *out)
{
  for (int i = 0; i < 10; i++)
    out[i] = 0;
  if (av->max_fast == 0)
    return;
  for (int i = 0; i < NFASTBINS; i++)
    for (mchunkptr q = av->fastbins[i]; q != 0; q = q->fd)
      {
	out[0]++;
	out[1] += chunksize (q);
	if (chunksize (q) > out[8])
	  out[8] = chunksize (q);
      }
  for (int i = 1; i < NBINS; i++)
    {
      mbinptr b = bin_at (av, i);
      int k = i == 1 ? 6 : i < NSMALLBINS ? 2 : 4;
      for (mchunkptr q = last (b); q != b; q = q->bk)
	{
	  unsigned int sz = chunksize (q);
	  out[k]++;
	  out[k + 1] += sz;
	  if (sz > out[8])
	    out[8] = sz;
	}
    }
  out[9] = av->top ? chunksize (av->top) : 0;
}

extern void __ul_heap_info (unsigned int *out, const char **what,
			    unsigned int *num, const char **mess);

/* One line of the stats, into LINE (at least 600 bytes).  */
static int
mst_line (mstate av, char *line, const char *when)
{
  unsigned int w[10], h[8], num;
  const char *what, *mess;
  char *p = line;

  mst_walk (av, w);
  __ul_heap_info (h, &what, &num, &mess);
  unsigned int fr = w[1] + w[3] + w[5] + w[7] + w[9];
  unsigned int arena = av->sbrked_mem;
  p = mst_s (p, "mallocstats ");
  p = mst_s (p, when);
  p = mst_s (p, ": heap ");
  p = mst_m (p, arena);
  if (h[0] == 0)
    p = mst_s (p, " (application slot)");
  else
    {
      p = mst_s (p, " (areas ");
      p = mst_u (p, h[0]);
      p = mst_s (p, " size ");
      p = mst_m (p, h[1]);
      p = mst_s (p, " of max ");
      p = mst_m (p, h[2]);
      p = mst_s (p, ", segments ");
      p = mst_u (p, h[3] + 1);
      p = mst_s (p, ")");
    }
  p = mst_s (p, " in use ");
  p = mst_m (p, arena > fr ? arena - fr : 0);
  p = mst_s (p, " free ");
  p = mst_m (p, fr);
  p = mst_s (p, " top ");
  p = mst_m (p, w[9]);
  p = mst_s (p, "; free chunks fast ");
  p = mst_u (p, w[0]);
  p = mst_s (p, "/");
  p = mst_m (p, w[1]);
  p = mst_s (p, " small ");
  p = mst_u (p, w[2]);
  p = mst_s (p, "/");
  p = mst_m (p, w[3]);
  p = mst_s (p, " large ");
  p = mst_u (p, w[4]);
  p = mst_s (p, "/");
  p = mst_m (p, w[5]);
  p = mst_s (p, " unsorted ");
  p = mst_u (p, w[6]);
  p = mst_s (p, "/");
  p = mst_m (p, w[7]);
  p = mst_s (p, " largest ");
  p = mst_m (p, w[8]);
  p = mst_s (p, "; mapped ");
  p = mst_u (p, av->n_mmaps);
  p = mst_s (p, "/");
  p = mst_m (p, av->mmapped_mem);
  p = mst_s (p, " (Block areas ");
  p = mst_u (p, h[4]);
  p = mst_s (p, " max ");
  p = mst_m (p, h[6]);
  p = mst_s (p, ")\n  since last: malloc ");
  p = mst_u (p, mst.mallocs - mst_prev.mallocs);
  p = mst_s (p, " free ");
  p = mst_u (p, mst.frees - mst_prev.frees);
  p = mst_s (p, " merges on malloc ");
  p = mst_u (p, mst.consol_malloc - mst_prev.consol_malloc);
  p = mst_s (p, " on free ");
  p = mst_u (p, mst.consol_free - mst_prev.consol_free);
  p = mst_s (p, " chunks ");
  p = mst_u (p, mst.consol_chunks - mst_prev.consol_chunks);
  p = mst_s (p, " unsorted ");
  p = mst_u (p, mst.unsorted - mst_prev.unsorted);
  p = mst_s (p, " sorted inserts ");
  p = mst_u (p, mst.sort_ins - mst_prev.sort_ins);
  p = mst_s (p, " steps ");
  p = mst_u (p, mst.sort_steps - mst_prev.sort_steps);
  p = mst_s (p, " scans ");
  p = mst_u (p, mst.scans - mst_prev.scans);
  p = mst_s (p, " steps ");
  p = mst_u (p, mst.scan_steps - mst_prev.scan_steps);
  p = mst_s (p, " sbrk ");
  p = mst_u (p, mst.sbrks - mst_prev.sbrks);
  p = mst_s (p, " failed ");
  p = mst_u (p, mst.sbrk_fails - mst_prev.sbrk_fails);
#ifdef UL_BIG_AREAS
  {
    /* (P54) The own mmap area, since the last line.  */
    extern int __pmp_stats (unsigned int *);
    extern unsigned int __pmp_stats_ahead (void);
    static unsigned int prev[9];
    unsigned int v[9];
    if (__pmp_stats (v))
      {
	v[8] = __pmp_stats_ahead ();
	p = mst_s (p, "\n  own mmap: maps ");
	p = mst_u (p, v[0] - prev[0]);
	p = mst_s (p, " (from the cache ");
	p = mst_u (p, v[2] - prev[2]);
	p = mst_s (p, ") unmaps ");
	p = mst_u (p, v[1] - prev[1]);
	p = mst_s (p, " pages taken ");
	p = mst_u (p, v[3] - prev[3]);
	p = mst_s (p, " given back ");
	p = mst_u (p, v[4] - prev[4]);
	p = mst_s (p, " (ahead ");
	p = mst_u (p, v[8] - prev[8]);
	p = mst_s (p, ") SWIs ");
	p = mst_u (p, v[5] - prev[5]);
	p = mst_s (p, "; cached ");
	p = mst_m (p, v[6] * 4096);
	p = mst_s (p, ", areas ");
	p = mst_u (p, v[7]);
	for (int i = 0; i < 9; i++)
	  prev[i] = v[i];
      }
  }
#endif
  p = mst_s (p, "; requests failed ");
  p = mst_u (p, mst.fails);
  if (mst.fails)
    {
      p = mst_s (p, " (last ");
      p = mst_u (p, mst.fail_size);
      p = mst_s (p, " bytes)");
    }
  if (h[7])
    {
      p = mst_s (p, "; heap errors ");
      p = mst_u (p, h[7]);
      p = mst_s (p, ", last ");
      p = mst_s (p, what ? what : "?");
      if (num)
	{
	  p = mst_s (p, ": &");
	  for (int i = 0; i < 8; i++)
	    *p++ = "0123456789ABCDEF"[(num >> (28 - 4 * i)) & 15];
	}
      if (mess && *mess)
	{
	  p = mst_s (p, " ");
	  p = mst_s (p, mess);
	}
    }
  *p++ = '\n';
  *p = '\0';
  mst_prev = mst;
  return p - line;
}

static void
mst_append (const char *line, int n)
{
  int fh = 0;
  unsigned int ext = 0;
  if (_swix (OS_Find, _INR(0,1) | _OUT(0), 0xCC, mst_file, &fh) != NULL
      || fh == 0)
    if (_swix (OS_Find, _INR(0,1) | _OUT(0), 0x8C, mst_file, &fh) != NULL
	|| fh == 0)
      return;
  (void) _swix (OS_Args, _INR(0,1) | _OUT(2), 2, fh, &ext);
  (void) _swix (OS_GBPB, _INR(0,4), 1, fh, line, n, ext);
  (void) _swix (OS_Find, _INR(0,1), 0, fh);
}

static long long
mst_now (void)
{
  struct timespec ts;
  if (clock_gettime (CLOCK_MONOTONIC, &ts) != 0)
    return 0;
  return (long long) ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static char mst_buf[800];

/* With malloc's lock held, from malloc_unlocked: every 4096 calls, look
   at the time.  */
static void
mst_maybe (mstate av)
{
  if (++mst_tick < 4096)
    return;
  mst_tick = 0;
  long long now = mst_now ();
  if (now - mst_last < (long long) mst_every_ns_hi << 20)
    return;
  mst_last = now;
  char when[24], *p = when;
  unsigned int ds = (unsigned int) ((now - mst_t0) / 100000000LL);
  p = mst_u (p, ds / 10);
  *p++ = '.';
  p = mst_u (p, ds % 10);
  mst_s (p, "s")[0] = '\0';
  int n = mst_line (av, mst_buf, when);
  mst_append (mst_buf, n);
}

static void
mst_init (void)
{
  int len = 0;
  char v[12];
  if (_swix (OS_ReadVarVal, _INR(0,4) | _OUT(2), "UnixLib$MallocStats",
	     mst_file, sizeof (mst_file) - 1, 0, 3, &len) != NULL
      || len <= 0 || len >= (int) sizeof (mst_file))
    return;
  mst_file[len] = '\0';
  unsigned int secs = 5;
  if (_swix (OS_ReadVarVal, _INR(0,4) | _OUT(2), "UnixLib$MallocStatsEvery",
	     v, sizeof (v) - 1, 0, 3, &len) == NULL
      && len > 0 && len < (int) sizeof (v))
    {
      unsigned int u = 0;
      int i;
      for (i = 0; i < len && v[i] >= '0' && v[i] <= '9'; i++)
	u = u * 10 + (v[i] - '0');
      if (i > 0 && u >= 1 && u <= 3600)
	secs = u;
    }
  /* (2^20 ns units: an interval of up to an hour fits.)  */
  mst_every_ns_hi = (unsigned int) ((secs * 1000000000ULL) >> 20);
  mst_t0 = mst_last = mst_now ();
  mst_state = 2;
}

/* At exit (unix/unix.c), before the heap goes: the last line.  Once.  */
void
__ul_malloc_stats_exit (void)
{
  struct ul_global *gbl = &__ul_global;
  if (mst_state != 2 || gbl->malloc_state == NULL)
    return;
  mst_state = 0;
  if (gbl->pthread_system_running)
    __pthread_disable_ints ();
  int n = mst_line ((mstate) gbl->malloc_state, mst_buf, "at exit");
  mst_append (mst_buf, n);
  if (gbl->pthread_system_running)
    __pthread_enable_ints ();
}

struct mallinfo __mallinfo (void)
{
  struct ul_global *gbl = &__ul_global;
  mstate av = (mstate) gbl->malloc_state;
  struct mallinfo mi;
  unsigned int w[10];

  memset (&mi, 0, sizeof (mi));
  if (av == NULL)
    return mi;
  if (gbl->pthread_system_running)
    __pthread_disable_ints ();
  mst_walk (av, w);
  unsigned int fr = w[1] + w[3] + w[5] + w[7] + w[9];
  mi.arena = av->sbrked_mem;
  mi.ordblks = w[2] + w[4] + w[6] + 1;
  mi.smblks = w[0];
  mi.hblks = av->n_mmaps;
  mi.hblkhd = av->mmapped_mem;
  mi.usmblks = av->max_total_mem;
  mi.fsmblks = w[1];
  mi.uordblks = av->sbrked_mem > fr ? av->sbrked_mem - fr : 0;
  mi.fordblks = fr;
  mi.keepcost = w[9];
  if (gbl->pthread_system_running)
    __pthread_enable_ints ();
  return mi;
}
weak_alias (__mallinfo, mallinfo)

/* glibc's: a summary on stderr (here the stats' line).  */
void __malloc_stats (void)
{
  struct ul_global *gbl = &__ul_global;
  static char buf[800];
  if (gbl->malloc_state == NULL)
    return;
  if (gbl->pthread_system_running)
    __pthread_disable_ints ();
  int n = mst_line ((mstate) gbl->malloc_state, buf, "malloc_stats");
  if (gbl->pthread_system_running)
    __pthread_enable_ints ();
  fwrite (buf, 1, n, stderr);
}
weak_alias (__malloc_stats, malloc_stats)

/*
   There is exactly one instance of this struct in this malloc.
   If you are adapting this malloc in a way that does NOT use a static
   malloc_state, you MUST explicitly zero-fill it before using. This
   malloc relies on the property that malloc_state is initialized to
   all zeroes (as is true of C statics).
*/

static struct malloc_state gbl_state;

/* UnixLib malloc initialisation.  */
void __ul_malloc_init (void)
{
  __ul_global.malloc_state = (void *) &gbl_state;
  malloc_init_state (__ul_global.malloc_state);
  mst_init ();	/* (P52) */
}
