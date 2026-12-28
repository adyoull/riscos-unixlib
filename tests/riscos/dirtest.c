/* Copyright (c) 2026 Andrew Youll.  */
/* readdir, telldir, seekdir and rewinddir on the drive of the current
   directory (P189, from fheroes2: a directory on Fat32FS was listed as
   empty).  Makes a directory "ULDirTest" with 300 files here, lists it, and
   deletes it.  Prints OS_GBPB 10's offsets too: how this filing system
   counts.  An argument: another directory to make it in (Unix name).  */
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <swis.h>
#include <unistd.h>

#define N 300
static int bad;
#define CHECK(c, ...) do { int ok_ = (c); printf ("%s", ok_ ? "ok    " : "FAIL  "); \
  printf (__VA_ARGS__); printf ("\n"); bad += !ok_; } while (0)

static void
file_name (char *b, int i)
{
  /* Short and long names mixed: a long one takes more room on FAT.  */
  if (i % 3)
    sprintf (b, "f%03d", i);
  else
    sprintf (b, "f%03d_with_a_name_too_long_for_eight_and_three", i);
}

static int
list (DIR *d, char *seen, long *pos)
{
  struct dirent *e;
  int n = 0;
  memset (seen, 0, N);
  for (;;)
    {
      long p = telldir (d);
      if ((e = readdir (d)) == NULL)
	return n;
      int i;
      char want[80];
      if (sscanf (e->d_name, "f%3d", &i) != 1 || i < 0 || i >= N)
	continue;
      file_name (want, i);
      if (strcmp (e->d_name, want) == 0 && !seen[i])
	{
	  seen[i] = 1;
	  if (pos)
	    pos[i] = p;
	  n++;
	}
    }
}

int
main (int argc, char **argv)
{
  char dir[300], name[400], leaf[80], seen[N];
  static long pos[N];
  snprintf (dir, sizeof dir, "%s%sULDirTest", argc > 1 ? argv[1] : "",
	    argc > 1 ? "/" : "");
  if (mkdir (dir, 0777) != 0 && errno != EEXIST)
    {
      printf ("can't make %s: %s\nFAIL\n", dir, strerror (errno));
      return 1;
    }
  for (int i = 0; i < N; i++)
    {
      file_name (leaf, i);
      snprintf (name, sizeof name, "%s/%s", dir, leaf);
      FILE *f = fopen (name, "w");
      if (f == NULL)
	{
	  printf ("can't make %s: %s\n", name, strerror (errno));
	  bad++;
	  break;
	}
      fclose (f);
    }

  char ro[400];
  static char buf[2048];
  if (argc > 1)
    snprintf (ro, sizeof ro, "(not shown for another directory)");
  else
    {
      int off = 0, calls = 0, unit = 1;
      printf ("OS_GBPB 10: ");
      do
	{
	  int from = off, n = 0;
	  if (_swix (OS_GBPB, _INR (0, 6) | _OUTR (3, 4), 10, "ULDirTest", buf,
		     1000, off, sizeof buf, 0, &n, &off))
	    {
	      printf ("an error");
	      break;
	    }
	  if (calls++ < 6)
	    printf ("%d read, next %d; ", n, off);
	  if (off != -1 && off != from + n)
	    unit = 0;
	}
      while (off != -1 && calls < 2000);
      printf ("%d calls: offsets %s\n", calls,
	      unit ? "count the entries" : "DON'T count the entries");
    }

  DIR *d = opendir (dir);
  CHECK (d != NULL, "opendir");
  if (d != NULL)
    {
      int n = list (d, seen, pos);
      CHECK (n == N, "readdir: %d of %d files", n, N);
      rewinddir (d);
      n = list (d, seen, NULL);
      CHECK (n == N, "after rewinddir: %d of %d files", n, N);
      int right = 0;
      for (int k = 0; k < 20; k++)
	{
	  int i = (k * 137 + 5) % N;
	  char want[80];
	  file_name (want, i);
	  seekdir (d, pos[i]);
	  struct dirent *e = readdir (d);
	  right += e != NULL && strcmp (e->d_name, want) == 0;
	}
      CHECK (right == 20, "seekdir: %d of 20 places right", right);
      CHECK (closedir (d) == 0, "closedir");
    }
  for (int i = 0; i < N; i++)
    {
      file_name (leaf, i);
      snprintf (name, sizeof name, "%s/%s", dir, leaf);
      unlink (name);
    }
  CHECK (rmdir (dir) == 0, "the test's directory deleted");
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad != 0;
}
