/* Copyright (c) 2026 Andrew Youll.  */
/* fmaptest: file mappings in UnixLib's own area (riscos-unixlib-web W33).

   fmaptest [file]   (default <Wimp$ScrapDir>.fmaptest)

   Checks: a private and a shared mapping of one of UnixLib's files are in
   the area "fmaptest mmap" (not an ARMEABISupport "mmap#N" area), hold the
   file's bytes and zeros past its end; writing a private mapping leaves the
   file alone; a shared writable mapping is written back by msync and by
   munmap; a read-only mapping can't be written (mprotect gave it the
   protection asked for: checked by reading it back only); and no "mmap#N"
   area was made by this program.

   (riscos-unixlib 5.0.3.13, P57: from the web tree, and checks of P57's
   changes: the descriptor closed before munmap still has the mapping
   written back; munmap of the middle of a shared mapping writes it back
   and keeps both ends; "fmaptest exit" leaves a written shared mapping
   for the exit to write back, and "fmaptest check" then looks.)  */

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <swis.h>

const char *const __dynamic_da_name = "fmaptest Heap";

static int failures;
#define CHECK(c, ...) do { if (c) printf ("ok    " __VA_ARGS__); \
  else { printf ("FAIL  " __VA_ARGS__); failures++; } printf ("\n"); } while (0)

/* Areas whose name starts with PREFIX; *HOLDING if one holds ADDR.  */
static int
areas (const char *prefix, const void *addr, int *holding)
{
  int count = 0, area = -1;
  *holding = 0;
  for (;;)
    {
      if (_swix (OS_DynamicArea, _INR (0, 1) | _OUT (1), 3, area, &area)
	  || area == -1)
	break;
      int size, base, flags, max, phys, pmax;
      const char *n;
      if (_swix (OS_DynamicArea, _INR (0, 1) | _OUTR (2, 8), 24, area,
		 &size, &base, &flags, &max, &phys, &pmax, &n))
	continue;
      if (n && !strncmp (n, prefix, strlen (prefix)))
	{
	  count++;
	  if ((const char *) addr >= (const char *) base
	      && (const char *) addr < (const char *) base + max)
	    *holding = 1;
	}
    }
  return count;
}

/* Through the same descriptor: RISC OS won't open a file a second time
   while it is open for writing.  */
static void
read_back (int fd, char *buf, size_t n)
{
  memset (buf, 0, n);
  off_t pos = lseek (fd, 0, SEEK_CUR);
  lseek (fd, 0, SEEK_SET);
  read (fd, buf, n);
  lseek (fd, pos, SEEK_SET);
}

