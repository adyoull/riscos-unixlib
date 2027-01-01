/* Low-level device handling.
   Copyright (c) 2002-2020 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <ctype.h>
#include <internal/riscos-address.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <stdlib.h>
#include <string.h>
#include <sys/param.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <swis.h>
#include <unistd.h>

#include <unixlib/local.h>
#include <internal/dev.h>
#include <internal/os.h>
#include <internal/local.h>
#include <internal/swiparams.h>
#include <internal/unix.h>
#include <internal/symlinks.h>
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
#  include <internal/mwc.h>
#  include <internal/identity.h>
#endif

/* #define DEBUG */
#ifdef DEBUG
#  include <sys/debug.h>
#endif

const struct dev __dev[NDEV] = {
  /* DEV_RISCOS */
  {__fsopen, __fsclose, __fsread, __fswrite,
   __fslseek, __nullioctl, __nullselect, __fsstat, __fsfstat,
   __fslstat},

  /* DEV_TTY */
  {__ttyopen, __ttyclose, __ttyread, __ttywrite,
   __nulllseek, __ttyioctl, __ttyselect, __nullstat, __nullfstat,
   __nullstat},

  /* DEV_PIPE */
  {__pipeopen, __pipeclose, __piperead, __pipewrite,
   __nulllseek, __pipeioctl, __pipeselect, __nullstat, __nullfstat,
   __nullstat},

  /* DEV_NULL */
  {__nullopen, __nullclose, __nullread, __nullwrite,
   __nulllseek, __nullioctl, __nullselect, __nullstat, __nullfstat,
   __nullstat},

  /* DEV_SOCKET */
  /* Socket select is a special case.  */
  {__sockopen, __sockclose, __sockread, __sockwrite,
   __nulllseek, __sockioctl, __sockselect, __nullstat, __nullfstat,
   __nullstat},

  /* DEV_ZERO */
  {__nullopen, __nullclose, __zeroread, __nullwrite,
   __nulllseek, __nullioctl, __nullselect, __nullstat, __nullfstat,
   __nullstat},

  /* DEV_RANDOM */
  {__randomopen, __nullclose, __randomread, __nullwrite,
   __nulllseek, __nullioctl, __nullselect, __nullstat, __nullfstat,
   __nullstat},

  /* DEV_DSP */
  {__dspopen, __dspclose, __nullread, __dspwrite,
   __dsplseek, __dspioctl, __nullselect, __nullstat, __nullfstat,
   __nullstat},

  /* DEV_CUSTOM */
  {__customopen, __customclose, __customread, __customwrite,
   __customlseek, __customioctl, __customselect, __nullstat, __nullfstat,
   __nullstat},

  /* DEV_EVENTFD */
  {__nullopen, __eventfd_close, __eventfd_read, __eventfd_write,
   __nulllseek, __nullioctl, __eventfd_select, __nullstat, __nullfstat,
   __nullstat},

  /* DEV_MIDI */
  {__midiopen, __midiclose, __nullread, __midiwrite,
   __nulllseek, __midiioctl, __nullselect, __nullstat, __nullfstat,
   __nullstat}
};

/* Map of special device names to device types.  */
struct sfile
{
  const char *name;		/* The 'xxx' in /dev/xxx (if defined)  */
  const dev_t dev;		/* Allocated device number, see DEV_* definitions  */
};

/* Map of RISC OS FS to device types.  */
struct rofs2dev
{
  const char *rofsname;
  const dev_t dev;
};

static const struct sfile __sfile[] = {
  {"tty", DEV_TTY},
  {"console", DEV_TTY},
  {"rs423", DEV_TTY},
  {"ttyS0", DEV_TTY},
  {"null", DEV_NULL},
  {"zero", DEV_ZERO},
  {"random", DEV_RANDOM},
  {"urandom", DEV_RANDOM},
  {"dsp", DEV_DSP},
  {"midi", DEV_MIDI},
  {"midi0", DEV_MIDI},
  {"midi00", DEV_MIDI},
  {"custom", DEV_CUSTOM},
/*   {"pipe", DEV_PIPE}, does open on /dev/pipe make sense ?  */
/*   {"socket", DEV_SOCKET}, does open on /dev/socket make sense ?  */
  {NULL, DEV_RISCOS}		/* table terminator */
};

static const struct rofs2dev __rofs2dev[] = {
  {"null:", DEV_NULL},
/*   {"pipe:", DEV_PIPE}, makes sense ? What about filename mapping ?  */
  {NULL, DEV_RISCOS}		/* table terminator */
};

dev_t
__getdevtype (const char *filename, int ro_control)
{
  if ((ro_control & __RISCOSIFY_NO_PROCESS)
      || !(ro_control & __RISCOSIFY_STRICT_UNIX_SPECS))
    {
      const struct rofs2dev *rofs2dev;

      for (rofs2dev = __rofs2dev; rofs2dev->rofsname != NULL; ++rofs2dev)
	{
	  if (strncmp (rofs2dev->rofsname, filename,
		       strlen (rofs2dev->rofsname)) == 0)
	    return rofs2dev->dev;
	}
    }

  if (filename[0] == '/' && filename[1] == 'd' && filename[2] == 'e' &&
      filename[3] == 'v' && filename[4] == '/')
    {
      const struct sfile *special = __sfile;

      while (special->name != NULL)
	{
	  if (strcmp (special->name, filename + sizeof ("/dev/") - 1) == 0)
	    break;
	  special++;
	}

      return special->dev;
    }

  return DEV_RISCOS;
}

/* 2026: a file position past the end of the file.

   On RISC OS, setting a file pointer past the extent (OS_Args 1) extends
   the file at once, filling the gap with zeros.  POSIX lseek doesn't
   change the file: a read there gives end of file, and only a write
   fills the gap.  SQLite, for one, reads 16 bytes at offset 24 of a new
   database to see whether it is empty; the file became 24 zero bytes and
   was "not a database" ever after (Web Browser, Pi 4, RISC OS 5.31, SDFS).

   So a position past the extent is only remembered, by RISC OS file
   handle (fds made by dup share the handle, and so the position, as in
   POSIX): reads return end of file while it is still past the extent, a
   write sets the pointer first (the OS makes the gap of zeros, as a POSIX
   write would), lseek SEEK_CUR counts from it, and a position inside the
   file, or a close or a new open of the handle, forgets it.  Kept here
   rather than in the handle structure, whose size SharedUnixLibrary
   fixes.  Before exec, remembered positions are set as file pointers
   (__fs_past_end_flush), as before 2026, so a child sees them.  0 means
   none; otherwise the position + 1.

   (P117) pread and pwrite use it too, for a position inside the file:
   OS_GBPB 3 and 1 leave the file pointer after the bytes moved, and
   putting it back each time cost a SWI (with GetFilePtr before, two),
   each a round trip to core 0 from a thread on another core (OpenJDK's
   font scan, 12 Dec: 18,139 OS_Args, 26.9 s waiting for 3 ms of work).
   So the descriptor's position is remembered instead, and set as the
   pointer only when something uses it (the next read or write, exec),
   as for one past the end; a run of preads then costs two SWIs each
   (GetExtent and OS_GBPB 3), not four.  */
