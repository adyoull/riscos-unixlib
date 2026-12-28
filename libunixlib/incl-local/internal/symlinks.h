/*
 * Copyright (c) 2009-2013 UnixLib Developers
 * Copyright (c) 2026 Andrew Youll.
 */

#ifndef __INTERNAL_SYMLINKS_H
#define __INTERNAL_SYMLINKS_H

#if __UNIXLIB_SYMLINKS

#include <features.h>

/* Offically allocated filetype.  */
#define	SYMLINK_FILETYPE	0x1C8

/* Arbitrary limit to prevent cyclical links. */
#define SYMLINK_MAX_LINKS	64

/* ASCII representation of 'LINK'.  */
#define SYMLINK_ID		0x4B4E494C
#define SYMLINK_ID_STR		"LINK"

/* Filenames passed and the symlinks itself are always RISC OS filenames.  */
int
__resolve_symlinks (const char *filename_in, char *filename_out,
		    size_t fn_out_size, int one_step_only);

/* 2026 (P145): catalogue information, as OS_File 17 gives it.  */
struct __ul_catinfo
{
  int valid;
  int load_ok;			/* LOAD is known (a typed file) */
  unsigned int objtype, load, exec, length, attr;
};

int
__resolve_symlinks_info (const char *filename_in, char *filename_out,
			 size_t fn_out_size, int one_step_only,
			 struct __ul_catinfo *info);

#endif

#endif
