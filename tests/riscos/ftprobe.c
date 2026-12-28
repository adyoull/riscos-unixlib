/* Copyright (c) 2026 Andrew Youll.  */
/* ftprobe: what the load that first touches a stack page gets.
   ARMEABISupport maps a thread's stack a page at a time and completes the
   access that touched the page itself.  On a Pi 4 (RISC OS 5.31,
   ARMEABISupport 1.08) that load gets 0, whatever the page then holds:
   RISC OS doesn't clear the page, so a second read can differ.  This
   prints, for 40 fresh pages each, how many first LDRB, LDR and VLD1
   lane loads differed from a second read.  Information only: a program
   that reads stack it never wrote gets an unspecified value anyway, but
   for mmap pages given back with madvise MADV_DONTNEED Linux promises
   zeros.  */
#include <pthread.h>
#include <stdio.h>

static void *
run (void *arg)
{
  (void) arg;
  char here;
  unsigned base = ((unsigned) &here - 64 * 1024) & ~0xFFFu;
  int bad[3] = { 0, 0, 0 }, n = 0;
  for (int i = 0; i < 40; i++)
    {
      for (int kind = 0; kind < 3; kind++)
	{
	  base -= 8 * 1024;
	  volatile unsigned char *p = (unsigned char *) base + 8;
	  unsigned first, again;
	  if (kind == 0)
	    { __asm__ volatile ("ldrb %0, [%1]" : "=r" (first) : "r" (p) : "memory"); again = p[0]; }
	  else if (kind == 1)
	    { __asm__ volatile ("ldr %0, [%1]" : "=r" (first) : "r" (p) : "memory"); again = *(volatile unsigned *) p; }
	  else
	    { __asm__ volatile (".fpu neon\n\tvld1.8 {d7[0]}, [%1]\n\tvmov.u8 %0, d7[0]" : "=r" (first) : "r" (p) : "d7", "memory"); again = p[0]; }
	  if (first != again && bad[kind]++ < 4)
	    printf ("%s at %08x: first %08x, then %08x\n", kind == 0 ? "LDRB" : kind == 1 ? "LDR" : "VLD1 lane", (unsigned) p, first, again);
	}
      n++;
    }
  printf ("%d pages each: LDRB %d differ, LDR %d differ, VLD1 lane %d differ\n", n, bad[0], bad[1], bad[2]);
  return NULL;
}

int
main (void)
{
  pthread_attr_t a;
  pthread_t t;
  pthread_attr_init (&a);
  pthread_attr_setstacksize (&a, 2 * 1024 * 1024);
  pthread_create (&t, &a, run, NULL);
  pthread_join (t, NULL);
  return 0;
}