static unsigned long long fs_past_end[256];

static __inline__ void
fs_past_end_clear (int handle)
{
  if ((unsigned) handle < 256)
    fs_past_end[handle] = 0;
}

/* A handle that didn't come through __fsopen: no remembered position.  */
void
__fs_past_end_forget (int handle)
{
  fs_past_end_clear (handle);
}

/* Before exec: set every remembered position as the file pointer (which
   extends the file, as before 2026) and forget it.  */
void
__fs_past_end_flush (void)
{
  for (int h = 0; h < 256; h++)
    if (fs_past_end[h] != 0)
      {
	(void) SWI_OS_Args_SetFilePtr (h, (__off_t) (fs_past_end[h] - 1));
	fs_past_end[h] = 0;
      }
}

/* Set the file pointer to POS, or only remember POS if it is past the
   extent.  A negative 32-bit position (NEG) goes to the OS as before.  */
static const _kernel_oserror *
fs_set_ptr_ (int handle, unsigned long pos, int neg)
{
  const _kernel_oserror *err;
  __off_t extent;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* (P122) On a thread on another core (MWC) every SWI here is a round
     trip to core 0, and an lseek made two (GetExtent, SetFilePtr): the
     position is only remembered, inside the file or past it, and used by
     the next read (OS_GBPB 3 at it) or write, as a pread's is (P117).
     Multicore, 15 Dec: filet2's lseek + read sent four SWIs to core 0.
     On core 0 the pointer is set at once, as before.  */
  if (!neg && (unsigned) handle < 256 && __ul_mwc_thread () != NULL)
    {
      fs_past_end[handle] = (unsigned long long) pos + 1;
      return NULL;
    }
#endif
  if (!neg && (unsigned) handle < 256
      && (err = SWI_OS_Args_GetExtent (handle, &extent)) == NULL
      && pos > (unsigned long) extent)
    {
      fs_past_end[handle] = (unsigned long long) pos + 1;
      return NULL;
    }
  /* A failed SWI leaves the position as it was (POSIX).  */
  if ((err = SWI_OS_Args_SetFilePtr (handle, (__off_t) pos)) == NULL)
    fs_past_end_clear (handle);
  return err;
}
#define fs_set_ptr(h, pos) fs_set_ptr_ (h, pos, 0)
#define fs_set_ptr32(h, lpos) \
  fs_set_ptr_ (h, (unsigned long) (lpos), (lpos) < 0)

/* The current position: a remembered one, or the file pointer.  */
static const _kernel_oserror *
fs_get_ptr (int handle, unsigned long *pos)
{
  if ((unsigned) handle < 256 && fs_past_end[handle] != 0)
    {
      *pos = (unsigned long) (fs_past_end[handle] - 1);
      return NULL;
    }
  __off_t ptr;
  const _kernel_oserror *err = SWI_OS_Args_GetFilePtr (handle, &ptr);
  *pos = (unsigned long) ptr;
  return err;
}

/* (P117) After a pread or pwrite moved the file pointer: the position
   POS is remembered, to be set when something uses it, rather than set
   now.  A handle out of the table's range is set at once, as before.  */
static const _kernel_oserror *
fs_keep_ptr (int handle, unsigned long pos)
{
  if ((unsigned) handle < 256)
    {
      fs_past_end[handle] = (unsigned long long) pos + 1;
      return NULL;
    }
  return SWI_OS_Args_SetFilePtr (handle, (__off_t) pos);
}

/* Before a read or write: a remembered position.  For a read, 1 if it is
   still at or past the extent (end of file); otherwise (the file has
   grown, or for a write) the pointer is set to it and it is forgotten.  */
static int
fs_past_end_settle (int handle, int reading, const _kernel_oserror **err)
{
  *err = NULL;
  if ((unsigned) handle >= 256 || fs_past_end[handle] == 0)
    return 0;
  unsigned long pos = (unsigned long) (fs_past_end[handle] - 1);
  if (reading)
    {
      __off_t extent;
      if ((*err = SWI_OS_Args_GetExtent (handle, &extent)) != NULL)
	return 0;
      if (pos >= (unsigned long) extent)
	return 1;
    }
  /* Forgotten only once the pointer is set: after an error (a full disc,
     say), the position is still the remembered one.  */
  if ((*err = SWI_OS_Args_SetFilePtr (handle, (__off_t) pos)) == NULL)
    fs_past_end[handle] = 0;
  return 0;
}

