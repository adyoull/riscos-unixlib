/* Copyright (c) 2026 Andrew Youll.  */
/* stoptest: Alt+Break's "Stop" on a busy UnixLib program (P59, from
   riscos-unixlib-web W47's test, by Andrew Youll).

   The Wimp's Watchdog stops the current task with OS_Exit, from a
   callback, so UnixLib's exit handler is entered with whichever thread
   was running stopped at any point.  It used to call exit (EXIT_FAILURE):
   the atexit functions, static destructors and stdio flush then ran on the
   4 KB signal handler stack with the other threads still running, and a
   big program (a web browser) hung the desktop or crashed.  Now the
   program ends as SIGKILL would: threads stopped, no atexit functions, no
   stdio flush; only UnixLib's own releases.

   "stoptest" is a Wimp task ("StopTest") that takes the machine for up to
   30 s without polling the Wimp, while 3 threads use the heap, one a
   stdio stream, one makes and drops anonymous mappings and writes to a
   shared file mapping (P54, P57), and one holds a mutex for ever.  Its
   atexit function needs 16 KB of stack (more than the signal handler
   stack) and takes the mutex.  Press Alt+Break while the desktop is
   stuck, and choose Stop: the desktop must come back at once.

   "stoptest check" then: <UST$Dir>.stopout must still say RUNNING (the
   atexit function writes FAIL; a run that wasn't stopped writes NOT
   TESTED), no dynamic area of StopTest's may be left, and the shared file
   mapping must have been written back on the way out.

   (The web tree's version checks the way out with W35's
   __unixlib_at_any_exit, which isn't in this tree, and maps shared memory
   too.)  */

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <kernel.h>
#include <swis.h>
#include <unixlib/local.h>

#define HOG_SECONDS 30

static char result_path[256];
static volatile int atexit_ran, timed_out;
static volatile unsigned long allocs, lines;
static pthread_mutex_t held = PTHREAD_MUTEX_INITIALIZER;
static FILE *junk;

/* With the file SWIs only: this runs after a stop.  */
static void
write_result (const char *text)
{
  int fh = 0;

  if (result_path[0] == '\0'
      || _swix (OS_Find, _INR (0, 1) | _OUT (0), 0x83, result_path, &fh)
      || fh == 0)
    return;
  _swix (OS_GBPB, _INR (0, 3), 2, fh, text, (int) strlen (text));
  _swix (OS_Find, _INR (0, 1), 0, fh);
}

/* Must not run after a stop.  The 16 KB array is more than the signal
   handler stack the old way ran this on.  */
static void
atexit_fn (void)
{
  volatile char big[16384];

  atexit_ran = 1;
  memset ((char *) big, 1, sizeof (big));
  if (!timed_out && pthread_mutex_trylock (&held) != 0)
    write_result ("FAIL: the atexit function ran, and the mutex another"
		  " thread holds was taken\n");
}

static void *
heap_worker (void *arg)
{
  unsigned seed = (unsigned) (int) arg;

  for (;;)
    {
      static volatile double f;
      f = f * 0.5 + (double) seed;	/* each thread's VFP context in use */
      seed = seed * 1103515245u + 12345u;
      size_t n = 16 + (seed >> 16) % 20000;
      unsigned char *p = malloc (n);
      if (p != NULL)
	{
	  p[0] = 0xA5;
	  p[n - 1] = 0x5A;
	  free (p);
	  allocs++;
	}
    }
  return NULL;
}

static void *
stdio_worker (void *arg)
{
  (void) arg;
  for (;;)
    {
      if (junk != NULL)
	fprintf (junk, "line %lu of the stdio thread\n", lines);
      lines++;
    }
  return NULL;
}

/* Anonymous mappings made and dropped without stopping (P54), and a
   shared mapping of a file (P57) written all the time: the way out must
   write it back.  */
