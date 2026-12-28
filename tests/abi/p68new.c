/* Copyright (c) 2026 Andrew Youll.  */
/* P65-P68: everything new is declared and links.  */
#define _GNU_SOURCE 1
#include <fcntl.h>
#include <locale.h>
#include <pthread.h>
#include <stdio.h>
#include <stdio_ext.h>
#include <stdlib.h>
#include <sys/random.h>
#include <time.h>
#include <unistd.h>

int
main (void)
{
  FILE *f = stdout;
  size_t n;
  char b[64], t[] = "/tmp/xXXXXXX";
  struct timespec ts;
  pthread_spinlock_t s;
  int r = 0;

  r += __fbufsize (f) + __freading (f) + __fwriting (f) + __freadable (f)
    + __fwritable (f) + __flbf (f) + __fpending (f) + __freadahead (f);
  _flushlbf ();
  r += __fsetlocking (f, FSETLOCKING_QUERY);
  if (__freadptr (f, &n) != NULL)
    __freadptrinc (f, 1);
  __fseterr (f);
  __fpurge (f);
  r += getlocalename_l (LC_CTYPE, LC_GLOBAL_LOCALE) != NULL;
  r += timespec_get (&ts, TIME_UTC);
  free (reallocarray (NULL, 2, 3));
  free (canonicalize_file_name ("/tmp"));
  r += secure_getenv ("HOME") != NULL;
  r += mkostemp (t, O_APPEND);
  r += getlogin_r (b, sizeof b);
  r += eaccess ("/tmp", R_OK) + euidaccess ("/tmp", R_OK);
  r += getrandom (b, 8, GRND_NONBLOCK) + getentropy (b, 8);
  pthread_spin_init (&s, PTHREAD_PROCESS_PRIVATE);
  pthread_spin_lock (&s);
  r += pthread_spin_trylock (&s);
  pthread_spin_unlock (&s);
  pthread_spin_destroy (&s);
  return r;
}