__unixlib_handle_t
__fsopen (struct __unixlib_fd *file_desc, const char *ux_filename, int mode)
{
  int sftype = __RISCOSIFY_FILETYPE_NOTFOUND, fflag = file_desc->fflag;
  char file[MAXPATHLEN + 2];	/* Want two chars for ".^" below.  */
  /* (P144) The suffix directory only when creating: a write-mode open of
     a missing "foo.c" without O_CREAT made an empty "c" directory, then
     failed with ENOENT.  (P147) The file type (MimeMap_Translate) only
     when creating too: it's only used for a new file.  */
  char *end_of_filename = __riscosify_std (ux_filename,
					   fflag & O_CREAT,
					   file, sizeof (file) - 2,
					   (fflag & O_CREAT) ? &sftype : NULL);
  if (end_of_filename == NULL)
    return __handle_os (__set_errno (ENAMETOOLONG));

  const char *ro_filename;
  const _kernel_oserror *err;
  int objtype, attr;
#if __UNIXLIB_SYMLINKS
  char target[MAXPATHLEN + 2];
  struct __ul_catinfo ci;
  if (__resolve_symlinks_info (file, target, MAXPATHLEN, 0, &ci) != 0)
    return __handle_os (-1);

  ro_filename = target;
#else
  ro_filename = file;
#endif

  /* Get file vital statistics.  */
#if __UNIXLIB_SYMLINKS
  /* (P145) The symlink check's OS_File 23 has read them already: used
     only for a typed file, where its results have been checked against
     OS_File 17's (review: its r2 isn't the load address).  */
  if (ci.valid && ci.load_ok)
    {
      objtype = ci.objtype == 3
		? (__get_feature_imagefs_is_file () ? 1 : 2) : (int) ci.objtype;
      attr = ci.attr;
    }
  else
#endif
  if ((err = SWI_OS_File_ReadCatInfo (ro_filename, &objtype, NULL, NULL,
				      NULL, &attr)) != NULL)
    return __handle_os (__ul_seterr (err, EOPSYS));
  if (objtype)
    {
      /* Some sort of object exists.  */
      if ((fflag & (O_EXCL | O_CREAT)) == (O_EXCL | O_CREAT))
	/* File exists and the user set O_EXCL.  */
	return __handle_os (__set_errno (EEXIST));

      /* Check for permission to access the file in the mode we
         requested.  */
      if (objtype == 2
	  || (objtype == 3 && !__get_feature_imagefs_is_file ()))
	{
	  /* Directory or image file.  Set errno if the user specified write
	     access.  */
	  if ((fflag & O_ACCMODE) != O_RDONLY)
	    return __handle_os (__set_errno (EISDIR));

	  file_desc->dflag |= FILE_ISDIR;

#ifdef DEBUG
	  debug_printf ("open directory (read only): file=%s\n", ro_file);
#endif
	  DIR *dir = opendir (ux_filename);
	  /* When dir is NULL, errno is already set so no need to set it again.  */
	  return (dir == NULL) ? __handle_os (-1) : __handle_ptr (dir);
	}

      /* Remove creation bits.  */
      fflag &= ~O_CREAT;

      __mode_t access_mode = __get_protection (attr);
      if (((fflag & O_ACCMODE) == O_RDONLY && !(access_mode & S_IRUSR))
	  || ((fflag & O_ACCMODE) == O_WRONLY && !(access_mode & S_IWUSR))
	  || ((fflag & O_ACCMODE) == O_RDWR
	      && ((access_mode & (S_IWUSR | S_IRUSR)) != (S_IWUSR | S_IRUSR))))
	return __handle_os (__set_errno (EACCES));
    }
  else
    {
      /* We try to do our best to get at the filing system name
	 by canonicalising the filename if possible, otherwise checking
	 for pipe: anyway.
	 We don't need the full filename, just need to check that the first
	 few characters begin with 'pipe'.
	 FIXME: This is an ugly hack (= who says the too-small buffer will
	 be filled in correctly for the first 16 bytes ?) to make opening
	 non-existent files for reading on PipeFS work.  We should handle
	 PipeFS though a proper device ioctl.  So SWI call always generates
	 an error which we ignore.  */
      char temp[16];
      SWI_OS_FSControl_Canonicalise (ro_filename, NULL, temp, sizeof (temp), NULL);
      if (!(tolower (temp[0]) == 'p'
	    && tolower (temp[1]) == 'i'
	    && tolower (temp[2]) == 'p'
	    && tolower (temp[3]) == 'e'
	    && temp[4] == ':'))
	{
	  /* If no file exists and O_CREAT was not specified,
	     return ENOENT.  */
	  if (!(fflag & O_CREAT))
	    return __handle_os (__set_errno (ENOENT));
	}
    }

  if (fflag & O_CREAT)
    {
      /* If the O_CREAT flag has been set, then create an empty file. Strict
	 POSIX says that there is no difference between text and binary
	 files. */
      if ((err = SWI_OS_File_CreateFileWithFileType (ro_filename,
						     (sftype == __RISCOSIFY_FILETYPE_NOTFOUND) ? 0xfff : sftype,
						     0)) != NULL)
	{
	  /* Could not create.  Cannot assume component of name does not
	     exist, as errors such as "directory full" end up here.  */
	  const char *where = ro_filename;
	  int leafonly = 1;
	  char ch;
	  while ((ch = *where++))
	    if (ch == '.' || ch == ':')
	      {
		leafonly = 0;
		break;
	      }

	  if (!leafonly)
	    {
	      /* There was a '.' or ':' present, so check for parent
	         directory.  end_of_filename points to the terminating
	         '\0' in the riscosified filename.  If that filename ends
	         ':' (eg "parallel:") append '^' else append '.^'.  Need to
	         check for leafname only, as "!Run.^" gives an error.  */
	      if (end_of_filename[-1] != ':')
		*end_of_filename++ = '.';
	      *end_of_filename = ':';

	      if (__object_exists_ro (file) != 2)
		return __handle_os (__set_errno (ENOENT));
	      /* No parent directory - throw Unix error.  */
	    }
	  /* Parent directory exists - implies OS problem creating file.  */
	  return __handle_os (__ul_seterr (err, EOPSYS));
	}
    }

  /* Open the file.  */
  int openmode;
  if (fflag & O_TRUNC)
    openmode = OSFIND_OPENOUT;
  else
    {
      switch (fflag & O_ACCMODE)
	{
	  case O_RDWR:
	  case O_WRONLY:
	    openmode = OSFIND_OPENUP;
	    break;
	  case O_RDONLY:
	    openmode = OSFIND_OPENIN;
	    break;
	  default:
	    return __handle_os (__set_errno (EINVAL));
	}
    }
  unsigned fd;
  if ((err = SWI_OS_Find_Open (openmode, ro_filename, &fd)) != NULL)
    return __handle_os (__ul_seterr (err, EOPSYS));

  /* Now set the protection. This must be done after the file is opened,
     so that the file can be created for writing but set to read only.
     RCS needs to do that.  However, ShareFS objects to having file
     attributes changed while a file is open, so it needs to be closed
     first then reopened  */
  if (fflag & O_CREAT)
    {
      mode &= ~(__ul_global.sulproc->umask & 0777);
      int attr = __set_protection (mode);

      /* Write the object attributes.  */
      if (SWI_OS_File_WriteCatInfoAttr (ro_filename, attr))
	{
	  /* Now try closing it first if that failed */
	  if ((err = SWI_OS_Find_Close (fd)) != NULL
	      || (err = SWI_OS_File_WriteCatInfoAttr (ro_filename, attr)) != NULL
	      || (err = SWI_OS_Find_Open (openmode, ro_filename, &fd)) != NULL)
	    return __handle_os (__ul_seterr (err, EOPSYS));
	}
    }

  /* Check the 'stream is unallocated' bit.  Probably caused
     by us trying to open a file that is already open.  */
  int status;
  if ((err = SWI_OS_Args_GetFileHandleStatus (fd, &status)) != NULL
      || (status & (1 << 11)) != 0)
    {
      SWI_OS_Find_Close (fd);
      /* Trying again *might* fix the problem.  */
      return __handle_os (__set_errno (EAGAIN));
    }

  fs_past_end_clear (fd);
  return __handle_os (fd);
}

