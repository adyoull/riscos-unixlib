/* Anonymous memory mappings in UnixLib's own dynamic area.
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P54): from riscos-unixlib-web (W29, W34, W36, W37, W42, W47c;
   the web tree's file mappings, W33, and thread stacks, W30, stay
   there), with a cache of freed pages (see pmp_cache below).

   mmap (MAP_ANON, without MAP_SHARED), with
   munmap, mprotect, madvise, msync and mremap on such mappings, are
   served from a Physical Memory Pool dynamic area that this program owns,
   instead of ARMEABISupport's mmap areas:

   - the area belongs to this program alone and is removed when it exits
     (ARMEABISupport left an empty "mmap#0" area behind after every run);
   - pages are claimed when mapped and given their access at once, so no
     abort handler maps pages in on first touch;
   - protection is real: each page's access privilege is set with
     OS_DynamicArea 22.  PROT_NONE doesn't depend on there being an
     access privilege with no user access (RISC OS on Linux has none):
     the page is mapped out but stays claimed, so any access faults and
     mprotect back maps the same page, contents and all, in again.  A
     page never committed has no memory behind it.  Read-only takes the
     closest privilege that can't be written (it may be executable);
     writable memory can be executed as well (P198: see pmp_access).

   The PRM's rules (OS_DynamicArea 0, 21, 22, 23, 24; OS_Memory 18) are
   followed: the area is a PMP (flag bit 20; "requires specific pages",
   bit 8; not sparse); logical page N always holds PMP page N, so the
   pool's maximum physical size only grows as far as the highest page
   used; pages are claimed with "kernel picks" (-2) and released after
   they are unmapped.

   MAP_SHARED|MAP_ANON is here too (W34).  Not here (still
   ARMEABISupport's): file mappings and shared memory between tasks.

   *Set UnixLib$MMap armeabi before a program starts gives the old way, to
   compare.  A program may set its area's largest size with
   `int __unixlib_mmap_area_mb = <megabytes>;' (default 64; it was 96 in
   the web tree: each area holds its maximum of address space, and a
   browser's eight ran the machine out of it, 7 Dec).

   W34: when the area is full, or a mapping is bigger than it, another
   area is made ("<name> mmap 2", ...: up to PMP_AREAS, each the default
   size or the mapping's, whichever is bigger), instead of going to
   ARMEABISupport.  ARMEABISupport's areas can't be removed once made (its
   handler refuses), so each one a program caused stayed until a restart
   (Octane's zlib test asks for 128 MB at once).  All of ours go when the
   program exits, also after a fatal signal (__exit_status ->
   __dynamic_area_exit -> __munmap_all).  */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <swis.h>

#include <internal/os.h>
#include <internal/unix.h>
#include <internal/local.h>
#include <internal/mwc.h>
#include <pthread.h>

#ifndef OS_DynamicArea
#define OS_DynamicArea 0x66
#endif
#ifndef OS_Memory
#define OS_Memory 0x68
#endif
#ifndef OS_Module
#define OS_Module 0x1E
#endif
#ifndef OS_SynchroniseCodeAreas
#define OS_SynchroniseCodeAreas 0x6E
#endif

extern int __unixlib_mmap_area_mb __attribute__ ((weak));
/* (P60) A program's own cache limit, in MB (0 turns the cache off).  */
extern int __unixlib_mmap_cache_mb __attribute__ ((weak));
extern const char *const __dynamic_da_name __attribute__ ((weak));

#define PAGE 4096u
#define BATCH 128		/* page list entries per SWI */
#define DEFAULT_AREA_MB 64
#define DEFAULT_CACHE_MB 32
#define DEFAULT_AHEAD_KB 512	/* (P110) */

/* What each logical page of the area is.  */
enum
{
  PG_FREE = 0,			/* not part of any mapping */
  PG_RESERVED = 1,		/* part of a mapping, no page behind it */
  PG_MAPPED = 2,		/* part of a mapping, page mapped */
  PG_HIDDEN = 3,		/* PROT_NONE: page kept (contents too), not
				   mapped in, so any access faults */
  PG_CACHED = 4,		/* (P54) not part of any mapping, but its
				   page is kept, mapped read/write */
  /* 2026 (P77): */
  PG_STALE = 5,			/* part of a mapping: page kept, not mapped
				   in, contents not wanted (MAP_FIXED over
				   it): zeroed when committed */
  PG_BUSY = 6,			/* being given back with the lock let go of:
				   not free yet */
  PG_KEPT = 7			/* part of a mapping being made: page kept,
				   mapped read/write (it was cached, or
				   MAP_FIXED over a read/write page);
				   zeroed when committed */
};

/* (P54) Free for a new mapping.  */
#define PG_AVAIL(k) ((k) == PG_FREE || (k) == PG_CACHED)

#define PMP_AREAS 8

struct pmp
{
  int area;
  char *base;
  unsigned pages;		/* logical size in pages */
  unsigned phys_max;		/* the pool's maximum physical size */
  unsigned char *kind;		/* per page: PG_* */
  unsigned char *prot;		/* per page: the PROT_* given */
  unsigned hint;		/* (P54) no page below this is PG_AVAIL */
};

