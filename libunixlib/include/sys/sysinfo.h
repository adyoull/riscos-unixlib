/*
 * sys/sysinfo.h - sysinfo and get_nprocs, as glibc's
 * Copyright (c) 2026 UnixLib Developers
 * Copyright (c) 2026 Andrew Youll.
 *
 * 2026 (P71): requested by Multicore's sysbench and 7-Zip builds.
 */

#ifndef __SYS_SYSINFO_H
#define __SYS_SYSINFO_H 1

#ifndef __UNIXLIB_FEATURES_H
#include <features.h>
#endif

__BEGIN_DECLS

/* glibc's layout (32-bit).  Memory figures are in units of mem_unit
   bytes (the page size).  */
struct sysinfo
{
  long int uptime;		/* Seconds since the machine started.  */
  unsigned long int loads[3];	/* 1, 5 and 15 minute loads: 0.  */
  unsigned long int totalram;	/* RAM (OS_ReadMemMapInfo).  */
  unsigned long int freeram;	/* The free pool.  */
  unsigned long int sharedram;	/* 0.  */
  unsigned long int bufferram;	/* 0.  */
  unsigned long int totalswap;	/* 0: no swap.  */
  unsigned long int freeswap;	/* 0.  */
  unsigned short int procs;	/* 1.  */
  unsigned short int pad;
  unsigned long int totalhigh;	/* 0.  */
  unsigned long int freehigh;	/* 0.  */
  unsigned int mem_unit;	/* The page size.  */
  char _f[20 - 2 * sizeof (long int) - sizeof (int)];
};

/* Fill in *INFO.  0, or -1 with errno set.  */
extern int sysinfo (struct sysinfo *__info) __THROW;

/* Processors: sysconf (_SC_NPROCESSORS_CONF) and (_SC_NPROCESSORS_ONLN):
   1, or with MWC once the program has opted in, the workers + 1.  */
extern int get_nprocs_conf (void) __THROW;
extern int get_nprocs (void) __THROW;

/* Pages of RAM, and pages free (the free pool).  */
extern long int get_phys_pages (void) __THROW;
extern long int get_avphys_pages (void) __THROW;

__END_DECLS

#endif