int
__fsclose (struct __unixlib_fd *file_desc)
{
  /* The last fd on the handle: forget a remembered position (even for
     a handle we don't close, which is used without one afterwards).  */
  if (!(file_desc->dflag & FILE_ISDIR))
    {
      int h = file_desc->devicehandle->handle.os;
      /* (P117) A handle that stays open (one from the OS, such as a
	 redirection's) gets a position inside the file back as its
	 pointer, as pread left it before.  */
      __off_t extent;
      if ((file_desc->dflag & FILE_HANDLE_FROM_OS) && (unsigned) h < 256
	  && fs_past_end[h] != 0
	  && SWI_OS_Args_GetExtent (h, &extent) == NULL
	  && fs_past_end[h] - 1 <= (unsigned long long) (unsigned long) extent)
	(void) SWI_OS_Args_SetFilePtr (h, (__off_t) (fs_past_end[h] - 1));
      fs_past_end_clear (h);
    }

  /* If we got the RISC OS file handle from OS, we don't close it.  */
  if (file_desc->dflag & FILE_HANDLE_FROM_OS)
    return 0;

  if (file_desc->dflag & FILE_ISDIR)
    return closedir ((DIR *) file_desc->devicehandle->handle.ptr);

  /* Check if RISC OS file handle is in use by OS_ChangeRedirection.  If so,
     detach it.  */
  const _kernel_oserror *err;
  unsigned prev_fh_in, prev_fh_out;
  if ((err = SWI_OS_ChangeRedirection (-1, -1, &prev_fh_in, &prev_fh_out)) != NULL)
    return __ul_seterr (err, EOPSYS);

  int fhandle = file_desc->devicehandle->handle.os;
  if ((fhandle == prev_fh_in || fhandle == prev_fh_out)
      && (err = SWI_OS_ChangeRedirection (fhandle == prev_fh_in ? 0 : -1,
					  fhandle == prev_fh_out ? 0 : -1,
					  NULL, NULL)) != NULL)
    return __ul_seterr (err, EOPSYS);

  char *buffer;
  /* 2026 (P59, W47): not while the program is being stopped from
     outside: the name is made in the heap, whose lock a stopped thread
     may hold (the file is then left, as after a crash).  */
  if ((file_desc->fflag & O_UNLINKED) && !__unixlib_stopped)
    buffer = __canonicalise_handle (fhandle);
  else
    buffer = NULL;

#ifdef DEBUG
  debug_printf ("-- __fsclose: ro file handle 0x%x, buffer '%s'\n", fhandle,
		buffer ? buffer : "<NULL>");
#endif

  /* Close file.  */
  err = SWI_OS_Find_Close (fhandle);
  if (!err && buffer)
    {
      err = SWI_OS_File_DeleteObject (buffer);
      /* Delete the suffix swap dir if it is now empty */
      __unlinksuffix (buffer);	/* buffer is corrupted by this call */
    }

  free (buffer);
  return (!err) ? 0 : __ul_seterr (err, EOPSYS);
}

#ifdef __ARM_EABI__
/* 2026: map in the stack pages a read will fill.

   ARMEABISupport maps a stack's pages in when they are first touched, from
   its abort handler.  That works for USR mode, but a SWI (OS_GBPB) writing
   into a page that hasn't been touched yet aborts in SVC mode, and the
   program dies ("EMT trap" with fontconfig reading into a stack buffer,
   Warzone 2100; GCCSDK's fontconfig port works around the same thing).
   So before the SWI, read one byte of each page of the part of the buffer
   that lies in a stack, here in USR mode.  Nothing is written, and buffers
   that aren't in a stack (heap, dynamic areas) aren't touched at all.
   ARMEABISupport is asked about every buffer: one that is in another
   thread's stack can be anywhere, below this thread's stack pointer too.  */
#if !defined(__TARGET_SCL__)
extern int __pmp_mmap_holds (const void *addr, size_t len);
#endif
static void
touch_stack_pages (const void *data, size_t nbyte)
{
  const char *lo = data, *hi = lo + nbyte;
  unsigned stack, base, top;

  if (nbyte == 0)
    return;
#if !defined(__TARGET_SCL__)
  /* (P122) Memory UnixLib knows isn't a stack: the program and its heap
     in application space, the heap's dynamic area, and UnixLib's own
     mmap area (anonymous mmaps).  ARMEABISupport's stacks are never in
     these.  Asking ARMEABISupport is a SWI: on another core, a round trip
     to core 0 on every read (Multicore, 15 Dec: filet2's buffer is an
     anonymous mmap).  Anything else is asked about as before.  */
  {
    const struct ul_memory *mem = &__ul_memory;
    unsigned a = (unsigned) lo, e = a + nbyte;
    if (e > a
	&& ((a >= mem->robase && e <= mem->rwbreak)
	    || (mem->dalomem != 0 && a >= mem->dalomem && e <= mem->dabreak)
	    || __pmp_mmap_holds (lo, nbyte)))
      return;
  }
  /* (P136) The calling thread's own stack, which is where most stack
     buffers are: no StackOp either.  A stack from ARMEABISupport_MMapOp
     (a thread for another core, P16) was mapped whole when it was made,
     so it needs no touching at all.  An ARMEABISupport stack's bounds
     never change while the thread lives, so they're asked for once and
     kept in the thread's node.  A buffer in any other stack (another
     thread's), or only partly in this one, is asked about as before.  */
  {
    pthread_t self = __ul_self ();
    unsigned a = (unsigned) lo, e = a + nbyte;
    if (self != NULL && e > a)
      {
	if (self->mmap_stack != NULL
	    && a >= (unsigned) self->mmap_stack
	    && e <= (unsigned) self->mmap_stack + self->mmap_len)
	  return;
	if (self->stack != NULL)
	  {
	    if (self->stack_hi == 0)
	      {
		/* 1, 1 if it can't be had: matches nothing, and isn't
		   asked for again (review).  */
		if (_swix (ARMEABISupport_StackOp, _INR(0,1)|_OUTR(1,2),
			   ARMEABISUPPORT_STACKOP_GET_BOUNDS, self->stack,
			   &base, &top) != NULL
		    || base >= top)
		  base = top = 1;
		self->stack_lo = base;
		self->stack_hi = top;
	      }
	    if (a >= self->stack_lo && e <= self->stack_hi)
	      {
		base = self->stack_lo;
		top = self->stack_hi;
		goto touch;
	      }
	  }
      }
  }
#endif
  if (_swix (ARMEABISupport_StackOp, _INR(0,1)|_OUT(1),
	     ARMEABISUPPORT_STACKOP_GET_STACK, lo, &stack) != NULL
      || stack == 0
      || _swix (ARMEABISupport_StackOp, _INR(0,1)|_OUTR(1,2),
		ARMEABISUPPORT_STACKOP_GET_BOUNDS, stack, &base, &top) != NULL)
    return;
#if !defined(__TARGET_SCL__)
touch:
#endif
  if (lo < (const char *) base)
    lo = (const char *) base;
  if (hi > (const char *) top)
    hi = (const char *) top;
  for (const char *p = lo; p < hi;
       p = (const char *) (((unsigned) p | 4095u) + 1))
    (void) *(const volatile char *) p;
}
#endif

