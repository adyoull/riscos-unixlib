/* UnixLib fread() implementation.
   Copyright 2000-2011 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/types.h>

#include <pthread.h>
#include <internal/unix.h>

/* Return number of objects read.  */
size_t
fread (void *data, size_t size, size_t count, FILE *stream)
{
  PTHREAD_UNSAFE

  /* Check for any errors.  */
  if (!__validfp (stream))
    {
      (void) __set_errno (EINVAL);
      return 0;
    }

  if (!stream->__mode.__bits.__read)
    stream->__error = 1;

  if (feof (stream) || ferror (stream))
    return 0;

  size_t to_read = size * count;
  if (to_read == 0)
    return 0;

  /* When we have possibly unflushed data in one of our line buffered streams
     and we're reading from a tty attached stream, flush all those streams.  */
  if (__ul_global.fls_lbstm_on_rd && isatty (fileno (stream)) && __flslbbuf ())
    return 0;

  /* If we don't do this ungetc() followed by fread() screws up.  */
  if (stream->__pushedback == 1)
    {
      stream->__pushedback = 0;
      stream->i_cnt = stream->__pushedi_cnt;

      *(char *)data = stream->__pushedchar;
      data = (void *)((char *)data + 1);
      to_read--;
    }

  if (stream->i_base != NULL)
    {
      /* Optimisations appropriate for a buffered file.  */

      /* Take the first set of data out of the file buffer.  */
      size_t bytes = (to_read > stream->i_cnt) ? stream->i_cnt : to_read;
      memcpy (data, stream->i_ptr, bytes);
      data = (void *)((char *)data + bytes);

      /* Increment the file pointers. */
      stream->i_cnt -= bytes;
      stream->i_ptr += bytes;
      to_read -= bytes;
    }

  if (stream->__string_istream)
    {
      if (to_read)
	stream->__eof = 1;
    }
  else
    {
      /* 2026 (P34): a read-only buffered stream refills its buffer for a
	 request smaller than the buffer, as glibc does, instead of reading
	 just that much from the file: one read () per buffer, not one per
	 fread ().  libjpeg's 4 KB freads and libpng's 4 to 8 byte ones each
	 made an OS_GBPB, which from a thread on another core (MWC) is a
	 forwarded SWI (Multicore, after Lumen's MWC stage 1, 5 Dec).  Not
	 for read/write streams: fgetpos () there doesn't count what is left
	 in the read buffer.  */
      while (to_read && stream->i_base != NULL && stream->__bufsize > 0
	     && to_read < stream->__bufsize && !stream->__mode.__bits.__write)
	{
	  ssize_t got = read (stream->fd, stream->i_base, stream->__bufsize);
	  if (got <= 0)
	    {
	      if (got == 0)
		stream->__eof = 1;
	      else
		stream->__error = 1;
	      stream->i_cnt = 0;
	      stream->i_ptr = stream->i_base;
	      break;
	    }
	  stream->__offset += got;
	  size_t bytes = (to_read > (size_t) got) ? (size_t) got : to_read;
	  memcpy (data, stream->i_base, bytes);
	  data = (void *)((char *)data + bytes);
	  stream->i_ptr = stream->i_base + bytes;
	  stream->i_cnt = got - bytes;
	  to_read -= bytes;
	}
      while (to_read && !stream->__eof && !stream->__error)
	{
	  /* Read the rest of the data straight from the file.  */
	  ssize_t bytes = read (stream->fd, data, to_read);
	  if (bytes == 0)
	    {
	      /* Reading non-zero number of bytes and actually getting
		 zero bytes means having reached EOF.  */
	      stream->__eof = 1;
	      break;
	    }
	  else if (bytes == -1)
	    {
	      stream->__error = 1;
	      break;
	    }
	  else
	    {
	      to_read -= bytes;
	      /* 2026: a short read continues after the bytes it got; it used
		 to read the rest over them (the count was right, the data
		 wasn't).  Rob Heaton (riscos-gcc16, his report 09).  */
	      data = (void *)((char *)data + bytes);
	      /* Fix the file offset pointer.  */
	      stream->__offset += bytes;
	    }
	}
    }

  /* Return the number of objects actually read.  */
  return to_read ? count - (to_read + size - 1) / size : count;
}
strong_alias (fread, fread_unlocked)
