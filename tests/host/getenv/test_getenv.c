/* Copyright (c) 2026 Andrew Youll.  */
#define _GNU_SOURCE
/* Host test for getenv (P186).  AddressSanitizer finds a value used after
   it was freed, one freed twice, and (at exit) one never freed.  */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "internal/os.h"
#include "internal/unix.h"

char *ul_getenv (const char *);
struct fake_global __ul_global;
_kernel_oserror *__os_swi (int n, int *r) { (void) n; (void) r; abort (); }
void __ul_seterr (const _kernel_oserror *e, int n) { (void) e; (void) n; }
static pthread_mutex_t hold = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;
void __pthread_disable_ints (void) { pthread_mutex_lock (&hold); }
void __pthread_enable_ints (void) { pthread_mutex_unlock (&hold); }

/* "Not$Set" isn't set; any other variable's value is its name.  */
char *
__getenv_from_os (const char *name, char *buf, size_t len, char **call)
{
  (void) buf, (void) len, (void) call;
  return strcmp (name, "Not$Set") ? strdup (name) : NULL;
}

static int failures;
#define CHECK(c) do { if (!(c)) { __atomic_add_fetch (&failures, 1, 5); \
  printf ("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static void *
reads (void *arg)
{
  char name[20][24];
  char *v[20];
  for (int round = 0; round < 50; round++)
    for (int i = 0; i < 20; i++)
      {
	snprintf (name[i], sizeof name[i], "T%d$V%d", (int) (long) arg, i);
	v[i] = ul_getenv (name[i]);
	CHECK (ul_getenv ("Not$Set") == NULL);	/* takes no place */
	for (int k = i < 7 ? 0 : i - 7; k <= i; k++)
	  CHECK (strcmp (v[k], name[k]) == 0);
      }
  return NULL;
}

int
main (void)
{
  pthread_t t[4];
  reads ((void *) 9);
  char *before = ul_getenv ("Before$Threads");
  __ul_global.pthread_system_running = 1;
  for (long i = 0; i < 4; i++)
    pthread_create (&t[i], NULL, reads, (void *) i);
  for (int i = 0; i < 4; i++)
    pthread_join (t[i], NULL);
  reads ((void *) 8);
  CHECK (strcmp (before, "Before$Threads") == 0);
  printf ("getenv: %d failed\n", failures);
  if (failures)
    return 1;
  pthread_exit (NULL);		/* (the main thread's own are freed) */
}