int
__fsread (struct __unixlib_fd *file_desc, void *data, int nbyte)
{
  if (file_desc->dflag & FILE_ISDIR)
    {
      struct dirent entry, *result;

#ifdef DEBUG
      debug_printf ("-- __fsread: read directory entry\n");
#endif
      if (readdir_r ((DIR *) file_desc->devicehandle->handle.ptr, &entry, &result))
	return -1;
      if (!result)
	return -1;
      memcpy (data, entry.d_name,
	      (nbyte < entry.d_namlen) ? nbyte : entry.d_namlen);
      /* FIXME: If the buffer is too small then we will lose the
         rest of the filename */
      return entry.d_namlen;
    }
  else
    {
      const _kernel_oserror *err;
      unsigned not_read;
      int handle = file_desc->devicehandle->handle.os;
#ifdef __ARM_EABI__
      if (nbyte > 0)
	touch_stack_pages (data, nbyte);
#endif
      /* (P122) A remembered position (an lseek on another core, a pread,
	 one past the end): read at it with OS_GBPB 3, one SWI, instead of
	 setting the pointer first (with GetExtent, three).  OS_GBPB 3
	 leaves the pointer after the bytes read; if none were read, the
	 position stays remembered.  A handle open for writing could be
	 extended by a pointer past its extent, so there the extent is read
	 first (two SWIs); a read-only one can't be, and an error there
	 (a position past the end, say) is left to the usual way below.  */
      if (nbyte > 0 && (unsigned) handle < 256 && fs_past_end[handle] != 0)
	{
	  unsigned long pos = (unsigned long) (fs_past_end[handle] - 1);
	  /* (Opened here with OPENIN; a handle from the OS, such as a
	     redirection's, may be open for writing whatever the fd says.)  */
	  int rdonly = (file_desc->fflag & O_ACCMODE) == O_RDONLY
		       && !(file_desc->fflag & O_TRUNC)	/* (P151) OPENOUT */
		       && !(file_desc->dflag & FILE_HANDLE_FROM_OS);
	  __off_t extent;
	  if (!rdonly)
	    {
	      if ((err = SWI_OS_Args_GetExtent (handle, &extent)) != NULL)
		return __ul_seterr (err, EOPSYS);
	      if (pos >= (unsigned long) extent)
		return 0;	/* past the end: end of file */
	    }
	  if ((err = _swix (OS_GBPB, _INR (0, 4) | _OUT (3), 3, handle, data,
			    (unsigned) nbyte, (unsigned) pos, &not_read))
	      == NULL)
	    {
	      if (not_read < (unsigned) nbyte)
		fs_past_end[handle] = 0;	/* the pointer is after them */
	      return nbyte - not_read;
	    }
	  if (!rdonly)
	    return __ul_seterr (err, EOPSYS);
	}
      if (fs_past_end_settle (handle, 1, &err))
	return 0;		/* past the end: end of file */
      if (err)
	return __ul_seterr (err, EOPSYS);
      if ((err = SWI_OS_GBPB_ReadBytes (handle, data, nbyte, &not_read))
	  != NULL)
	return __ul_seterr (err, EOPSYS);

      return nbyte - not_read;
    }
}

int
__fswrite (struct __unixlib_fd *file_desc, const void *data, int nbyte)
{
#ifdef DEBUG
  debug_printf ("-- __fswrite(%p, nbyte=%d)\n", file_desc->devicehandle->handle.ptr,
		nbyte);
#endif
  const _kernel_oserror *err;
  unsigned not_written;
  /* A remembered position past the end: the gap is made now.  */
  (void) fs_past_end_settle (file_desc->devicehandle->handle.os, 0, &err);
  if (err)
    return __ul_seterr (err, EOPSYS);
  if ((err = SWI_OS_GBPB_WriteBytes (file_desc->devicehandle->handle.os,
				     data, nbyte, &not_written)) != NULL)
    return __ul_seterr (err, EOPSYS);

  return nbyte - not_written;
}

/* 2026 (W41): pread and pwrite (unix/pread.c).  OS_GBPB 3 and 1 read or
   write at a given position but leave the file pointer after the bytes
   moved, so it is read first and put back; the thread switcher is held
   off meanwhile, so another thread's read, write or lseek on the same
   descriptor can't come in between (the position a thread sees is never
   moved by a pread).  A position remembered past the extent (W28) isn't
   touched.  OFF is checked by the caller.  (P117) The position is
   remembered (fs_keep_ptr), not put back at once.  */