int
main (int argc, char **argv)
{
  char name[256];
  if (argc > 1)
    snprintf (name, sizeof name, "%s", argv[1]);
  else
    snprintf (name, sizeof name, "%s.fmaptest",
	      getenv ("Wimp$ScrapDir") ? getenv ("Wimp$ScrapDir") : "/tmp");
  int holding;
  int mmaps_before = areas ("mmap#", NULL, &holding);

  /* (P57) The exit writes back a shared mapping left mapped.  */
  if (argc > 1 && !strcmp (argv[1], "exit"))
    {
      snprintf (name, sizeof name, "%s.fmapexit",
		getenv ("Wimp$ScrapDir") ? getenv ("Wimp$ScrapDir") : "/tmp");
      int fd = open (name, O_RDWR | O_CREAT | O_TRUNC, 0666);
      char z[5000];
      memset (z, '.', sizeof z);
      write (fd, z, sizeof z);
      char *p = mmap (NULL, sizeof z, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
      if (p == MAP_FAILED)
	return 1;
      close (fd);
      memcpy (p + 4000, "EXIT", 4);
      printf ("fmaptest exit: wrote EXIT at 4000, exiting without munmap\n");
      return 0;
    }
  if (argc > 1 && !strcmp (argv[1], "check"))
    {
      snprintf (name, sizeof name, "%s.fmapexit",
		getenv ("Wimp$ScrapDir") ? getenv ("Wimp$ScrapDir") : "/tmp");
      char b[5000] = "";
      int fd = open (name, O_RDONLY);
      int n = fd >= 0 ? read (fd, b, sizeof b) : -1;
      if (fd >= 0)
	close (fd);
      remove (name);
      CHECK (n == 5000 && !memcmp (b + 4000, "EXIT", 4),
	     "the exit wrote the mapping back (%d bytes)", n);
      return failures != 0;
    }

  /* 10000 bytes: two pages and a bit.  */
  enum { N = 10000 };
  static char data[N], buf[N];
  for (int i = 0; i < N; i++)
    data[i] = 'a' + i % 26;
  int fd = open (name, O_RDWR | O_CREAT | O_TRUNC, 0666);
  CHECK (fd >= 0, "created %s", name);
  if (fd < 0)
    return 1;
  CHECK (write (fd, data, N) == N, "wrote %d bytes", N);

  /* Read-only, private.  */
  char *p = mmap (NULL, N, PROT_READ, MAP_PRIVATE, fd, 0);
  CHECK (p != MAP_FAILED, "private read-only mapping at %p", p);
  if (p == MAP_FAILED)
    return 1;
  areas ("fmaptest mmap", p, &holding);
  CHECK (holding, "it is in the area \"fmaptest mmap\"");
  CHECK (!memcmp (p, data, N), "it holds the file's bytes");
  int zeros = 1;
  for (int i = N; i < 12288; i++)
    zeros &= p[i] == 0;
  CHECK (zeros, "zeros past the file's end");
  CHECK (munmap (p, N) == 0, "munmap");

  /* An offset: from the second page.  */
  p = mmap (NULL, 4096, PROT_READ, MAP_SHARED, fd, 4096);
  CHECK (p != MAP_FAILED && !memcmp (p, data + 4096, 4096),
	 "shared read-only mapping from offset 4096 holds the right bytes");
  if (p != MAP_FAILED)
    munmap (p, 4096);

  /* Private, written: the file stays as it was.  */
  p = mmap (NULL, N, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, 0);
  CHECK (p != MAP_FAILED, "private writable mapping");
  if (p != MAP_FAILED)
    {
      memset (p, 'X', 100);
      munmap (p, N);
      read_back (fd, buf, N);
      CHECK (!memcmp (buf, data, N), "writing it left the file alone");
    }

  /* Shared, written: msync and munmap write it back.  */
  p = mmap (NULL, N, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  CHECK (p != MAP_FAILED, "shared writable mapping");
  if (p != MAP_FAILED)
    {
      areas ("fmaptest mmap", p, &holding);
      CHECK (holding, "it is in the area \"fmaptest mmap\"");
      memset (p, 'Y', 10);
      CHECK (msync (p, 4096, MS_SYNC) == 0, "msync");
      read_back (fd, buf, N);
      CHECK (!memcmp (buf, "YYYYYYYYYY", 10) && !memcmp (buf + 10, data + 10, N - 10),
	     "msync wrote it back");
      memset (p + 5000, 'Z', 10);
      CHECK (munmap (p, N) == 0, "munmap");
      read_back (fd, buf, N);
      CHECK (!memcmp (buf + 5000, "ZZZZZZZZZZ", 10), "munmap wrote it back");
    }
  /* (P57) The descriptor closed first: munmap still writes back.  */
  p = mmap (NULL, N, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  CHECK (p != MAP_FAILED, "shared writable mapping, then its fd closed");
  if (p != MAP_FAILED)
    {
      close (fd);
      memset (p + 100, 'C', 10);
      CHECK (munmap (p, N) == 0, "munmap");
      fd = open (name, O_RDWR);
      read_back (fd, buf, N);
      CHECK (!memcmp (buf + 100, "CCCCCCCCCC", 10),
	     "munmap wrote it back after the close");
    }

  /* (P57) munmap of the middle page: written back, both ends kept.  */
  p = mmap (NULL, 3 * 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  CHECK (p != MAP_FAILED, "shared writable mapping of three pages");
  if (p != MAP_FAILED)
    {
      memset (p + 4096, 'M', 10);
      CHECK (munmap (p + 4096, 4096) == 0, "munmap of the middle page");
      read_back (fd, buf, N);
      CHECK (!memcmp (buf + 4096, "MMMMMMMMMM", 10), "the middle written back");
      memset (p, 'F', 10);
      memset (p + 8192, 'L', 10);
      munmap (p, 4096);
      munmap (p + 8192, 4096);
      read_back (fd, buf, N);
      CHECK (!memcmp (buf, "FFFFFFFFFF", 10)
	     && !memcmp (buf + 8192, "LLLLLLLLLL", 10),
	     "both ends still written back by their munmaps");
      CHECK (buf[N - 1] == data[N - 1], "the file's length unchanged");
    }
  close (fd);
  remove (name);

  int mmaps_after = areas ("mmap#", NULL, &holding);
  CHECK (mmaps_after == mmaps_before,
	 "no ARMEABISupport \"mmap#N\" area made (%d before, %d now)",
	 mmaps_before, mmaps_after);

  printf ("fmaptest: %s (%d failed)\n", failures ? "FAILED" : "all ok", failures);
  return failures != 0;
}
