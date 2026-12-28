/* Copyright (c) 2026 Andrew Youll.  */
/* gnuxtest: P65-P68, the functions added for the GNU Octave port
   (8 Dec 2026).  Each check prints "ok" or "WRONG"; PASS at the end if
   none were wrong.
   - <stdio_ext.h> (P65) on a "w+" file: pending output, reading and
     writing state, read-ahead (an ungetc'd character included),
     __freadptr / __freadptrinc, __fseterr; a read-only and a write-only
     stream; __fbufsize, __flbf, __fsetlocking.
   - getlocalename_l (P66): the global locale's names match setlocale's;
     a "C" locale is "C"; the same pointer each time; EINVAL for a bad
     category.
   - timespec_get, reallocarray, canonicalize_file_name, secure_getenv,
     mkostemp, getlogin_r, eaccess, euidaccess, getrandom, getentropy,
     pthread_spin_* on this core (P68).  */
#define _GNU_SOURCE 1
#include <errno.h>
#include <fcntl.h>
#include <locale.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdio_ext.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <time.h>
#include <unistd.h>

static int wrong;

static void
check (const char *what, int ok)
{
  printf ("%-58s %s\n", what, ok ? "ok" : "WRONG");
  if (!ok)
    wrong++;
}

static void
stdio_ext_checks (void)
{
  const char *name = "/tmp/gnuxtest";
  FILE *f = fopen (name, "w+");
  check ("fopen w+", f != NULL);
  if (f == NULL)
    return;
  check ("__freadable, __fwritable (w+)", __freadable (f) && __fwritable (f));
  check ("__fbufsize > 0", __fbufsize (f) > 0);
  fputs ("hello, world", f);
  check ("__fpending 12 after fputs", __fpending (f) == 12);
  check ("__fwriting after fputs", __fwriting (f));
  check ("not __freading after fputs", !__freading (f));
  fflush (f);
  check ("__fpending 0 after fflush", __fpending (f) == 0);
  rewind (f);
  int c = getc (f);
  check ("getc gives 'h'", c == 'h');
  check ("__freading after getc", __freading (f));
  check ("__freadahead 11", __freadahead (f) == 11);
  size_t n = 0;
  const char *p = __freadptr (f, &n);
  check ("__freadptr: 11 bytes, \"ello, world\"",
	 p != NULL && n == 11 && memcmp (p, "ello, world", 11) == 0);
  __freadptrinc (f, 4);
  check ("__freadptrinc 4, then getc gives ','", getc (f) == ',');
  ungetc ('X', f);
  check ("__freadahead 7 with an ungetc'd char", __freadahead (f) == 7);
  p = __freadptr (f, &n);
  check ("__freadptr gives the ungetc'd char alone",
	 p != NULL && n == 1 && *p == 'X');
  __freadptrinc (f, 2);
  check ("__freadptrinc 2 over it: getc gives 'w'", getc (f) == 'w');
  check ("__fsetlocking gives FSETLOCKING_INTERNAL",
	 __fsetlocking (f, FSETLOCKING_BYCALLER) == FSETLOCKING_INTERNAL);
  check ("no error before __fseterr", !ferror (f));
  __fseterr (f);
  check ("ferror after __fseterr", ferror (f) != 0);
  clearerr (f);
  fclose (f);

  f = fopen (name, "r");
  check ("read-only: __freading, not __fwriting, not __fwritable",
	 f != NULL && __freading (f) && !__fwriting (f) && !__fwritable (f));
  if (f)
    fclose (f);
  f = fopen (name, "w");
  check ("write-only: __fwriting, not __freading, not __freadable",
	 f != NULL && __fwriting (f) && !__freading (f) && !__freadable (f));
  if (f)
    {
      setvbuf (f, NULL, _IOLBF, 256);
      check ("__flbf after setvbuf _IOLBF", __flbf (f) != 0);
      fputs ("line", f);
      check ("__fpending 4 on a line-buffered stream", __fpending (f) == 4);
      _flushlbf ();
      check ("_flushlbf writes it", __fpending (f) == 0);
      fclose (f);
    }
  remove (name);
}

static void
locale_checks (void)
{
  const char *g = getlocalename_l (LC_CTYPE, LC_GLOBAL_LOCALE);
  char want[64];
  snprintf (want, sizeof want, "%s", setlocale (LC_CTYPE, NULL));
  printf ("  global LC_CTYPE: \"%s\"\n", g ? g : "(null)");
  check ("getlocalename_l (global) matches setlocale",
	 g != NULL && strcmp (g, want) == 0);
  setlocale (LC_ALL, "");
  snprintf (want, sizeof want, "%s", setlocale (LC_ALL, NULL));
  g = getlocalename_l (LC_ALL, LC_GLOBAL_LOCALE);
  printf ("  global LC_ALL after setlocale \"\": \"%s\"\n", g ? g : "(null)");
  check ("... after setlocale (LC_ALL, \"\") too",
	 g != NULL && strcmp (g, want) == 0);
  check ("the same pointer the second time",
	 g == getlocalename_l (LC_ALL, LC_GLOBAL_LOCALE));
  locale_t l = newlocale (LC_ALL_MASK, "C", (locale_t) 0);
  const char *cn = l ? getlocalename_l (LC_NUMERIC, l) : NULL;
  check ("newlocale \"C\": LC_NUMERIC is \"C\"", cn && strcmp (cn, "C") == 0);
  if (l)
    freelocale (l);
  check ("still valid after freelocale", cn && strcmp (cn, "C") == 0);
  errno = 0;
  check ("bad category: NULL, EINVAL",
	 getlocalename_l (99, LC_GLOBAL_LOCALE) == NULL && errno == EINVAL);
  setlocale (LC_ALL, "C");
}

