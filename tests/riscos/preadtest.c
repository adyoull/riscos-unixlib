/* Copyright (c) 2026 Andrew Youll.  */
/* preadtest: pread and pwrite (W41).  Reads and writes at an offset leave
   the file position alone, past the end gives 0, pwrite past the end
   fills the gap with zeros, pipes give ESPIPE, and threads reading at
   their own offsets while another reads sequentially all get the right
   bytes.  */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int bad;
static void check (const char *what, int ok)
{
  printf ("%-60s %s\n", what, ok ? "ok" : "FAIL");
  bad |= !ok;
}

#define SIZE 65536
static unsigned char want[SIZE];
static int fd;
static volatile int wrong[3];

static void *reader (void *arg)
{
  int n = (int) (long) arg;
  unsigned char buf[97];
  for (int i = 0; i < 4000; i++)
    {
      unsigned off = (unsigned) (i * 7919 + n * 131) % (SIZE - sizeof buf);
      if (pread (fd, buf, sizeof buf, off) != (ssize_t) sizeof buf
	  || memcmp (buf, want + off, sizeof buf))
	wrong[n]++;
    }
  return NULL;
}

int main (int argc, char **argv)
{
  const char *name = argc > 1 ? argv[1] : "/<Wimp$ScrapDir>/preadtest";
  unsigned char buf[64];
  for (int i = 0; i < SIZE; i++)
    want[i] = (unsigned char) (i * 37 + (i >> 8));
  fd = open (name, O_RDWR | O_CREAT | O_TRUNC, 0666);
  check ("open", fd >= 0);
  check ("write 64 KB", write (fd, want, SIZE) == SIZE);
  lseek (fd, 3, SEEK_SET);
  check ("pread 16 at 1000", pread (fd, buf, 16, 1000) == 16 && !memcmp (buf, want + 1000, 16));
  check ("position still 3", lseek (fd, 0, SEEK_CUR) == 3);
  check ("read after it reads at 3", read (fd, buf, 4) == 4 && !memcmp (buf, want + 3, 4));
  check ("pread at the end gives 0", pread (fd, buf, 16, SIZE) == 0);
  check ("pread across the end gives the rest", pread (fd, buf, 16, SIZE - 5) == 5);
  errno = 0;
  check ("pread at -1: EINVAL", pread (fd, buf, 4, -1) == -1 && errno == EINVAL);
  check ("pwrite 4 at 10", pwrite (fd, "ABCD", 4, 10) == 4);
  check ("position still 7", lseek (fd, 0, SEEK_CUR) == 7);
  check ("pread sees it", pread (fd, buf, 4, 10) == 4 && !memcmp (buf, "ABCD", 4));
  memcpy (want + 10, "ABCD", 4);
  check ("pwrite past the end", pwrite (fd, "Z", 1, SIZE + 100) == 1);
  {
    unsigned char gap[101];
    int zeros = pread (fd, gap, 101, SIZE) == 101;
    for (int i = 0; i < 100; i++)
      zeros &= gap[i] == 0;
    check ("gap filled with zeros, byte after it Z", zeros && gap[100] == 'Z');
  }
  check ("size now 64 KB + 101", lseek (fd, 0, SEEK_END) == SIZE + 101);
  {
    int p[2];
    errno = 0;
    check ("pipe: ESPIPE", pipe (p) == 0 && pread (p[0], buf, 1, 0) == -1 && errno == ESPIPE);
    close (p[0]);
    close (p[1]);
  }
  {
    pthread_t t[3];
    lseek (fd, 0, SEEK_SET);
    for (long i = 0; i < 3; i++)
      pthread_create (&t[i], NULL, reader, (void *) i);
    /* Meanwhile, sequential reads through the file position.  */
    int seqbad = 0;
    for (int round = 0; round < 40; round++)
      {
	lseek (fd, 0, SEEK_SET);
	for (int off = 0; off + 64 <= SIZE; off += 64)
	  if (read (fd, buf, 64) != 64 || memcmp (buf, want + off, 64))
	    seqbad++;
      }
    for (int i = 0; i < 3; i++)
      pthread_join (t[i], NULL);
    printf ("threads: wrong preads %d %d %d, wrong sequential reads %d\n",
	    wrong[0], wrong[1], wrong[2], seqbad);
    check ("3 threads' preads and a sequential reader all right",
	   !wrong[0] && !wrong[1] && !wrong[2] && !seqbad);
  }
  close (fd);
  remove (name);
  printf ("%s\n", bad ? "preadtest FAILED" : "preadtest PASSED");
  return bad;
}