ssize_t
__fspread (struct __unixlib_fd *file_desc, void *data, size_t nbyte,
	   unsigned long long off)
{
  int handle = file_desc->devicehandle->handle.os;
  const _kernel_oserror *err;
  unsigned long ptr;
  __off_t extent;
  unsigned left = 0;
  ssize_t done = 0;

  if (file_desc->dflag & FILE_ISDIR)
    return __set_errno (EISDIR);
#ifdef __ARM_EABI__
  if (nbyte > 0)
    touch_stack_pages (data, nbyte);
#endif
  __pthread_disable_ints ();
  /* (P117) The position: a remembered one costs no SWI.  */
  err = fs_get_ptr (handle, &ptr);
  /* (P151) A handle opened here read-only can't be extended by reading
     past its end, so read straight away, as read () does (P122): one SWI,
     not two.  An error (a position past the end, say) is left to the
     usual way below, which tells the end of the file from a real error.  */
  if (err == NULL && nbyte > 0
      && (file_desc->fflag & O_ACCMODE) == O_RDONLY
      /* (review) O_RDONLY|O_TRUNC is opened with OPENOUT (__fsopen): a
	 read past its end would extend it.  */
      && !(file_desc->fflag & O_TRUNC)
      && !(file_desc->dflag & FILE_HANDLE_FROM_OS)
      && _swix (OS_GBPB, _INR (0, 4) | _OUT (3), 3, handle, data,
		(unsigned) nbyte, (unsigned) off, &left) == NULL)
    {
      done = (ssize_t) (nbyte - left);
      err = fs_keep_ptr (handle, ptr);
    }
  else if (err == NULL
      && (err = SWI_OS_Args_GetExtent (handle, &extent)) == NULL
      && off < (unsigned long) extent)
    {
      unsigned long count = (unsigned long) extent - (unsigned long) off;
      if (count > nbyte)
	count = nbyte;
      err = _swix (OS_GBPB, _INR (0, 4) | _OUT (3), 3, handle, data,
		   (unsigned) count, (unsigned) off, &left);
      if (!err)
	done = (ssize_t) (count - left);
      const _kernel_oserror *err2 = fs_keep_ptr (handle, ptr);
      if (!err)
	err = err2;
    }
  __pthread_enable_ints ();
  if (err)
    return __ul_seterr (err, EOPSYS);
  return done;
}

ssize_t
__fspwrite (struct __unixlib_fd *file_desc, const void *data, size_t nbyte,
	    unsigned long long off)
{
  int handle = file_desc->devicehandle->handle.os;
  const _kernel_oserror *err;
  unsigned long ptr;
  unsigned left = 0;
  ssize_t done = 0;

  if (file_desc->dflag & FILE_ISDIR)
    return __set_errno (EISDIR);
  __pthread_disable_ints ();
  if ((err = fs_get_ptr (handle, &ptr)) == NULL)	/* (P117) */
    {
      /* Past the extent RISC OS fills the gap with zeros, as POSIX does.  */
      err = _swix (OS_GBPB, _INR (0, 4) | _OUT (3), 1, handle, data,
		   (unsigned) nbyte, (unsigned) off, &left);
      if (!err)
	done = (ssize_t) (nbyte - left);
      const _kernel_oserror *err2 = fs_keep_ptr (handle, ptr);
      if (!err)
	err = err2;
    }
  __pthread_enable_ints ();
  if (err)
    return __ul_seterr (err, EOPSYS);
  return done;
}

__off_t
__fslseek (struct __unixlib_fd * file_desc, __off_t lpos, int whence)
{
  if (file_desc->dflag & FILE_ISDIR)
    return 0; /* FIXME?: Should we call seekdir() ? */

  const _kernel_oserror *err;
  int handle = file_desc->devicehandle->handle.os;
  /* 2026: positions past the extent are only remembered (fs_set_ptr).  */
  if (whence == SEEK_SET)
    err = fs_set_ptr32 (handle, lpos);
  else if (whence == SEEK_CUR)
    {
      unsigned long fileptr;
      err = fs_get_ptr (handle, &fileptr);
      if (!err)
	{
	  __off_t old_lpos = lpos;
	  lpos += (__off_t) fileptr;
	  if (old_lpos)
	    err = fs_set_ptr32 (handle, lpos);
	}
    }
  else if (whence == SEEK_END)
    {
      __off_t extent;
      if ((err = SWI_OS_Args_GetExtent (handle, &extent)) == NULL)
	{
	  lpos += extent;
	  err = fs_set_ptr32 (handle, lpos);
	}
    }
  else
    return __set_errno (EINVAL);

  return !err ? lpos : __ul_seterr (err, EOPSYS);
}

/* 2026: RISC OS file pointers and extents are unsigned 32-bit values, so
   files can be up to 4GB-1 bytes.  __fslseek works with a signed 32-bit
   __off_t (2GB-1) and is unchanged for existing programs; this is the
   64-bit version for lseek64 (_FILE_OFFSET_BITS=64).  */
__off64_t
__fslseek64 (struct __unixlib_fd *file_desc, __off64_t lpos, int whence)
{
  if (file_desc->dflag & FILE_ISDIR)
    return 0; /* As __fslseek.  */

  const _kernel_oserror *err = NULL;
  int handle = file_desc->devicehandle->handle.os;
  __off_t base32 = 0;

  if (whence == SEEK_CUR)
    {
      unsigned long cur;
      err = fs_get_ptr (handle, &cur);
      base32 = (__off_t) cur;
    }
  else if (whence == SEEK_END)
    err = SWI_OS_Args_GetExtent (handle, &base32);
  else if (whence != SEEK_SET)
    return __set_errno (EINVAL);
  if (err)
    return __ul_seterr (err, EOPSYS);

  __off64_t pos = (__off64_t) (unsigned long) base32 + lpos;
  if (pos < 0)
    return __set_errno (EINVAL);
  if (pos > 0xFFFFFFFFLL)
    return __set_errno (EOVERFLOW);

  if (whence != SEEK_CUR || lpos != 0)
    {
      err = fs_set_ptr (handle, (unsigned long) pos);
      if (err)
	return __ul_seterr (err, EOPSYS);
    }
  return pos;
}

int
__fsstat (const char *ux_filename, struct stat *buf)
{
  return __fsstat_ino (ux_filename, buf, 1);
}

/* (P146) WANT_INO 0: st_ino is left 0, which saves a canonicalise
   (FSControl 37) and more; for access (), which doesn't use it.  */