static void
misc_checks (void)
{
  struct timespec a, b;
  clock_gettime (CLOCK_REALTIME, &a);
  int r = timespec_get (&b, TIME_UTC);
  check ("timespec_get (TIME_UTC) gives TIME_UTC, now",
	 r == TIME_UTC && b.tv_sec >= a.tv_sec && b.tv_sec - a.tv_sec <= 1);
  check ("timespec_get (99) gives 0", timespec_get (&b, 99) == 0);

  int *v = reallocarray (NULL, 1000, sizeof (int));
  check ("reallocarray 1000 ints", v != NULL);
  v[999] = 7;
  int *w = reallocarray (v, 2000, sizeof (int));
  check ("reallocarray to 2000 keeps them", w != NULL && w[999] == 7);
  errno = 0;
  check ("reallocarray overflow: NULL, ENOMEM",
	 reallocarray (w, SIZE_MAX / 2, 4) == NULL && errno == ENOMEM);
  free (w);

  char *cf = canonicalize_file_name ("/tmp");
  char *rp = realpath ("/tmp", NULL);
  printf ("  canonicalize_file_name (\"/tmp\"): \"%s\"\n", cf ? cf : "(null)");
  check ("canonicalize_file_name = realpath (.., NULL)",
	 cf && rp && strcmp (cf, rp) == 0);
  free (cf);
  free (rp);
  setenv ("GNUXTEST", "yes", 1);
  const char *se = secure_getenv ("GNUXTEST");
  check ("secure_getenv", se && strcmp (se, "yes") == 0);

  char t[] = "/tmp/gnuxXXXXXX";
  int fd = mkostemp (t, O_APPEND);
  check ("mkostemp (O_APPEND)", fd >= 0 && (fcntl (fd, F_GETFL) & O_APPEND));
  if (fd >= 0)
    {
      close (fd);
      check ("eaccess, euidaccess on it",
	     eaccess (t, R_OK | W_OK) == 0 && euidaccess (t, R_OK) == 0);
      unlink (t);
    }

  char name[64], tiny[1];
  int lr = getlogin_r (name, sizeof name);
  const char *gl = getlogin ();
  printf ("  getlogin_r: %d \"%s\"; getlogin: \"%s\"\n", lr,
	  lr == 0 ? name : "", gl ? gl : "(null)");
  check ("getlogin_r agrees with getlogin",
	 (lr == 0 && gl && strcmp (name, gl) == 0) || (lr != 0 && gl == NULL));
  check ("getlogin_r into 1 byte: ERANGE",
	 lr != 0 || getlogin_r (tiny, sizeof tiny) == ERANGE);

  unsigned char r1[1000], r2[1000];
  memset (r1, 0, sizeof r1);
  memset (r2, 0, sizeof r2);
  ssize_t g1 = getrandom (r1, sizeof r1, 0);
  ssize_t g2 = getrandom (r2, sizeof r2, GRND_NONBLOCK);
  int zero = 0;
  for (int i = 0; i < 1000; i++)
    zero += r1[i] == 0;
  check ("getrandom 1000 bytes twice, different, few zeros",
	 g1 == 1000 && g2 == 1000 && memcmp (r1, r2, 1000) != 0 && zero < 20);
  errno = 0;
  check ("getrandom bad flags: EINVAL",
	 getrandom (r1, 4, 0x80) == -1 && errno == EINVAL);
  check ("getentropy 256", getentropy (r1, 256) == 0);
  errno = 0;
  check ("getentropy 257: EIO", getentropy (r1, 257) == -1 && errno == EIO);
}

static pthread_spinlock_t lock;
static volatile long counter;

static void *
spinner (void *arg)
{
  (void) arg;
  for (int i = 0; i < 100000; i++)
    {
      pthread_spin_lock (&lock);
      long c = counter;
      if ((i & 255) == 0)
	sched_yield ();		/* switched away while holding it */
      counter = c + 1;
      pthread_spin_unlock (&lock);
    }
  return NULL;
}

static void
spin_checks (void)
{
  pthread_t t[3];
  check ("pthread_spin_init", pthread_spin_init (&lock, PTHREAD_PROCESS_PRIVATE) == 0);
  check ("trylock free: 0", pthread_spin_trylock (&lock) == 0);
  check ("trylock held: EBUSY", pthread_spin_trylock (&lock) == EBUSY);
  pthread_spin_unlock (&lock);
  struct timespec a, b;
  clock_gettime (CLOCK_MONOTONIC, &a);
  for (int i = 0; i < 3; i++)
    pthread_create (&t[i], NULL, spinner, NULL);
  spinner (NULL);
  for (int i = 0; i < 3; i++)
    pthread_join (t[i], NULL);
  clock_gettime (CLOCK_MONOTONIC, &b);
  printf ("  4 threads on this core x 100,000: %ld (%ld ms)\n", counter,
	  (long) ((b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000));
  check ("spin lock: 400,000 exactly", counter == 400000);
  check ("pthread_spin_destroy", pthread_spin_destroy (&lock) == 0);
}

int
main (void)
{
  stdio_ext_checks ();
  locale_checks ();
  misc_checks ();
  spin_checks ();
  printf ("%d wrong\n%s\n", wrong, wrong ? "FAIL" : "PASS");
  return wrong != 0;
}