static int pmp_state;		/* 0 not tried, 1 in use, -1 not available */
static struct pmp pmps[PMP_AREAS];
static int pmp_count;
static unsigned pmp_default_pages;
static unsigned *pmp_handler;	/* the areas' handler, in the RMA */
static int pmp_ap[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
static char pmp_name[32];

/* 2026 (P54): the cache of freed pages.

   Every page munmap gave back cost two SWIs (OS_DynamicArea 22 and 21:
   map out, release), and every page mmap took cost two or three (21, 22,
   and 22 again for a protection other than read/write).  With malloc
   mapping blocks of 64 KB and over here (W42), a program that keeps
   making and freeing such blocks made thousands of them; a thread on
   another core waits for core 0 for each (Strada, stage 2: 11,747 calls
   and 1.1 s of waiting per Octane run, MWC 0.40's table, 7 Dec).

   So munmap of read/write pages keeps them (PG_CACHED: still claimed,
   still mapped) and mmap takes cached pages before fresh ones, zeroing
   them, with no SWI.  When more than the limit is cached, pages are
   given back, highest first, down to three quarters of it, in lists of
   up to BATCH pages a SWI.  *Set UnixLib$MMapCache <MB> before a
   program starts sets the limit (default 32 MB); 0 turns the cache
   off.  (P60) Or the program's __unixlib_mmap_cache_mb.  */
static unsigned pmp_cache_max;	/* pages */
static unsigned pmp_cached;	/* pages PG_CACHED now */
/* (P77) Pages PG_STALE now: kept by a PROT_NONE MAP_FIXED, within the
   cache's limit (beyond it they're given back, as before).  */
static unsigned pmp_stale;
/* (P110) Pages a fresh claim at the end of a range is filled up to, the
   extra pages going into the cache: see pmp_commit.  */
static unsigned pmp_ahead;

/* (P54) Counts, for UnixLib$MallocStats (stdlib/alloc.c).  */
static struct
{
  unsigned mmaps, munmaps, hits, pages_in, pages_out, swis;
  unsigned ahead;		/* (P110) pages claimed ahead */
} pst;

/* The access privilege for PROT_* bits (OS_Memory 18).  Privileged
   modes get the same access as user mode, so a SWI given a buffer in a
   mapping can use it as the program can, and no further.

   2026 (P198, GitHub issue 9, from David Sharp): writable memory can be
   executed too, as a program's slot and the dynamic areas its heap is in
   can.  malloc takes blocks of 64 KB and over from here when its heap is
   full (P54), so code a JIT put in a malloc block ran or not according to
   how full the heap was.  Worse, a jump to a page that can be written but
   not executed doesn't fault on RISC OS 5: it is tried again for ever and
   the program hangs (tests/riscos/exectest.c, on a Pi 4; a read-only page
   faults as it should).  So no such page is made where there is an access
   with both.
   POSIX lets an implementation allow more than PROT_* asks for, but not
   writing (nor anything with PROT_NONE).  One access for all writable
   pages also means that a cached page needs no SWI to become part of a
   read/write/execute mapping, or of a malloc block.  Without PROT_WRITE
   the access is as asked.  */
static int
pmp_access (int prot)
{
  prot &= PROT_READ | PROT_WRITE | PROT_EXEC;
  if (pmp_ap[prot] >= 0)
    return pmp_ap[prot];
  int asked = prot;
  if (prot & PROT_WRITE)
    prot |= PROT_READ | PROT_EXEC;
  for (;;)
    {
      unsigned want = 0;
      if (prot & PROT_EXEC)
	want |= 1 | 8;
      if (prot & PROT_WRITE)
	want |= 2 | 16;
      if (prot & PROT_READ)
	want |= 4 | 32;
      /* Writable or executable implies readable on ARM.  */
      if (want & (3 | 24))
	want |= 4 | 32;
      int ap;
      /* Exactly that; else nothing that may be written that shouldn't be
	 (other extra access allowed); else the user's access as asked.  */
      unsigned nowrite = (prot & PROT_WRITE) ? 0 : (2 | 16);
      if (!_swix (OS_Memory, _INR (0, 2) | _OUT (0), 18, want, 0x3F, &ap)
	  || !_swix (OS_Memory, _INR (0, 2) | _OUT (0), 18, want,
		     want | nowrite, &ap)
	  || !_swix (OS_Memory, _INR (0, 2) | _OUT (0), 18, want & 7,
		     want & 7, &ap))
	return pmp_ap[asked] = ap;
      /* (P198) No such access on this machine: as asked, then.  */
      if (prot == asked)
	return -1;
      prot = asked;
    }
}

/* The area's handler.  A PMP needs one (PRM, OS_DynamicArea 0); nothing
   asks it to grow or shrink, but if anything does it refuses shrinking
   (PreShrink and TestShrink: nothing may go) and allows the rest.  In
   the RMA, as the kernel may call it while another task is paged in.  */
static const unsigned pmp_handler_code[] = {
  0xE3500002,			/* CMP   r0, #2      PreShrink */
  0x03A02000,			/* MOVEQ r2, #0      nothing may go */
  0xE3500004,			/* CMP   r0, #4      TestShrink */
  0x03A03000,			/* MOVEQ r3, #0 */
  0xE1500000,			/* CMP   r0, r0      V clear */
  0xE1A0F00E			/* MOV   pc, lr */
};

/* Another area of at least PAGES pages, or NULL.  */
static struct pmp *
pmp_add (unsigned pages)
{
  if (pmp_count >= PMP_AREAS)
    return NULL;
  if (pages < pmp_default_pages)
    pages = pmp_default_pages;

  /* W37: bookkeeping, two bytes a page, from the RMA, not the heap.
     malloc comes here (sysmalloc -> mmap) when its heap is full; a
     calloc here then went back into malloc -> mmap -> pmp_add until the
     stack overflowed (WebKit 2.52's jsc at ~520 MB on ROL).  The guard
     stops any other way back in: that mmap fails with ENOMEM.  */
  static int adding;
  if (adding)
    return NULL;
  unsigned char *kind;
  if (_swix (OS_Module, _IN (0) | _IN (3) | _OUT (2), 6, pages * 2, &kind))
    return NULL;
  memset (kind, 0, pages * 2);
  adding = 1;

  char name[40];
  if (pmp_count)
    snprintf (name, sizeof (name), "%s %d", pmp_name, pmp_count + 1);
  else
    strcpy (name, pmp_name);

  /* Flags: bit 7 (not draggable), bit 8 (requires specific pages), bit
     20 (physical memory pool).  The area's own access bits (0-3) don't
     matter for a PMP: each page has its own.  */
  int area;
  void *base;
  int max;
  unsigned phys = 256;
  pst.swis++;
  if (_swix (OS_DynamicArea, _INR (0, 9) | _OUT (1) | _OUT (3) | _OUT (5),
	     0, -1, 0, -1, (1 << 7) | (1 << 8) | (1 << 20), pages * PAGE,
	     pmp_handler, 0, name, phys, &area, &base, &max))
    {
      _swix (OS_Module, _INR (0, 2), 7, 0, kind);
      adding = 0;
      return NULL;
    }
  if (!base || (unsigned) max < PAGE)
    {
      _swix (OS_DynamicArea, _INR (0, 1), 1, area);
      _swix (OS_Module, _INR (0, 2), 7, 0, kind);
      adding = 0;
      return NULL;
    }

  struct pmp *a = &pmps[pmp_count++];
  a->area = area;
  a->base = base;
  a->pages = (unsigned) max / PAGE;
  if (a->pages > pages)
    a->pages = pages;
  a->phys_max = phys;
  a->kind = kind;
  a->prot = kind + pages;
  a->hint = 0;
  adding = 0;
  return a;
}

static int
pmp_open (void)
{
  if (pmp_state)
    return pmp_state > 0;
  pmp_state = -1;

  const char *how = getenv ("UnixLib$MMap");
  if (how && !strcmp (how, "armeabi"))
    return 0;

  unsigned mb = (&__unixlib_mmap_area_mb && __unixlib_mmap_area_mb > 0)
		? (unsigned) __unixlib_mmap_area_mb : DEFAULT_AREA_MB;
  if (mb > 1024)
    mb = 1024;
  pmp_default_pages = mb * (1024 * 1024 / PAGE);

  /* (P54) The cache's limit.  (P60) A program may set its own with
     `int __unixlib_mmap_cache_mb = <megabytes>;' (Strada: Octane's large
     blocks overflowed 32 MB, 7 Dec); UnixLib$MMapCache still overrides
     it, for trying other sizes.  */
  const char *cache = getenv ("UnixLib$MMapCache");
  unsigned cmb = DEFAULT_CACHE_MB;
  if (&__unixlib_mmap_cache_mb && __unixlib_mmap_cache_mb >= 0)
    cmb = __unixlib_mmap_cache_mb < 4096
	  ? (unsigned) __unixlib_mmap_cache_mb : 4096;
  if (cache && *cache >= '0' && *cache <= '9')
    {
      cmb = 0;
      while (*cache >= '0' && *cache <= '9' && cmb < 4096)
	cmb = cmb * 10 + (*cache++ - '0');
    }
  pmp_cache_max = cmb * (1024 * 1024 / PAGE);

  /* (P110) UnixLib$MMapAhead <KB> (default 512; 0 turns it off; at most
     BATCH pages are claimed by one SWI however big).  */
  const char *ahead = getenv ("UnixLib$MMapAhead");
  unsigned akb = DEFAULT_AHEAD_KB;
  if (ahead && *ahead >= '0' && *ahead <= '9')
    {
      akb = 0;
      while (*ahead >= '0' && *ahead <= '9' && akb < 65536)
	akb = akb * 10 + (*ahead++ - '0');
    }
  pmp_ahead = akb / (PAGE / 1024);
  if (pmp_ahead > BATCH)
    pmp_ahead = BATCH;

  void *code;
  if (_swix (OS_Module, _IN (0) | _IN (3) | _OUT (2), 6,
	     sizeof (pmp_handler_code), &code))
    return 0;
  memcpy (code, pmp_handler_code, sizeof (pmp_handler_code));
  _swix (OS_SynchroniseCodeAreas, _INR (0, 2), 1, code,
	 (char *) code + sizeof (pmp_handler_code) - 4);
  pmp_handler = code;

  if (&__dynamic_da_name && __dynamic_da_name)
    {
      strncpy (pmp_name, __dynamic_da_name, 24);
      pmp_name[24] = '\0';
      char *heap = strstr (pmp_name, " Heap");
      if (heap)
	*heap = '\0';
      strcat (pmp_name, " mmap");
    }
  else
    strcpy (pmp_name, "UnixLib mmap");

  if (!pmp_add (pmp_default_pages))
    {
      _swix (OS_Module, _INR (0, 2), 7, 0, code);
      pmp_handler = NULL;
      return 0;
    }
  pmp_state = 1;
  return 1;
}

/* W42: for malloc (stdlib/alloc.c): 1 if anonymous mmap is served from
   this program's own area, so that large blocks can be mapped there and
   given back when freed.  */
int
__pmp_available (void)
{
  __pthread_disable_ints ();
  int ok = pmp_open ();
  __pthread_enable_ints ();
  return ok;
}

/* The area that holds [ADDR, ADDR+LEN), or NULL.  */
static struct pmp *
pmp_holds (const void *addr, size_t len)
{
  if (pmp_state <= 0)
    return NULL;
  const char *p = addr;
  for (int i = 0; i < pmp_count; i++)
    {
      struct pmp *a = &pmps[i];
      char *end = a->base + (size_t) a->pages * PAGE;
      if (p >= a->base && p < end && len <= (size_t) (end - p))
	return a;
    }
  return NULL;
}

int
__pmp_mmap_holds (const void *addr, size_t len)
{
  return pmp_holds (addr, len) != NULL;
}

/* Let page indices up to TOP (exclusive) be used.  */
static int
pmp_grow_phys (struct pmp *a, unsigned top)
{
  if (top <= a->phys_max)
    return 1;
  unsigned want = ((top + 255) & ~255u) - a->phys_max;
  unsigned got = 0;
  pst.swis++;
  _swix (OS_DynamicArea, _INR (0, 2) | _OUT (2), 23, a->area, want, &got);
  a->phys_max += got;
  return top <= a->phys_max;
}

/* Run a page list through OS_DynamicArea REASON (21 or 22).  */
/* The last error from the OS here, for tests and diagnostics.  */
char __pmp_mmap_error[96];

static int
pmp_list_done (struct pmp *a, int reason, unsigned (*list)[3], unsigned n,
	       unsigned *done);

static int
pmp_list (struct pmp *a, int reason, unsigned (*list)[3], unsigned n)
{
  unsigned done;
  return pmp_list_done (a, reason, list, n, &done);
}

/* (P110) The same, and *DONE: how many entries calls that succeeded
   dealt with.  */
static int
pmp_list_done (struct pmp *a, int reason, unsigned (*list)[3], unsigned n,
	       unsigned *done)
{
  *done = 0;
  int *at = (int *) list;
  int left = n;
  while (left > 0)
    {
      int *was = at;
      __atomic_fetch_add (&pst.swis, 1, __ATOMIC_RELAXED);	/* (P77) */
      _kernel_oserror *e = _swix (OS_DynamicArea, _INR (0, 3) | _OUTR (2, 3),
				  reason, a->area, at, left, &at, &left);
      if (e)
	{
	  snprintf (__pmp_mmap_error, sizeof (__pmp_mmap_error),
		    "OS_DynamicArea %d, page %d flags &%X: %s", reason, at[0],
		    at[2], e->errmess);
	  return 0;
	}
      *done = n - left;
      /* W47c: no progress on this call (not only the first) ends it; it
	 looped for ever before.  */
      if (left && at == was)
	return 0;
    }
  return 1;
}

/* 2026 (P77, from Multicore's review, 9 Dec, item 2): page-list SWIs
   (OS_DynamicArea 21 and 22) go to core 0 from a thread on another core,
   and wait for it: 250 us each in Strada's stage 2 on the Pi, 5.7 ms on
   RISC OS on Linux, 3,136 of them in an Octane run.  With the big lock
   held, every other thread that wanted it waited as long.  So when
   mmap, munmap, mprotect or mremap is the caller's only hold (on another
   core: not under malloc's lock, say), the lock is let go of around each
   batch of SWIs, and the zeroing.  On core 0, and under a deeper hold,
   nothing changes.

   Meanwhile the pages the SWIs are about belong to the call: they are
   part of the mapping being made or changed (RESERVED, KEPT, STALE,
   MAPPED, HIDDEN), or, being given back, BUSY; none is free (PG_AVAIL)
   until the SWIs are done and the lock is held again, so no other mmap
   can take one.  Everything else (the kind of other pages, the cache's
   count, the hint, the pool's size, new areas) is changed only with the
   lock held.  */
static inline int
pmp_let_go (void)
{
  return __ul_bkl_let_go_for_swi ();
}

static inline void
pmp_take_back (int let_go)
{
  __ul_bkl_take_back (let_go);
}

/* (P54) Pages from INDEX on may be free again.  */
static inline void
pmp_hint (struct pmp *a, unsigned index)
{
  if (index < a->hint)
    a->hint = index;
}

/* 2026 (P78, from Multicore's review of P77, 9 Dec): every page a batch
   of SWIs is about is BUSY while the lock is let go of, whatever it will
   be after, and is given its new kind by the thread that made the SWIs,
   before it takes the lock back (a release store: no lock needed, the
   page is that thread's).  A call that meets a BUSY page in its range
   waits, with the lock held, until it isn't (pmp_settle): the other
   thread doesn't need the lock to finish.  P77 left a page RESERVED (or
   MAPPED, STALE, HIDDEN) during its SWIs, so a second thread's mprotect
   or MAP_FIXED on the same page could act on it at the same time: two
   claims of one page, or a page claimed that still had one.

   So a call is done a batch at a time: another thread may act on pages
   of the same range between this one's batches (each page's change is
   whole, as if one call came before the other), and after each batch
   with the lock let go of, the rest of the range is settled again.  A
   call made of steps over the whole range (MAP_FIXED: what was there
   goes, then the commit) settles it between them.  */
static inline void
pmp_set (struct pmp *a, unsigned pg, int kind)
{
  __atomic_store_n (&a->kind[pg], (unsigned char) kind, __ATOMIC_RELEASE);
}

/* Wait until no page of FIRST..FIRST+N-1 is BUSY.  With the lock held.
   2026 (P195, from Multicore): only a thread on another core leaves a page
   BUSY with the lock let go of.  Once the program's exit has ended those
   threads (MWC_TaskExit), nobody will finish such a page: this waited for
   it for ever, and the exit held the machine.  Whether the page has memory
   isn't known, so it's taken as MAPPED: it is then mapped out and given
   back, which does nothing to a page that isn't there.  */
static void
pmp_settle (struct pmp *a, unsigned first, unsigned n)
{
  for (unsigned k = 0; k < n; k++)
    while (__atomic_load_n (&a->kind[first + k], __ATOMIC_ACQUIRE)
	   == PG_BUSY)
      {
	if (!__ul_mwc_on || pmp_state < 0)
	  pmp_set (a, first + k, PG_MAPPED);
	else
	  __ul_mwc_pause ();
      }
}

/* Take the lock back after a batch, and settle the rest of the range
   (FIRST..FIRST+N-1) if it was let go of.  */
static inline void
pmp_back (int out, struct pmp *a, unsigned first, unsigned n)
{
  pmp_take_back (out);
  if (out)
    pmp_settle (a, first, n);
}

/* Give pages FIRST..FIRST+N-1 memory, mapped with PROT, zeroed.  Pages
   already mapped keep their contents and take PROT.  (P54) Cached pages
   are zeroed and used as they are (given PROT if it isn't read/write).
   (P77) So are KEPT pages; STALE ones are mapped in and zeroed.  The
   SWIs and the zeroing are made with the lock let go of (if it may be),
   the pages BUSY meanwhile (P78).  The range is settled.
   (P152) Without ZERO, pages new to the range aren't zeroed: for malloc,
   whose memory needn't be (calloc zeroes its own).  */
static int
pmp_commit (struct pmp *a, unsigned first, unsigned n, int prot, int zero)
{
  if (!pmp_grow_phys (a, first + n))
    return 0;
  int ap_fill = pmp_access (prot | PROT_READ | PROT_WRITE);
  int ap = pmp_access (prot);
  /* (P112) The access cached (and kept) pages have: a read/write
     mapping's, whatever the mapping that left them had (only read/write
     pages are cached, P54), and whatever ap_fill is.  (P198) Since then
     that is execute access too, the same as ap_fill.  */
  int ap_rw = pmp_access (PROT_READ | PROT_WRITE);
  if (ap_fill < 0 || ap < 0 || ap_rw < 0)
    {
      snprintf (__pmp_mmap_error, sizeof (__pmp_mmap_error),
		"no access privilege for prot %d", ap < 0 ? prot
		: prot | PROT_READ | PROT_WRITE);
      return 0;
    }

  unsigned list[BATCH][3];
  unsigned i = 0;
  while (i < n)
    {
      /* A run of pages with nothing behind them: claim, map, zero.  */
      unsigned run = 0;
      while (i + run < n && run < BATCH
	     && (a->kind[first + i + run] == PG_RESERVED
		 || a->kind[first + i + run] == PG_FREE))
	run++;
      if (run)
	{
	  /* (P110, from Strada's MallocStats, 11 Dec: nearly every
	     OS_DynamicArea call in stage 2 was this pair, about two SWIs
	     for each mmap of fresh pages)  When the run ends the range,
	     free pages just after it are claimed and mapped by the same
	     two SWIs, up to pmp_ahead pages in all, and go into the cache
	     (read/write, not zeroed: a commit zeroes cached pages), so the
	     next mmaps take them with no SWI.  Only within the cache's
	     limit, and only if they fit the physical limit already or it
	     can grow; if the claim fails with them, it is made again
	     without them.  They are BUSY meanwhile, like the run.  */
	  unsigned extra = 0;
	  if (i + run == n && pmp_cache_max && run < pmp_ahead)
	    {
	      unsigned end = first + n;
	      while (run + extra < pmp_ahead && end + extra < a->pages
		     && a->kind[end + extra] == PG_FREE
		     && pmp_cached + pmp_stale + extra < pmp_cache_max)
		extra++;
	      if (extra && !pmp_grow_phys (a, end + extra))
		extra = 0;
	    }
	again:
	  for (unsigned k = 0; k < run + extra; k++)
	    {
	      pmp_set (a, first + i + k, PG_BUSY);
	      list[k][0] = first + i + k;
	      list[k][1] = (unsigned) -2;
	      list[k][2] = 0;
	    }
	  int out = pmp_let_go ();
	  unsigned done;
	  int claimed = pmp_list_done (a, 21, list, run + extra, &done);
	  int ok = claimed;
	  if (!claimed && extra)
	    {
	      /* Perhaps too few pages for the extra ones: those claimed are
		 given back, and the run is claimed alone.  */
	      if (done)
		{
		  for (unsigned k = 0; k < done; k++)
		    {
		      list[k][0] = first + i + k;
		      list[k][1] = (unsigned) -1;
		      list[k][2] = 0;
		    }
		  pmp_list (a, 21, list, done);
		}
	      pmp_back (out, a, first + i + run, n - i - run);
	      for (unsigned k = run; k < run + extra; k++)
		pmp_set (a, first + i + k, PG_FREE);
	      extra = 0;
	      goto again;
	    }
	  if (ok)
	    {
	      /* (P112) The pages taken ahead are cached, so a read/write
		 mapping's access, whatever the run's is.  */
	      for (unsigned k = 0; k < run + extra; k++)
		{
		  list[k][0] = first + i + k;
		  list[k][1] = first + i + k;
		  list[k][2] = k < run ? ap_fill : ap_rw;
		}
	      if (!pmp_list (a, 22, list, run + extra))
		{
		  /* (P54) Claimed but not mapped: give them back (the
		     caller's release only gives back pages it knows are
		     mapped).  */
		  for (unsigned k = 0; k < run + extra; k++)
		    list[k][1] = (unsigned) -1, list[k][2] = 0;
		  pmp_list (a, 21, list, run + extra);
		  ok = claimed = 0;
		}
	      else
		{
		  if (zero)
		    memset (a->base + (size_t) (first + i) * PAGE, 0,
			    run * PAGE);
		  if (ap != ap_fill)
		    {
		      for (unsigned k = 0; k < run; k++)
			list[k][2] = ap;
		      ok = pmp_list (a, 22, list, run);
		    }
		}
	    }
	  for (unsigned k = 0; k < run; k++)
	    {
	      a->prot[first + i + k] = claimed ? prot : PROT_NONE;
	      pmp_set (a, first + i + k, claimed ? PG_MAPPED : PG_RESERVED);
	    }
	  for (unsigned k = run; k < run + extra; k++)
	    {
	      a->prot[first + i + k] = PROT_NONE;
	      pmp_set (a, first + i + k, claimed ? PG_CACHED : PG_FREE);
	    }
	  pmp_back (out, a, first + i + run, n - i - run);
	  if (claimed)
	    {
	      pst.pages_in += run + extra;
	      pmp_cached += extra;
	      pst.ahead += extra;
	    }
	  if (!ok)
	    return 0;
	  i += run;
	  continue;
	}
      /* (P54) A run of cached pages: read/write already; zeroed.  (P77)
	 Kept pages too (taken out of the cache already).  */
      while (i + run < n && run < BATCH
	     && (a->kind[first + i + run] == PG_CACHED
		 || a->kind[first + i + run] == PG_KEPT))
	run++;
      if (run)
	{
	  for (unsigned k = 0; k < run; k++)
	    {
	      if (a->kind[first + i + k] == PG_CACHED)
		pmp_cached--;
	      pmp_set (a, first + i + k, PG_BUSY);
	      list[k][0] = first + i + k;
	      list[k][1] = first + i + k;
	      list[k][2] = ap;
	    }
	  int out = pmp_let_go ();
	  if (zero)
	    memset (a->base + (size_t) (first + i) * PAGE, 0, run * PAGE);
	  /* (P112, from Strada, 11 Dec: a prefetch abort in JIT code)  The
	     test was ap == ap_fill, which holds for PROT_READ|PROT_WRITE|
	     PROT_EXEC too: cached pages kept read/write, not executable (as
	     read/write pages were, before P198).
	     Rarely met before P110, which made cached pages common where
	     JSC maps its executable memory.  */
	  int ok = ap == ap_rw || pmp_list (a, 22, list, run);
	  for (unsigned k = 0; k < run; k++)
	    {
	      a->prot[first + i + k] = prot;
	      pmp_set (a, first + i + k, PG_MAPPED);
	    }
	  pmp_back (out, a, first + i + run, n - i - run);
	  if (!ok)
	    return 0;
	  i += run;
	  continue;
	}
      /* (P77) A run of stale pages (kept, not mapped in): mapped in,
	 zeroed, given PROT.  */
      while (i + run < n && run < BATCH
	     && a->kind[first + i + run] == PG_STALE)
	run++;
      if (run)
	{
	  for (unsigned k = 0; k < run; k++)
	    {
	      pmp_set (a, first + i + k, PG_BUSY);
	      list[k][0] = first + i + k;
	      list[k][1] = first + i + k;
	      list[k][2] = ap_fill;
	    }
	  int out = pmp_let_go ();
	  int in = pmp_list (a, 22, list, run);
	  int ok = in;
	  if (in)
	    {
	      if (zero)
		memset (a->base + (size_t) (first + i) * PAGE, 0, run * PAGE);
	      if (ap != ap_fill)
		{
		  for (unsigned k = 0; k < run; k++)
		    list[k][2] = ap;
		  ok = pmp_list (a, 22, list, run);
		}
	    }
	  for (unsigned k = 0; k < run; k++)
	    {
	      a->prot[first + i + k] = in ? prot : PROT_NONE;
	      pmp_set (a, first + i + k, in ? PG_MAPPED : PG_STALE);
	    }
	  pmp_back (out, a, first + i + run, n - i - run);
	  if (in)
	    pmp_stale -= run;
	  if (!ok)
	    return 0;
	  i += run;
	  continue;
	}
      /* A run of pages with memory (mapped, or hidden by PROT_NONE): mapped
	 in with the new access, contents kept.  */
      while (i + run < n && run < BATCH
	     && (a->kind[first + i + run] == PG_MAPPED
		 || a->kind[first + i + run] == PG_HIDDEN))
	run++;
      /* (P77) None of these: shouldn't happen in a settled range; fail
	 rather than loop.  */
      if (!run)
	return 0;
      /* (P75, from Multicore's review, 9 Dec) Only the pages whose
	 access changes: a page mapped already with PROT goes without a
	 SWI (WebKit's JavaScriptCore commits ranges that are partly
	 committed already).  */
      unsigned m = 0, pages[BATCH];
      for (unsigned k = 0; k < run; k++)
	{
	  unsigned pg = first + i + k;
	  if (a->kind[pg] == PG_MAPPED && a->prot[pg] == prot)
	    continue;
	  list[m][0] = pg;
	  list[m][1] = pg;
	  list[m][2] = ap;
	  pages[m++] = pg;
	  pmp_set (a, pg, PG_BUSY);
	}
      if (m)
	{
	  int out = pmp_let_go ();
	  int ok = pmp_list (a, 22, list, m);
	  for (unsigned k = 0; k < m; k++)
	    {
	      a->prot[pages[k]] = prot;
	      pmp_set (a, pages[k], PG_MAPPED);
	    }
	  pmp_back (out, a, first + i + run, n - i - run);
	  if (!ok)
	    return 0;
	}
      i += run;
    }
  return 1;
}

/* Take the memory from pages FIRST..FIRST+N-1; they become KIND
   (PG_RESERVED or PG_FREE).  (P54) Cached pages too.  (P77) The SWIs
   are made with the lock let go of (if it may be); (P78) the pages with
   memory are BUSY meanwhile, and the range is settled.  */
static void
pmp_release (struct pmp *a, unsigned first, unsigned n, int kind)
{
  unsigned unmap[BATCH][3], give[BATCH][3];
  unsigned i = 0;
  pmp_settle (a, first, n);
  while (i < n)
    {
      unsigned nu = 0, ng = 0;
      while (i < n && ng < BATCH)
	{
	  unsigned pg = first + i++;
	  int was = a->kind[pg];
	  if (was == PG_MAPPED || was == PG_CACHED || was == PG_KEPT)
	    {
	      unmap[nu][0] = pg;
	      unmap[nu][1] = (unsigned) -1;
	      unmap[nu][2] = 0;
	      nu++;
	    }
	  int has_page = was == PG_MAPPED || was == PG_HIDDEN
			 || was == PG_CACHED || was == PG_KEPT
			 || was == PG_STALE;
	  if (was == PG_CACHED)
	    pmp_cached--;
	  else if (was == PG_STALE)
	    pmp_stale--;
	  a->prot[pg] = PROT_NONE;
	  if (has_page)
	    {
	      give[ng][0] = pg;
	      give[ng][1] = (unsigned) -1;
	      give[ng][2] = 0;
	      ng++;
	      pmp_set (a, pg, PG_BUSY);
	    }
	  else
	    pmp_set (a, pg, kind);
	}
      /* Unmap (22, page -1), then give the pages back (21, page -1).
	 The list entries' page numbers are read back after the SWIs, so
	 they're kept apart.  */
      if (ng)
	{
	  unsigned pages[BATCH];
	  for (unsigned k = 0; k < ng; k++)
	    pages[k] = give[k][0];
	  int out = pmp_let_go ();
	  if (nu)
	    pmp_list (a, 22, unmap, nu);
	  pmp_list (a, 21, give, ng);
	  for (unsigned k = 0; k < ng; k++)
	    pmp_set (a, pages[k], kind);
	  pmp_back (out, a, first + i, n - i);
	}
      pst.pages_out += ng;
    }
  if (kind == PG_FREE)
    pmp_hint (a, first);
}

/* (P77) Only the KEPT pages of FIRST..FIRST+N-1 given back (they become
   RESERVED): a PROT_NONE mapping has no memory behind it.  */
static void
pmp_release_kept (struct pmp *a, unsigned first, unsigned n)
{
  unsigned i = 0;
  while (i < n)
    {
      if (a->kind[first + i] != PG_KEPT)
	{
	  i++;
	  continue;
	}
      unsigned run = 0;
      while (i + run < n && a->kind[first + i + run] == PG_KEPT)
	run++;
      pmp_release (a, first + i, run, PG_RESERVED);
      i += run;
      pmp_settle (a, first + i, n - i);	/* (P78) */
    }
}

/* (P77) Pages FIRST..FIRST+N-1 are about to be part of a new mapping:
   cached pages are taken out of the cache (KEPT: the count of cached
   pages falls now, not at the commit) and free ones become RESERVED, so
   no other mmap takes them while the lock is let go of.  How many are
   KEPT.  The range must be settled (no SWIs here).  */
static unsigned
pmp_claim_range (struct pmp *a, unsigned first, unsigned n)
{
  unsigned kept = 0;
  for (unsigned k = 0; k < n; k++)
    {
      unsigned char *kd = &a->kind[first + k];
      if (*kd == PG_FREE)
	*kd = PG_RESERVED;
      else if (*kd == PG_CACHED)
	{
	  *kd = PG_KEPT;
	  pmp_cached--;
	  kept++;
	}
      else if (*kd == PG_KEPT)
	kept++;
    }
  return kept;
}

/* (P77) MAP_FIXED over pages FIRST..FIRST+N-1 of a mapping, for a new
   one with PROT: what was there goes, but pages with memory keep it
   (they were given back and claimed again: four SWIs a batch).  A
   read/write page becomes KEPT (no SWI; the commit zeroes it), unless
   the new mapping is PROT_NONE; any other mapped page is mapped out
   (one SWI a batch) and, like a hidden one, becomes STALE (the commit
   maps it in and zeroes it).  So a decommit made as a PROT_NONE
   MAP_FIXED over committed pages, and the commit after it, cost one
   SWI a batch each instead of two, and a read/write MAP_FIXED over
   read/write pages none.  The range must be settled; the caller settles
   it again afterwards.  */
static void
pmp_refix (struct pmp *a, unsigned first, unsigned n, int prot)
{
  /* A PROT_NONE one is a decommit: its pages are kept only while they
     and the cache fit the cache's limit; past it (or with the cache
     off) they go back to RISC OS, as before.  */
  if (prot == PROT_NONE)
    {
      unsigned with = 0;
      for (unsigned k = 0; k < n; k++)
	{
	  int was = a->kind[first + k];
	  with += was == PG_MAPPED || was == PG_KEPT || was == PG_HIDDEN;
	}
      if (with && pmp_cached + pmp_stale + with > pmp_cache_max)
	{
	  pmp_release (a, first, n, PG_RESERVED);
	  return;
	}
    }
  unsigned list[BATCH][3];
  unsigned m = 0;
  for (unsigned k = 0; k < n; k++)
    {
      unsigned pg = first + k;
      int was = a->kind[pg];
      if (was == PG_MAPPED && prot != PROT_NONE
	  && a->prot[pg] == (PROT_READ | PROT_WRITE))
	{
	  a->kind[pg] = PG_KEPT;
	  a->prot[pg] = PROT_NONE;
	}
      else if (was == PG_KEPT && prot != PROT_NONE)
	;			/* read/write already: stays */
      else if (was == PG_MAPPED || was == PG_KEPT)
	{
	  list[m][0] = pg;
	  list[m][1] = (unsigned) -1;
	  list[m][2] = 0;
	  a->prot[pg] = PROT_NONE;
	  pmp_set (a, pg, PG_BUSY);
	  pmp_stale++;
	  m++;
	}
      else if (was == PG_HIDDEN)
	{
	  a->kind[pg] = PG_STALE;
	  a->prot[pg] = PROT_NONE;
	  pmp_stale++;
	}
      if (m == BATCH || (m && k == n - 1))
	{
	  unsigned pages[BATCH];
	  for (unsigned j = 0; j < m; j++)
	    pages[j] = list[j][0];
	  int out = pmp_let_go ();
	  pmp_list (a, 22, list, m);
	  for (unsigned j = 0; j < m; j++)
	    pmp_set (a, pages[j], PG_STALE);
	  pmp_back (out, a, pg + 1, n - k - 1);
	  m = 0;
	}
    }
}

/* (P54) Cached pages beyond the limit go back to RISC OS, the highest
   first, down to three quarters of it.

   2026 (P129, from 0 A.D. on the ARMX6, M8: a memset into a page of a
   new mapping faulted)  At most BATCH pages a pmp_release.  The pages
   trimmed aren't the caller's: they were cached when this scan saw them.
   A release of more than BATCH pages lets the lock go between batches
   (P77, on another core), and meanwhile another thread's mmap could take
   the cached pages of a later batch (KEPT, then MAPPED, zeroed and in
   use); that batch then read them as the new mapping's and gave them
   back, so the new mapping had pages with nothing behind them.  One
   batch is read and made BUSY with the lock held, and the scan goes on
   from what the pages are when the lock is back.  */
static void
pmp_trim (void)
{
  if (pmp_cached <= pmp_cache_max)
    return;
  unsigned target = pmp_cache_max - pmp_cache_max / 4;
  for (int i = pmp_count - 1; i >= 0 && pmp_cached > target; i--)
    {
      struct pmp *a = &pmps[i];
      unsigned p = a->pages;
      while (p > 0 && pmp_cached > target)
	{
	  if (a->kind[p - 1] != PG_CACHED)
	    {
	      p--;
	      continue;
	    }
	  unsigned end = p;
	  while (p > 0 && a->kind[p - 1] == PG_CACHED
		 && end - (p - 1) <= pmp_cached - target
		 && end - (p - 1) <= BATCH)
	    p--;
	  pmp_release (a, p, end - p, PG_FREE);
	}
    }
}

/* (P54) munmap of pages FIRST..FIRST+N-1: read/write pages are cached
   (if the cache is on), the rest given back.  */
static void
pmp_uncommit (struct pmp *a, unsigned first, unsigned n)
{
  unsigned i = 0;
  pmp_settle (a, first, n);	/* (P78) */
  while (i < n)
    {
      unsigned run = 0;
      while (i + run < n && pmp_cache_max
	     && a->kind[first + i + run] == PG_MAPPED
	     && a->prot[first + i + run] == (PROT_READ | PROT_WRITE))
	run++;
      if (run)
	{
	  for (unsigned k = 0; k < run; k++)
	    {
	      a->kind[first + i + k] = PG_CACHED;
	      a->prot[first + i + k] = PROT_NONE;
	    }
	  pmp_cached += run;
	  pmp_hint (a, first + i);
	  i += run;
	  continue;
	}
      while (i + run < n
	     && !(pmp_cache_max && a->kind[first + i + run] == PG_MAPPED
		  && a->prot[first + i + run] == (PROT_READ | PROT_WRITE)))
	run++;
      pmp_release (a, first + i, run, PG_FREE);
      i += run;
      pmp_settle (a, first + i, n - i);	/* (P78) */
    }
  pmp_trim ();
}

/* A free run of N pages, or -1.  (P54) Cached pages count as free; the
   search starts at the area's hint.  */
static int
pmp_find (struct pmp *a, unsigned n)
{
  while (a->hint < a->pages && !PG_AVAIL (a->kind[a->hint]))
    a->hint++;
  unsigned run = 0;
  for (unsigned p = a->hint; p < a->pages; p++)
    {
      run = PG_AVAIL (a->kind[p]) ? run + 1 : 0;
      if (run == n)
	return (int) (p + 1 - n);
    }
  return -1;
}

/* mmap for an anonymous private mapping, or (void *) -2 if it isn't
   ours to do (UnixLib then uses ARMEABISupport as before).  */
static void *pmp_mmap_z (void *addr, size_t len, int prot, int flags,
			 int zero);

void *
__pmp_mmap (void *addr, size_t len, int prot, int flags)
{
  return pmp_mmap_z (addr, len, prot, flags, 1);
}

/* 2026 (P152): for malloc (stdlib/alloc.c): anonymous read/write memory
   whose new pages aren't zeroed.  A malloc of 64 KB or more comes from
   here; every page was zeroed (cached ones too, from blocks this program
   freed), under malloc's lock, and calloc then zeroed it all again:
   about 4 ms a megabyte on the ARMX6.  Results as __pmp_mmap.  */
void *
__pmp_mmap_nozero (size_t len)
{
  return pmp_mmap_z (NULL, len, PROT_READ | PROT_WRITE,
		     MAP_ANON | MAP_PRIVATE, 0);
}

static void *
pmp_mmap_z (void *addr, size_t len, int prot, int flags, int zero)
{
  /* W34: MAP_SHARED|MAP_ANON too.  Nothing else can reach an anonymous
     mapping (there is no descriptor to open it by, and RISC OS has no
     fork that would share it), so it is the same as a private one here;
     in ARMEABISupport it left a "mmap#N" area behind for good.  */
  if (!(flags & MAP_ANON) || !len)
    return (void *) -2;
  flags &= ~MAP_SHARED;
  /* 2026 (P116, from OpenJDK, 11 Dec): no mapping of 2 GB or more.  A
     32-bit HotSpot with no RLIMIT_AS probes 3800 MB, then halves (2 GB
     and up each tried, each a new area of that size, up to PMP_AREAS);
     after such a run no later program on the Pi could reserve 64 MB
     until a reboot.  Half the address space can't be given anyway, and
     (len + PAGE - 1) would wrap near 4 GB.  ENOMEM at once, before any
     area is made (nor is it left to ARMEABISupport).  */
  if (len >= 0x80000000u)
    return (void *) __set_errno (ENOMEM);
  struct pmp *a = NULL;
  if ((flags & MAP_FIXED) && !(a = pmp_holds (addr, len)))
    return (void *) -2;
  if (!(flags & MAP_FIXED) && !pmp_open ())
    return (void *) -2;

  unsigned n = (len + PAGE - 1) / PAGE;
  void *result = (void *) -1;
  __pthread_disable_ints ();
  int first = -1;
  if (flags & MAP_FIXED)
    {
      if ((size_t) addr & (PAGE - 1))
	{
	  __pthread_enable_ints ();
	  return (void *) __set_errno (EINVAL);
	}
      first = ((char *) addr - a->base) / PAGE;
      /* A new mapping replaces what was there: old contents go.  (P77)
	 Pages with memory keep it (they were given back and claimed
	 again).  Free and cached pages in the range are taken first, so
	 that none is free while the lock is let go of.  */
      pmp_settle (a, first, n);	/* (P78) */
      pmp_claim_range (a, first, n);
      pmp_refix (a, first, n, prot);
      pmp_settle (a, first, n);
    }
  else
    {
      for (int i = 0; i < pmp_count && first < 0; i++)
	{
	  a = &pmps[i];
	  first = pmp_find (a, n);
	}
      /* W34: full, or bigger than an area: another area.  */
      if (first < 0 && (a = pmp_add (n + 256)) != NULL)
	first = pmp_find (a, n);
    }
  if (first >= 0)
    {
      /* (P77) Out of the cache now (KEPT), so no other mmap takes them
	 while the lock is let go of for the commit's SWIs.  */
      unsigned kept = pmp_claim_range (a, first, n);
      pst.mmaps++;
      if (kept == n && prot != PROT_NONE)
	pst.hits++;
      /* PROT_NONE: address space only, no memory behind it (P54: cached
	 pages there go back; (P77) only those: a MAP_FIXED's STALE pages
	 stay, mapped out).  */
      if (prot == PROT_NONE && kept)
	pmp_release_kept (a, first, n);
      if (prot == PROT_NONE || pmp_commit (a, first, n, prot, zero))
	result = a->base + (size_t) first * PAGE;
      else
	{
	  pmp_release (a, first, n, PG_FREE);
	  errno = ENOMEM;
	}
    }
  else
    errno = ENOMEM;
  __pthread_enable_ints ();
  return result;
}

/* munmap, mprotect, madvise, msync, mremap on our mappings: 1 if handled
   (*RESULT set), 0 if not ours.  */
int
__pmp_munmap (void *addr, size_t len, int *result)
{
  struct pmp *a = pmp_holds (addr, len);
  if (!a)
    return 0;
  if ((size_t) addr & (PAGE - 1))
    {
      *result = __set_errno (EINVAL);
      return 1;
    }
  unsigned first = ((char *) addr - a->base) / PAGE;
  __pthread_disable_ints ();
  pst.munmaps++;
  pmp_uncommit (a, first, (len + PAGE - 1) / PAGE);	/* (P54) */
  __pthread_enable_ints ();
  *result = 0;
  return 1;
}

int
__pmp_mprotect (void *addr, size_t len, int prot, int *result)
{
  struct pmp *a = pmp_holds (addr, len);
  if (!a)
    return 0;
  unsigned first = ((char *) addr - a->base) / PAGE;
  unsigned n = (len + PAGE - 1) / PAGE;
  __pthread_disable_ints ();
  pmp_settle (a, first, n);	/* (P78) */
  for (unsigned k = 0; k < n; k++)
    if (PG_AVAIL (a->kind[first + k]))
      {
	__pthread_enable_ints ();
	*result = __set_errno (ENOMEM);
	return 1;
      }
  /* A page with nothing behind it gets memory (zeroed) when it is made
     accessible; one made PROT_NONE keeps its page and its contents.  */
  int ok = 1;
  if (prot == PROT_NONE)
    {
      /* Mapped out, page kept (see the top of this file).  */
      unsigned list[BATCH][3], pages[BATCH];
      unsigned run = 0;
      for (unsigned k = 0; k < n && ok; k++)
	{
	  if (a->kind[first + k] == PG_MAPPED)
	    {
	      list[run][0] = first + k;
	      list[run][1] = (unsigned) -1;
	      list[run][2] = 0;
	      pages[run++] = first + k;
	      a->prot[first + k] = PROT_NONE;
	      pmp_set (a, first + k, PG_BUSY);	/* (P78) */
	    }
	  if (run == BATCH || (run && k == n - 1))
	    {
	      int out = pmp_let_go ();	/* (P77) */
	      ok = pmp_list (a, 22, list, run);
	      for (unsigned j = 0; j < run; j++)
		pmp_set (a, pages[j], PG_HIDDEN);
	      pmp_back (out, a, first + k + 1, n - k - 1);
	      run = 0;
	    }
	}
    }
  else
    ok = pmp_commit (a, first, n, prot, 1);
  __pthread_enable_ints ();
  *result = ok ? 0 : __set_errno (ENOMEM);
  return 1;
}

int
__pmp_madvise (void *addr, size_t len, int advice, int *result)
{
  if (!pmp_holds (addr, len))
    return 0;
  /* MADV_DONTNEED and the like: the pages are kept (and so are their
     contents).  Linux would hand back zeroed pages on the next touch,
     which needs pages mapped in on demand; nothing in the programs this
     library is for depends on the zeros.  */
  (void) advice;
  *result = 0;
  return 1;
}

int
__pmp_msync (void *addr, size_t len, int *result)
{
  if (!pmp_holds (addr, len))
    return 0;
  *result = 0;			/* nothing to write back */
  return 1;
}

int
__pmp_mremap (void *addr, size_t old_len, size_t new_len, int may_move,
	      void **result)
{
  struct pmp *a = pmp_holds (addr, old_len);
  if (!a)
    return 0;
  if ((size_t) addr & (PAGE - 1) || !new_len)
    {
      *result = (void *) __set_errno (EINVAL);
      return 1;
    }
  unsigned first = ((char *) addr - a->base) / PAGE;
  unsigned old_n = (old_len + PAGE - 1) / PAGE;
  unsigned new_n = (new_len + PAGE - 1) / PAGE;
  int prot = a->prot[first];
  __pthread_disable_ints ();
  pmp_settle (a, first, old_n);	/* (P78) */
  if (new_n <= old_n)
    {
      pmp_uncommit (a, first + new_n, old_n - new_n);	/* (P54) */
      *result = addr;
      __pthread_enable_ints ();
      return 1;
    }
  /* Grow in place if the pages after it are free.  */
  unsigned k = old_n;
  while (k < new_n && first + k < a->pages && PG_AVAIL (a->kind[first + k]))
    k++;
  if (k == new_n)
    {
      /* (P54) cached pages: kept for the commit, or given back.  (P77)
	 Out of the cache now, as for mmap.  */
      if (pmp_claim_range (a, first + old_n, new_n - old_n)
	  && prot == PROT_NONE)
	pmp_release_kept (a, first + old_n, new_n - old_n);
      if (prot == PROT_NONE
	  || pmp_commit (a, first + old_n, new_n - old_n, prot, 1))
	*result = addr;
      else
	{
	  pmp_release (a, first + old_n, new_n - old_n, PG_FREE);
	  *result = (void *) __set_errno (ENOMEM);
	}
      __pthread_enable_ints ();
      return 1;
    }
  __pthread_enable_ints ();
  if (!may_move)
    {
      *result = (void *) __set_errno (ENOMEM);
      return 1;
    }
  /* (P152) Not zeroed: the old pages are copied over the start, and only
     the rest is zeroed (it was all zeroed, then mostly copied over).  */
  void *moved = pmp_mmap_z (NULL, new_len, prot | PROT_READ | PROT_WRITE,
			    MAP_ANON | MAP_PRIVATE, 0);
  if (moved == (void *) -1 || moved == (void *) -2)
    {
      *result = (void *) __set_errno (ENOMEM);
      return 1;
    }
  memcpy (moved, addr, old_n * PAGE);
  memset ((char *) moved + (size_t) old_n * PAGE, 0,
	  (size_t) (new_n - old_n) * PAGE);
  int dummy;
  if (!(prot & PROT_WRITE))
    __pmp_mprotect (moved, new_len, prot, &dummy);
  __pmp_munmap (addr, old_len, &dummy);
  *result = moved;
  return 1;
}

/* (P54) For UnixLib$MallocStats: OUT [0] mmaps, [1] munmaps, [2] mmaps
   served wholly from the cache, [3] pages taken from RISC OS, [4] pages
   given back, [5] SWIs, [6] pages cached now, [7] areas.  0 if the own
   area isn't in use.  */
int
__pmp_stats (unsigned int *out)
{
  if (pmp_state <= 0)
    return 0;
  out[0] = pst.mmaps;
  out[1] = pst.munmaps;
  out[2] = pst.hits;
  out[3] = pst.pages_in;
  out[4] = pst.pages_out;
  out[5] = pst.swis;
  out[6] = pmp_cached;
  out[7] = pmp_count;
  return 1;
}

/* 2026 (P130): for a fatal fault's report (signal/post.c): if ADDR is in
   one of UnixLib's mmap areas, which, and what its page is.  0 if not
   ours.  Reads only (no lock: the program is ending).  */
int
__pmp_describe (const void *addr, char *buf, size_t len)
{
  static const char *const kinds[] =
    { "free (not mapped)", "reserved (no memory behind it)", "mapped",
      "PROT_NONE (hidden)", "cached (freed, still mapped)",
      "stale (not mapped in)", "busy (being given back)",
      "kept (being mapped)" };
  struct pmp *a = pmp_holds (addr, 1);
  if (!a)
    return 0;
  unsigned pg = ((const char *) addr - a->base) / PAGE;
  unsigned k = a->kind[pg];
  snprintf (buf, len, "UnixLib's mmap area %d (base &%08X, %u pages, "
	    "%u cached), page %u: %s, prot %u",
	    (int) (a - pmps) + 1, (unsigned) a->base, a->pages, pmp_cached,
	    pg, k < sizeof (kinds) / sizeof (kinds[0]) ? kinds[k] : "?",
	    (unsigned) a->prot[pg]);
  return 1;
}

/* (P110) Pages taken ahead into the cache (counted in [3] above too);
   apart, as callers' arrays hold 8.  */
unsigned int
__pmp_stats_ahead (void)
{
  return pst.ahead;
}

/* At exit (from __munmap_all, also after a fatal signal): the areas and
   their handler go.  */
void
__pmp_mmap_exit (void)
{
  /* 2026 (P106): areas left by an earlier try (a fault during it) are
     removed the second time round: an area is marked gone (kind NULL)
     only once it has been.  */
  if (pmp_state <= 0 && pmp_count == 0)
    return;
  pmp_state = -1;
  /* W36: every page is mapped out and given back (OS_DynamicArea 22 and
     21, page -1), and the pool's size taken back to 0 (23), before the
     area is removed.  Removing a PMP that still had pages didn't give
     them back on RISC OS on Linux (ROM 5.31-30): each run of a program
     lost all the memory its mappings held (a Pi went from 784 MB free to
     2 MB in a few runs of a test claiming 340 MB).  */
  for (int i = 0; i < pmp_count; i++)
    {
      extern void __ul_mwc_trace (const char *, unsigned int, unsigned int);
      struct pmp *a = &pmps[i];
      if (a->kind == NULL)
	continue;		/* (P106) gone already */
      __ul_mwc_trace ("exit: own mmap area: pages, cached", a->pages,
		      pmp_cached);
      pmp_release (a, 0, a->pages, PG_FREE);
      if (a->phys_max)
	_swix (OS_DynamicArea, _INR (0, 2), 23, a->area, -(int) a->phys_max);
      _swix (OS_DynamicArea, _INR (0, 1), 1, a->area);
      _swix (OS_Module, _INR (0, 2), 7, 0, a->kind);
      a->kind = a->prot = NULL;
    }
  pmp_count = 0;
  if (pmp_handler)
    _swix (OS_Module, _INR (0, 2), 7, 0, pmp_handler);
  pmp_handler = NULL;
}

/* 2026 (P100): thread stacks in this area, for a program that asks with
   `int __unixlib_mmap_stacks = 1;' (the OpenJDK port: HotSpot makes its
   own guard zones in a thread's stack with mmap (MAP_FIXED) and
   mprotect, which an ARMEABISupport stack can't take).  Read at every
   pthread_create, so a program may change it as it goes.

   The stack is the thread's size, rounded up to pages, committed whole
   (as for a thread on another core: P16), with the guard asked for in
   the attribute (glibc's default, a page, without one) below it,
   PROT_NONE.  pthread_getattr_np reports it as glibc does: the range
   from the guard's start, and the guard's size.
   1 made; 0 no memory; -1 not asked for, or the area isn't there (the
   caller makes the stack it would have made).  */
extern int __unixlib_mmap_stacks __attribute__ ((weak));

int
__ul_own_stack (pthread_t thread, size_t guard)
{
  if (!&__unixlib_mmap_stacks || !__unixlib_mmap_stacks)
    return -1;
  size_t size = thread->stack_size;
  if (size > 0x40000000u || guard > 0x40000000u)
    return 0;
  size = (size + PAGE - 1) & ~(size_t) (PAGE - 1);
  guard = (guard + PAGE - 1) & ~(size_t) (PAGE - 1);
  size_t len = size + guard;
  void *p = __pmp_mmap (NULL, len, PROT_READ | PROT_WRITE,
			MAP_PRIVATE | MAP_ANON);
  if (p == (void *) -2)
    return -1;
  if (p == (void *) -1)
    return 0;
  int r;
  if (guard != 0 && (!__pmp_mprotect (p, guard, PROT_NONE, &r) || r != 0))
    {
      (void) __pmp_munmap (p, len, &r);
      return 0;
    }
  thread->mmap_stack = p;
  thread->mmap_len = len;
  thread->own_stack_guard = guard;
  thread->own_stack = 1;
  return 1;
}

/* 1 if THREAD's stack was one of these (and it is now given back).  */
int
__ul_own_stack_free (pthread_t thread)
{
  if (!thread->own_stack)
    return 0;
  int r;
  if (thread->mmap_stack != NULL)
    {
      /* 2026 (P191): the guard is made read/write again first, so its page
	 goes into the cache with the rest.  munmap gives a PROT_NONE page
	 back to RISC OS, and the next thread's stack had to claim one: two
	 SWIs more a thread, each a round trip to core 0 from a worker.  */
      if (thread->own_stack_guard != 0)
	(void) __pmp_mprotect (thread->mmap_stack, thread->own_stack_guard,
			       PROT_READ | PROT_WRITE, &r);
      (void) __pmp_munmap (thread->mmap_stack, thread->mmap_len, &r);
    }
  thread->mmap_stack = NULL;
  thread->mmap_len = 0;
  thread->own_stack = 0;
  thread->own_stack_guard = 0;
  return 1;
}
