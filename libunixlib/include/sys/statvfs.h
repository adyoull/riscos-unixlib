/* Copyright (c) 2026 Andrew Youll.  */
/*
 * statvfs, fstatvfs: information about a file system (POSIX).
 * 2026 (P93): new in riscos-unixlib, for the OpenJDK port (java.nio
 * FileStore, File.getFreeSpace).  The layout is glibc's.
 */

#ifndef __SYS_STATVFS_H
#define __SYS_STATVFS_H 1

#ifndef __UNIXLIB_FEATURES_H
#include <features.h>
#endif

#include <sys/types.h>

__BEGIN_DECLS

struct statvfs
{
  unsigned long int f_bsize;	/* file system block size */
  unsigned long int f_frsize;	/* fragment size: the unit of the counts */
#ifndef __USE_FILE_OFFSET64
  __fsblkcnt_t f_blocks;	/* size, in f_frsize units */
  __fsblkcnt_t f_bfree;		/* free blocks */
  __fsblkcnt_t f_bavail;	/* free blocks for unprivileged users */
  __fsfilcnt_t f_files;		/* inodes (0: not known) */
  __fsfilcnt_t f_ffree;
  __fsfilcnt_t f_favail;
#else
  __fsblkcnt64_t f_blocks;
  __fsblkcnt64_t f_bfree;
  __fsblkcnt64_t f_bavail;
  __fsfilcnt64_t f_files;
  __fsfilcnt64_t f_ffree;
  __fsfilcnt64_t f_favail;
#endif
  unsigned long int f_fsid;	/* file system ID */
  unsigned long int f_flag;	/* ST_ flags */
  unsigned long int f_namemax;	/* longest file name */
  int __f_spare[6];
};

#ifdef __USE_LARGEFILE64
struct statvfs64
{
  unsigned long int f_bsize;
  unsigned long int f_frsize;
  __fsblkcnt64_t f_blocks;
  __fsblkcnt64_t f_bfree;
  __fsblkcnt64_t f_bavail;
  __fsfilcnt64_t f_files;
  __fsfilcnt64_t f_ffree;
  __fsfilcnt64_t f_favail;
  unsigned long int f_fsid;
  unsigned long int f_flag;
  unsigned long int f_namemax;
  int __f_spare[6];
};
#endif

/* Bits in f_flag.  */
#define ST_RDONLY	1	/* mounted read-only */
#define ST_NOSUID	2	/* setuid/setgid bits ignored */

#ifndef __USE_FILE_OFFSET64
/* Information about the file system holding FILE.  */
extern int statvfs (const char *__restrict __file,
		    struct statvfs *__restrict __buf) __THROW;
/* Information about the file system holding the file FD refers to.  */
extern int fstatvfs (int __fd, struct statvfs *__buf) __THROW;
#else
# ifdef __REDIRECT_NTH
extern int __REDIRECT_NTH (statvfs,
			   (const char *__restrict __file,
			    struct statvfs *__restrict __buf), statvfs64);
extern int __REDIRECT_NTH (fstatvfs, (int __fd, struct statvfs *__buf),
			   fstatvfs64);
# else
#  define statvfs statvfs64
#  define fstatvfs fstatvfs64
# endif
#endif

#ifdef __USE_LARGEFILE64
extern int statvfs64 (const char *__restrict __file,
		      struct statvfs64 *__restrict __buf) __THROW;
extern int fstatvfs64 (int __fd, struct statvfs64 *__buf) __THROW;
#endif

__END_DECLS

#endif