static char map_path[256];
static void *
map_worker (void *arg)
{
  (void) arg;
  void *keep = mmap (NULL, 4 << 20, PROT_READ | PROT_WRITE,
		     MAP_PRIVATE | MAP_ANON, -1, 0);
  if (keep != MAP_FAILED)
    memset (keep, 0x11, 4 << 20);
  char *fm = MAP_FAILED;
  if (map_path[0])
    {
      int fd = open (map_path, O_RDWR | O_CREAT | O_TRUNC, 0666);
      if (fd >= 0 && ftruncate (fd, 8192) == 0)
	fm = mmap (NULL, 8192, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
      if (fd >= 0)
	close (fd);
    }
  for (unsigned n = 0;; n++)
    {
      if (fm != MAP_FAILED)
	snprintf (fm + 4096, 64, "STOPMAP %u", n);
      size_t len = (size_t) (1 + n % 64) * 4096;
      void *a = mmap (NULL, len * 4, PROT_READ | PROT_WRITE,
		      MAP_PRIVATE | MAP_ANON, -1, 0);
      if (a != MAP_FAILED)
	{
	  ((char *) a)[0] = 1;
	  ((char *) a)[len * 4 - 1] = 2;
	  if (n % 7)
	    munmap (a, len * 4);
	}
    }
  return NULL;
}

/* "stoptest check": what the stop left.  */
static int
check (const char *dir)
{
  char path[256], buf[200] = "";
  int bad = 0;
  snprintf (path, sizeof path, "%s.stopout", dir);
  int sfd = open (__unixify_std (path, NULL, 0, 0), O_RDONLY);
  if (sfd >= 0)
    {
      int n = read (sfd, buf, sizeof buf - 1);
      buf[n > 0 ? n : 0] = '\0';
      close (sfd);
    }
  printf ("stopout: %s", buf[0] ? buf : "(none)\n");
  if (strncmp (buf, "RUNNING", 7) != 0)
    bad++;
  /* This program's own areas have the same names: those holding a
     block of its heap and a mapping of its own are left out.  */
  char *mine = malloc (16);
  char *mmine = mmap (NULL, 4096, PROT_READ | PROT_WRITE,
		      MAP_PRIVATE | MAP_ANON, -1, 0);
  int left = 0, area = -1;
  for (;;)
    {
      if (_swix (OS_DynamicArea, _INR (0, 1) | _OUT (1), 3, area, &area)
	  || area == -1)
	break;
      const char *n = NULL;
      char *base = NULL;
      unsigned max = 0;
      if (_swix (OS_DynamicArea, _INR (0, 1) | _OUT (3) | _OUT (5) | _OUT (8),
		 2, area, &base, &max, &n) == NULL
	  && n && strncmp (n, "StopTest", 8) == 0
	  && !(mine >= base && mine < base + max)
	  && !(mmine >= base && mmine < base + max))
	{
	  printf ("left: area %d \"%s\"\n", area, n);
	  left++;
	}
    }
  printf ("StopTest areas left: %d\n", left);
  bad += left != 0;
  snprintf (path, sizeof path, "%s.stopmap", dir);
  char m[64] = "";
  int fd = open (__unixify_std (path, NULL, 0, 0), O_RDONLY);
  if (fd >= 0)
    {
      pread (fd, m, sizeof m - 1, 4096);
      close (fd);
    }
  printf ("stopmap at 4096: \"%s\"\n", m);
  if (strncmp (m, "STOPMAP ", 8) != 0)
    bad++;
  printf ("%s\n", bad ? "FAIL" : "PASS");
  return bad != 0;
}

static void *
holder (void *arg)
{
  (void) arg;
  pthread_mutex_lock (&held);
  for (;;)
    ;
  return NULL;
}

const char *const __dynamic_da_name = "StopTest Heap";

int
main (int argc, char **argv)
{
  const char *dir = getenv ("UST$Dir");
  int task = 0, block[64];

  if (argc > 1 && strcmp (argv[1], "check") == 0)
    return dir ? check (dir) : 1;

  if (dir != NULL && strlen (dir) < sizeof (result_path) - 10)
    {
      strcpy (result_path, dir);
      strcat (result_path, ".stopout");
    }
  write_result ("RUNNING: StopTest started, and hasn't ended yet\n");
  if (atexit (atexit_fn) != 0)
    {
      write_result ("FAIL: couldn't register the exit functions\n");
      return 1;
    }

  if (dir != NULL)
    {
      char junk_path[256];
      snprintf (junk_path, sizeof (junk_path), "%s.stopjunk", dir);
      junk = fopen (__unixify_std (junk_path, NULL, 0, 0), "w");
      char mp[256];
      snprintf (mp, sizeof mp, "%s.stopmap", dir);
      snprintf (map_path, sizeof map_path, "%s",
		__unixify_std (mp, NULL, 0, 0));
    }

  if (_swix (Wimp_Initialise, _INR (0, 3) | _OUT (1), 310, 0x4B534154,
	     "StopTest", 0, &task))
    {
      write_result ("FAIL: Wimp_Initialise\n");
      return 1;
    }

  pthread_t t;
  for (int i = 0; i < 3; i++)
    pthread_create (&t, NULL, heap_worker, (void *) (i + 1));
  pthread_create (&t, NULL, stdio_worker, NULL);
  pthread_create (&t, NULL, map_worker, NULL);
  pthread_create (&t, NULL, holder, NULL);

  /* A few polls, so the desktop is drawn; then no more until the end.  */
  for (int i = 0; i < 20; i++)
    {
      int reason = 0;
      _swix (Wimp_Poll, _INR (0, 1) | _OUT (0), 0, block, &reason);
    }

  clock_t end = clock () + HOG_SECONDS * CLOCKS_PER_SEC;
  volatile unsigned long spins = 0;
  while (clock () < end)
    spins++;

  timed_out = 1;
  write_result ("NOT TESTED: no Alt+Break came in 30 s; StopTest ended"
		" by itself\n");
  _swix (Wimp_CloseDown, _INR (0, 1), task, 0x4B534154);
  exit (0);
}