int
__fsstat_ino (const char *ux_filename, struct stat *buf, int want_ino)
{
  if (buf == NULL)
    return __set_errno (EINVAL);

  /* When we have suffix swapping defined, the directory names are not
     suffix swapped so check first without suffix swapping if we can't
     find a directory.  */
  int riscosify_control, dir_suffix_check;
  if (((riscosify_control = __get_riscosify_control ())
       & __RISCOSIFY_NO_SUFFIX) == 0)
    {
      /* Suffix swapping is setup.  */
      __set_riscosify_control (riscosify_control | __RISCOSIFY_NO_SUFFIX);
      dir_suffix_check = 1;
    }
  else
    dir_suffix_check = 0;

  char filename[_POSIX_PATH_MAX];
  int objtype, load, exec, length, attr;
  int rtrn_get_attrs = __object_get_attrs (ux_filename, filename,
					   sizeof (filename), &objtype,
					   NULL, &load, &exec, &length, &attr);

  if (dir_suffix_check)
    {
      /* Restore suffix swapping status.  */
      __set_riscosify_control (riscosify_control);
    }

  if (rtrn_get_attrs)
    {
      /* (P146) Suffix swapping only changes a name whose leaf has a '.':
	 for any other the second try would ask about the same object.  */
      const char *leaf = strrchr (ux_filename, '/');
      leaf = leaf ? leaf + 1 : ux_filename;
      if (dir_suffix_check == 0
	  || strchr (leaf, '.') == NULL
	  || __object_get_attrs (ux_filename, filename, sizeof (filename),
				 &objtype, NULL, &load, &exec, &length,
				 &attr))
	return -1;
    }

  buf->st_ino = want_ino ? __get_file_ino (NULL, filename) : 0;

  return __stat (objtype, load, exec, length, attr, buf);
}

int
__fsfstat (int fd, struct stat *buf)
{
  const struct __unixlib_fd *file_desc = getfd (fd);

  char *buffer;
  if (file_desc->dflag & FILE_ISDIR)
    buffer = strdup (((DIR *) file_desc->devicehandle->handle.ptr)->dd_name_can);
  else
    buffer = __canonicalise_handle (file_desc->devicehandle->handle.os);

  if (buffer == NULL)
    return __set_errno (EBADF);

  /* Get vital file statistics.  */
  const _kernel_oserror *err;
  unsigned objtype, loadaddr, execaddr, objlen, attr;
  if ((err = SWI_OS_File_ReadCatInfo (buffer, &objtype, &loadaddr,
				      &execaddr, &objlen, &attr)) != NULL)
    {
      free (buffer);
      return __ul_seterr (err, EIO);
    }
  buf->st_ino = __get_file_ino (NULL, buffer);
  free (buffer);

  if (!(file_desc->dflag & FILE_ISDIR))
    {
      /* OS_File ReadCatInfo returns the allocated size of the file,
         but we want the current extent of the file */
      if ((err = SWI_OS_Args_GetExtent (file_desc->devicehandle->handle.os,
					(__off_t *)&objlen)) != NULL)
	return __ul_seterr (err, EIO);
    }

  return __stat (objtype, loadaddr, execaddr, objlen, attr, buf);
}

int
__fslstat (const char *ux_filename, struct stat *buf)
{
  if (buf == NULL)
    return __set_errno (EINVAL);

  /* When we have suffix swapping defined, the directory names are not
     suffix swapped so check first without suffix swapping if we can't
     find a directory.  */
  int riscosify_control, dir_suffix_check;
  if (((riscosify_control = __get_riscosify_control ())
       & __RISCOSIFY_NO_SUFFIX) == 0)
    {
      /* Suffix swapping is setup.  */
      __set_riscosify_control (riscosify_control | __RISCOSIFY_NO_SUFFIX);
      dir_suffix_check = 1;
    }
  else
    dir_suffix_check = 0;

  char filename[_POSIX_PATH_MAX];
  int objtype, load, exec, length, attr, ftype;
  int rtrn_get_attrs = __object_get_lattrs (ux_filename, filename,
					    sizeof (filename), &objtype,
					    &ftype, &load, &exec, &length, &attr);

  if (dir_suffix_check)
    {
      /* Restore suffix swapping status.  */
      __set_riscosify_control (riscosify_control);
    }

  if (rtrn_get_attrs)
    {
      if (dir_suffix_check == 0
	  || __object_get_lattrs (ux_filename, filename, sizeof (filename),
				  &objtype, &ftype, &load, &exec, &length,
				  &attr))
	return -1;
    }

  buf->st_ino = __get_file_ino (NULL, filename);

  __stat (objtype, load, exec, length, attr, buf);

#if __UNIXLIB_SYMLINKS
  if (ftype == SYMLINK_FILETYPE)
    {
      buf->st_mode &= ~S_IFMT;
      buf->st_mode |= S_IFLNK;
    }
#endif

  return 0;
}

__unixlib_handle_t
__pipeopen (struct __unixlib_fd *file_desc, const char *file, int mode)
{
  return __fsopen (file_desc, file, mode);
}

int
__pipeclose (struct __unixlib_fd *file_desc)
{
  return __fsclose (file_desc);
}

int
__piperead (struct __unixlib_fd *file_desc, void *data, int nbyte)
{
  return __fsread (file_desc, data, nbyte);
}

int
__pipewrite (struct __unixlib_fd *file_desc, const void *data, int nbyte)
{
  int handle = file_desc->devicehandle->handle.os;
  const _kernel_oserror *err;
  /* Read current file position.  */
  __off_t fileptr;
  if ((err = SWI_OS_Args_GetFilePtr (handle, &fileptr)) == NULL)
    {
      /* Read extent && set file pointer to end of file.  */
      __off_t extent;
      if ((err = SWI_OS_Args_GetExtent (handle, &extent)) == NULL
	  && (fileptr == extent
	      || (err = SWI_OS_Args_SetFilePtr (handle, extent)) == NULL))
	{
	  /* Write some more data to the "pipe" at the end of the file.  */
	  int write_err = __fswrite (file_desc, data, nbyte);
	  /* Restore the pointer to where we found it.  */
	  if ((err = SWI_OS_Args_SetFilePtr (handle, fileptr)) == NULL)
	    {
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
	      __ul_mwc_fd_event (1);	/* (P179) */
#endif
	      return write_err;
	    }
	}
    }
  return __ul_seterr (err, EPIPE);
}

/* 2026 (P99): FIONREAD on a pipe: the bytes between the read position
   and the end (the OpenJDK port's FileInputStream.available ()).
   Anything else as for other devices.  */
int
__pipeioctl (struct __unixlib_fd *file_desc, unsigned long request,
	     void *arg)
{
  if (request == FIONREAD)
    {
      if (arg == NULL)
	return __set_errno (EFAULT);
      int handle = file_desc->devicehandle->handle.os;
      const _kernel_oserror *err;
      __off_t pos, extent;
      if ((err = SWI_OS_Args_GetFilePtr (handle, &pos)) != NULL
	  || (err = SWI_OS_Args_GetExtent (handle, &extent)) != NULL)
	return __ul_seterr (err, EIO);
      *(int *) arg = extent > pos ? (int) (extent - pos) : 0;
      return 0;
    }
  return __nullioctl (file_desc, request, arg);
}

