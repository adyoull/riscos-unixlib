/* Copyright (c) 2026 Andrew Youll.  */
/* Host test for stdio/fread.c and stdio/fwrite.c (2026, C4): after a
   short read () or write (), the next one continues after the bytes
   already transferred.  (A write () that takes nothing still loops, as
   before: that is left alone, see MODIFICATIONS.md C4.)
   Before, a short read stored the rest over the bytes it had (right count,
   wrong data) and a short write wrote the same bytes again.  */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <internal/unix.h>

struct ul_global __ul_global;
int __set_errno (int e) { (void) e; return -1; }
int __validfp (FILE *f) { (void) f; return 1; }
int __flslbbuf (void) { return 0; }
static int flushes;
int __flsbuf (int c, FILE *f) { (void) c; flushes++; f->o_ptr = f->o_base; f->o_cnt = 16; return 0; }

static int failures, checks;
#define CHECK(c) do { checks++; if (!(c)) { failures++; \
  printf ("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

/* A "device" that transfers at most CHUNK bytes per call.  */
static unsigned char src[100], dst[100];
static size_t src_pos, dst_pos, chunk;
static int writes, reads;

ssize_t read (int fd, void *buf, size_t n)
{
  (void) fd;
  reads++;
  if (n > chunk) n = chunk;
  if (n > sizeof src - src_pos) n = sizeof src - src_pos;
  memcpy (buf, src + src_pos, n);
  src_pos += n;
  return n;
}

ssize_t write (int fd, const void *buf, size_t n)
{
  (void) fd;
  if (++writes > 50)
    return -1;			/* stop a runaway loop */
  if (n > chunk) n = chunk;
  memcpy (dst + dst_pos, buf, n);
  dst_pos += n;
  return n;
}

int isatty (int fd) { (void) fd; return 0; }

int main (void)
{
  FILE f;
  unsigned char buf[100];
  size_t i;

  for (i = 0; i < sizeof src; i++)
    src[i] = (unsigned char) i;

  /* Unbuffered read, 30 bytes per read ().  */
  memset (&f, 0, sizeof f);
  f.__mode.__bits.__read = 1;
  chunk = 30; src_pos = 0;
  memset (buf, 0xEE, sizeof buf);
  CHECK (fread (buf, 1, 100, &f) == 100);
  CHECK (memcmp (buf, src, 100) == 0);
  CHECK (f.__offset == 100);

  /* Unbuffered write, 30 bytes per write ().  */
  memset (&f, 0, sizeof f);
  f.__mode.__bits.__write = 1;
  f.fd = 3;
  dst_pos = 0; writes = 0; memset (dst, 0, sizeof dst);
  CHECK (fwrite (src, 1, 100, &f) == 100);
  CHECK (memcmp (dst, src, 100) == 0);

  /* Buffered stream, direct write of a block bigger than the buffer.  */
  unsigned char obuf[16];
  memset (&f, 0, sizeof f);
  f.__mode.__bits.__write = 1;
  f.fd = 3; f.o_base = f.o_ptr = obuf; f.o_cnt = sizeof obuf;
  dst_pos = 0; writes = 0; memset (dst, 0, sizeof dst);
  CHECK (fwrite (src, 1, 100, &f) == 100);
  CHECK (memcmp (dst, src, 100) == 0);

  /* 2026 (P34): a buffered read-only stream refills its 16-byte buffer
     for small freads: 100 bytes in 5-byte pieces is 7 read () calls (6
     full ones, then the one that finds the end), not 20; the data and
     the position (__offset - i_cnt, as fgetpos) stay right.  */
  unsigned char ibuf[16];
  memset (&f, 0, sizeof f);
  f.__mode.__bits.__read = 1;
  f.i_base = f.i_ptr = ibuf; f.__bufsize = sizeof ibuf;
  chunk = 1000; src_pos = 0; reads = 0;
  memset (buf, 0xEE, sizeof buf);
  int ok = 1;
  for (i = 0; i < 20; i++)
    {
      if (fread (buf + 5 * i, 1, 5, &f) != 5)
	ok = 0;
      if ((size_t) (f.__offset - f.i_cnt) != 5 * (i + 1))
	ok = 0;
    }
  CHECK (ok);
  CHECK (memcmp (buf, src, 100) == 0);
  CHECK (reads == 7);
  CHECK (!f.__eof);
  CHECK (fread (buf, 1, 5, &f) == 0 && f.__eof);

  /* A short last refill: 30 bytes asked in 3 pieces of 10 near the end.  */
  memset (&f, 0, sizeof f);
  f.__mode.__bits.__read = 1;
  f.i_base = f.i_ptr = ibuf; f.__bufsize = sizeof ibuf;
  chunk = 1000; src_pos = 90;
  CHECK (fread (buf, 1, 10, &f) == 10 && memcmp (buf, src + 90, 10) == 0);
  CHECK (fread (buf, 1, 10, &f) == 0 && f.__eof);

  /* A request as big as the buffer goes straight to the file.  */
  memset (&f, 0, sizeof f);
  f.__mode.__bits.__read = 1;
  f.i_base = f.i_ptr = ibuf; f.__bufsize = sizeof ibuf;
  chunk = 1000; src_pos = 0; reads = 0;
  CHECK (fread (buf, 1, 50, &f) == 50 && memcmp (buf, src, 50) == 0);
  CHECK (reads == 1 && f.i_cnt == 0 && f.__offset == 50);

  /* A read/write stream keeps the direct read.  */
  memset (&f, 0, sizeof f);
  f.__mode.__bits.__read = 1; f.__mode.__bits.__write = 1;
  f.i_base = f.i_ptr = ibuf; f.__bufsize = sizeof ibuf;
  chunk = 1000; src_pos = 0; reads = 0;
  CHECK (fread (buf, 1, 5, &f) == 5 && memcmp (buf, src, 5) == 0);
  CHECK (reads == 1 && f.i_cnt == 0 && f.__offset == 5);

  /* A device giving 3 bytes at a time: refills take what comes.  */
  memset (&f, 0, sizeof f);
  f.__mode.__bits.__read = 1;
  f.i_base = f.i_ptr = ibuf; f.__bufsize = sizeof ibuf;
  chunk = 3; src_pos = 0;
  memset (buf, 0xEE, sizeof buf);
  CHECK (fread (buf, 1, 10, &f) == 10 && memcmp (buf, src, 10) == 0);
  CHECK ((size_t) (f.__offset - f.i_cnt) == 10);

  /* 2026 (P35): a line ending in \n flushes only a line buffered stream
     or a standard stream (descriptors 0-2), not a fully buffered file.  */
  unsigned char ob2[16];
  memset (&f, 0, sizeof f);
  f.__mode.__bits.__write = 1;
  f.fd = 5; f.o_base = f.o_ptr = ob2; f.o_cnt = sizeof ob2;
  flushes = 0;
  CHECK (fwrite ("ab\n", 1, 3, &f) == 3 && fwrite ("cd\n", 1, 3, &f) == 3);
  CHECK (flushes == 0 && f.o_ptr - ob2 == 6 && memcmp (ob2, "ab\ncd\n", 6) == 0);
  memset (&f, 0, sizeof f);
  f.__mode.__bits.__write = 1; f.__linebuf = 1;
  f.fd = 5; f.o_base = f.o_ptr = ob2; f.o_cnt = sizeof ob2;
  flushes = 0;
  CHECK (fwrite ("ab\n", 1, 3, &f) == 3 && flushes == 1);
  memset (&f, 0, sizeof f);
  f.__mode.__bits.__write = 1;
  f.fd = 1; f.o_base = f.o_ptr = ob2; f.o_cnt = sizeof ob2;
  flushes = 0;
  CHECK (fwrite ("ab\n", 1, 3, &f) == 3 && flushes == 1);

  printf ("stdio: %d checks, %d failed\n", checks, failures);
  return failures != 0;
}
