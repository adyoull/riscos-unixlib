/* Copyright (c) 2026 Andrew Youll.  */
/* Host test for pthread/keydest.c (P135): thread exit's key destructors
   as POSIX has them.  A destructor sees the thread's other keys' values
   (with a destructor or not, whatever the order they were set in); its
   own key reads NULL; a value set again by a destructor is handled in the
   next round; more than PTHREAD_DESTRUCTOR_ITERATIONS keys all get their
   destructors; switching is held off around every list change and the
   nodes are all freed at the end.  */
#include <pthread.h>
#include <malloc.h>
#include <internal/unix.h>

struct ul_global __ul_global;
static struct __pthread_thread self;
pthread_t __pthread_running_thread = &self;
static int held, max_held, nodes, failed, checks;

int __pthread_disable_ints (void) { held++; if (held > max_held) max_held = held; return 0; }
int __pthread_enable_ints (void) { held--; return 0; }
void *malloc_unlocked (void *s, size_t n) { (void) s; if (!held) failed++, printf ("FAIL: malloc with switching on\n"); nodes++; return malloc (n); }
void free_unlocked (void *s, void *p) { (void) s; if (!held) failed++, printf ("FAIL: free with switching on\n"); nodes--; free (p); }

#define CHECK(c, ...) do { checks++; if (!(c)) { failed++; printf ("FAIL: " __VA_ARGS__); printf ("\n"); } } while (0)

static pthread_key_t ka, kb, kc, kd, ke;
static int b_ran, b_saw_a, b_saw_c, b_own, d_rounds, e_ran;

static void dest_b (void *v)
{
  b_ran++;
  CHECK (held == 0, "destructor called with switching held off");
  b_saw_a = pthread_getspecific (ka) == (void *) 0xA;
  b_saw_c = pthread_getspecific (kc) == (void *) 0xC;
  b_own = pthread_getspecific (kb) == NULL;
  CHECK (v == (void *) 0xB, "B's destructor got %p", v);
}
static void dest_c (void *v) { (void) v; }
/* Sets its own key again twice: rounds 2 and 3 call it again.  */
static void dest_d (void *v)
{
  d_rounds++;
  if ((long) v < 3)
    pthread_setspecific (kd, (void *) ((long) v + 1));
}
/* Sets B (already passed this round) again: B's destructor runs in the
   next round.  */
static void dest_e (void *v)
{
  (void) v;
  e_ran++;
  if (e_ran == 1)
    pthread_setspecific (kb, (void *) 0xB);
}

static int many_ran;
static void dest_many (void *v) { (void) v; many_ran++; }

int
main (void)
{
  /* Made in this order: B (destructor), A (none), C (destructor), D, E.
     Set in this order: B, A, C, D, E, so A's node is in front of B's
     (the order that lost A before P135).  */
  pthread_key_create (&kb, dest_b);
  pthread_key_create (&ka, NULL);
  pthread_key_create (&kc, dest_c);
  pthread_key_create (&kd, dest_d);
  pthread_key_create (&ke, dest_e);
  pthread_setspecific (kb, (void *) 0xB);
  pthread_setspecific (ka, (void *) 0xA);
  pthread_setspecific (kc, (void *) 0xC);
  pthread_setspecific (kd, (void *) 1);
  pthread_setspecific (ke, (void *) 0xE);
  CHECK (pthread_getspecific (ka) == (void *) 0xA, "A not set");
  int before = nodes;
  __pthread_key_calldestructors ();
  CHECK (b_ran == 2, "B's destructor ran %d times (2: E sets it again)", b_ran);
  CHECK (b_saw_a, "B's destructor didn't see A's value (no destructor)");
  CHECK (b_own, "B's destructor saw its own value");
  CHECK (d_rounds == 3, "D's destructor ran %d times (3)", d_rounds);
  CHECK (e_ran == 1, "E's destructor ran %d times (1)", e_ran);
  CHECK (self.keys == NULL && self.key_cache == NULL, "nodes left on the list");
  CHECK (nodes == before - 5, "%d key nodes not freed", nodes - (before - 5));
  CHECK (held == 0, "switching left held off");
  CHECK (pthread_getspecific (ka) == NULL, "A still readable after exit");

  /* More keys with destructors than PTHREAD_DESTRUCTOR_ITERATIONS: each
     destructor runs once.  */
  pthread_key_t many[60];
  for (int i = 0; i < 60; i++)
    {
      pthread_key_create (&many[i], dest_many);
      pthread_setspecific (many[i], (void *) 1);
    }
  before = nodes;
  __pthread_key_calldestructors ();
  CHECK (many_ran == 60, "%d of 60 destructors ran", many_ran);
  CHECK (nodes == before - 60, "nodes not freed (60 keys)");
  printf ("keydest: %d checks, %d failed\n", checks, failed);
  return failed != 0;
}