int
__pipeselect (struct __unixlib_fd *file_desc, int fd,
	      __fd_set * pread, __fd_set * pwrite, __fd_set * except)
{
  /* Return ready to write, no exceptional conditions.  Ready to read is a
     little more tricky.  Bascially, work out if there is any data ready.
     Start by assuming there is nothing to read.  */
  int to_read = 0;

  if (pread)
    {
      /* Read current file position.  */
      __off_t pos;
      if (!SWI_OS_Args_GetFilePtr (file_desc->devicehandle->handle.os, &pos))
	{
	  /* Read extent.  */
	  __off_t extent;
	  if (!SWI_OS_Args_GetExtent (file_desc->devicehandle->handle.os,
				      &extent)
              && pos != extent)
	    to_read = 1;
	  /* If file pointer != extent then there is still data to read.  */
	}

      /* If this is the only fd left open on the pipe then there is EOF
         to read */
      if (file_desc->devicehandle->refcount < 2)
	to_read = 1;

      if (to_read)
	FD_SET (fd, pread);
      else
	FD_CLR (fd, pread);
    }

  if (pwrite)
    FD_SET (fd, pwrite);
  if (except)
    FD_CLR (fd, except);

  /* This may not be correct, but it is consistent with Internet 5 select.  */
  return to_read + (pwrite ? 1 : 0);
}

__unixlib_handle_t
__nullopen (struct __unixlib_fd *file_desc, const char *file, int mode)
{
  return __handle_os (1);
}

int
__nullclose (struct __unixlib_fd *file_desc)
{
  return 0;
}

int
__nullread (struct __unixlib_fd *file_desc, void *data, int nbyte)
{
  return 0;
}

int
__nullwrite (struct __unixlib_fd *file_desc, const void *data, int nbyte)
{
  return nbyte;
}

__off_t
__nulllseek (struct __unixlib_fd * file_desc, __off_t lpos, int whence)
{
  return __set_errno (ESPIPE);
}

int
__nullioctl (struct __unixlib_fd *file_desc, unsigned long request, void *arg)
{
  switch (request)
    {
      case FIOASYNC:
        /* Set/Clear async I/O.  Do nothing */
        return 0;
    }

  return __set_errno (EINVAL);
}

int
__nullselect (struct __unixlib_fd *file_desc, int fd,
	      __fd_set * cread, __fd_set * cwrite, __fd_set * except)
{
  /* Return ready to read, ready to write, no execptional conditions.  */

  if (cread)
    FD_SET (fd, cread);
  if (cwrite)
    FD_SET (fd, cwrite);
  if (except)
    FD_CLR (fd, except);

  /* This may not be correct, but it is consistent with Internet 5 select.  */
  return (cread ? 1 : 0) + (cwrite ? 1 : 0);
}

int
__nullstat (const char *filename, struct stat *buf)
{
  buf->st_ino = 0;

  __stat (0, 0, 0, 0, 0, buf);

  buf->st_mode |= S_IRUSR | S_IWUSR;

  return 0;
}

int
__nullfstat (int fd, struct stat *buf)
{
  buf->st_ino = 0;

  __stat (0, 0, 0, 0, 0, buf);

  const struct __unixlib_fd *file_desc = getfd (fd);
  int fflag = file_desc->fflag;

  __mode_t mode = 0;
  if (fflag & O_RDONLY)
    mode |= S_IRUSR;
  if (fflag & O_WRONLY)
    mode |= S_IWUSR;
  if (fflag & O_PIPE)
    mode |= S_IFIFO;

  buf->st_mode |= mode;

  return 0;
}

__unixlib_handle_t
__sockopen (struct __unixlib_fd *file_desc, const char *file, int mode)
{
  return __handle_os (__set_errno (EOPNOTSUPP));
}

int
__sockclose (struct __unixlib_fd *file_desc)
{
  return _sclose (file_desc->devicehandle->handle.os);
}

int
__sockread (struct __unixlib_fd *file_desc, void *data, int nbyte)
{
  return _sread (file_desc->devicehandle->handle.os, data, nbyte);
}

int
__sockwrite (struct __unixlib_fd *file_desc, const void *data, int nbyte)
{
  return _swrite (file_desc->devicehandle->handle.os, data, nbyte);
}

int
__sockioctl (struct __unixlib_fd *file_desc, unsigned long request, void *arg)
{
  return _sioctl (file_desc->devicehandle->handle.os, request, arg);
}

int
__sockselect (struct __unixlib_fd *file_descriptor, int fd,
	      __fd_set * sread, __fd_set * swrite, __fd_set * except)
{
  /* Return 1,1,1 so that merge routine will copy in this socket's
     results.  */

  if (sread)
    FD_SET (fd, sread);
  if (swrite)
    FD_SET (fd, swrite);
  if (except)
    FD_SET (fd, except);

  /* None are `live' yet.  */
  return 0;
}

/* Implements /dev/zero */
int
__zeroread (struct __unixlib_fd *file_desc, void *data, int nbyte)
{
  memset (data, 0, nbyte);

  return nbyte;
}

/* Implements /dev/random, /dev/urandom */
__unixlib_handle_t
__randomopen (struct __unixlib_fd *file_desc, const char *file, int mode)
{
  int regs[10];

  /* Test for the existance of the CryptRandom module.  */
  if (__os_swi (CryptRandom_Stir, regs))
    {
      /* Try to load the module.  */
      const _kernel_oserror *err;
      if ((err = SWI_OS_CLI ("RMEnsure CryptRandom 0.12 RMLoad System:Modules.CryptRand")) != NULL
	  || (err = SWI_OS_CLI ("RMEnsure CryptRandom 0.12 Error 16_10F /dev/random support requires CryptRand 0.12 or newer")) != NULL)
	return __handle_os (__ul_seterr (err, EOPSYS));

      /* If still not available, then the open must fail.  */
      if ((err = __os_swi (CryptRandom_Stir, regs)) != NULL)
	return __handle_os (__ul_seterr (err, ENOENT));
    }

  return __handle_os (1);
}

int
__randomread (struct __unixlib_fd *file_desc, void *data, int nbyte)
{
  int regs[10];
  _kernel_oserror *err;

  regs[0] = __RA (data);
  regs[1] = nbyte;
  if ((err = __os_swi (CryptRandom_Block, regs)) != NULL)
    return __ul_seterr (err, EOPSYS);

  return nbyte;
}
