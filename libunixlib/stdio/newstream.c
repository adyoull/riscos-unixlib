/* UnixLib low-level stream implementation.
   Copyright 2001-2013 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <swis.h>

#include <pthread.h>
#include <internal/unix.h>

/* Invalidate a stream.  */
void
__invalidate (FILE *stream)
{
  PTHREAD_UNSAFE

  FILE *next = stream->next;
  memset((void *) stream, 0, sizeof(FILE));
  stream->next = next;
}

/* Make a new stream.  */
FILE *
__newstream (void)
{
  PTHREAD_UNSAFE

  FILE *stream = __iob_head;
  /* Look for a previously created stream that is now
     finished with.  */
  while (stream && stream->__magic == _IOMAGIC)
    stream = stream->next;

  if (stream == NULL)
    {
      /* None to reuse, so create a new one and place it
         at the head of the list.  */
      stream = (FILE *) malloc (sizeof (FILE));
      if (stream == NULL)
	return NULL;
      stream->next = __iob_head;
      __iob_head = stream;
    }

  __invalidate (stream);
  stream->__magic = _IOMAGIC;

  return stream;
}

/* 2026 (P34): the buffer size for file streams, read once.  */
static size_t
stdio_file_bufsize (void)
{
  static size_t size;
  if (size == 0)
    {
      char v[16];
      int len = 0;
      size_t n = 65536;
      if (_swix (OS_ReadVarVal, _INR(0,4) | _OUT(2), "UnixLib$StdioBuf",
		 v, sizeof (v) - 1, 0, 3, &len) == NULL
	  && len > 0 && len < (int) sizeof (v))
	{
	  v[len] = '\0';
	  unsigned long u = strtoul (v, NULL, 0);
	  if (u >= 512 && u <= 1048576)
	    n = u;
	}
      size = n;
    }
  return size;
}

FILE *
__stream_init (int fd, FILE *stream)
{
  PTHREAD_UNSAFE

  /* Set the magic word for this FILE struct.  */
  stream->__magic = _IOMAGIC;
  stream->fd = fd;

#ifdef DEBUG
  debug_printf ("-- __stream_init(): fd = %x\n", fd);
#endif

  /* By default a stream is opened with no buffers.  */
  stream->__iuserbuf = stream->__ouserbuf = 1;

  if (ispipe (stream->fd))
    stream->__ispipe = 1;
  else if (isatty (stream->fd)) /* Line buffering for tty.  */
    setvbuf (stream, NULL, _IOLBF, BUFSIZ);
  else
    {
      /* Set input/output buffering for the stream.  2026 (P34): 64 KB
	 for files rather than BUFSIZ (4 KB): one OS_GBPB per 64 KB, which
	 matters most for threads on other cores (MWC), whose SWIs are
	 forwarded to core 0 (Multicore, 5 Dec).  UnixLib$StdioBuf sets the
	 size (bytes, 512 to 1 MB).  Falls back to BUFSIZ if the memory
	 isn't there.  */
      if (setvbuf (stream, NULL, _IOFBF, stdio_file_bufsize ()) != 0)
	{
	  setvbuf (stream, NULL, _IONBF, 0);	/* frees what it got */
	  setvbuf (stream, NULL, _IOFBF, BUFSIZ);
	}
    }

  return stream;
}

/* Dissect the given mode string into an __io_mode.
   We have an invalid mode description when both __io_mode::__bits::__read and
   __io_mode::__bits::__write are unset.  */
__io_mode
__getmode (const char *mode)
{
  __io_mode m = { .__allbits = 0 };

  if (*mode == 'a')
    m.__bits.__write = m.__bits.__create = m.__bits.__append = 1;
  else if (*mode == 'w')
    m.__bits.__write = m.__bits.__create = m.__bits.__truncate = 1;
  else if (*mode == 'r')
    m.__bits.__read = 1;
  else
    return m;
  ++mode;

  /* Check on '+', '+b', 'b' or 'b+'.  Any other remaining set of mode
     descriptions are silently ignored.  */
  if (*mode == '+' || (*mode == 'b' && mode[1] == '+'))
    m.__bits.__read = m.__bits.__write = 1;
  if (*mode == 'b' || (*mode == '+' && mode[1] == 'b'))
    m.__bits.__binary = 1;

  return m;
}
