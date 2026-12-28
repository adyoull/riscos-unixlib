/* Copyright (c) 2026 Andrew Youll.  */
/* stacktest: the main thread's stack (P73).
     stacktest        with int __stack_size = 16MB: recursing through 12MB
                      of frames works; prints the stack's bounds.
     stacktest over   recurses until the stack runs out: the program
                      should end with one fault report, not "recursion of
                      signal SIGSEGV" and thousands of lines (check the
                      output's length).  */
#include <stdio.h>
#include <string.h>
#include <stdint.h>

int __stack_size = 16 << 20;

static volatile int sink;

static int
down (int n, int limit)
{
  volatile char frame[4096];
  frame[0] = (char) n;
  frame[4095] = (char) n;
  if (n >= limit)
    return n;
  int r = down (n + 1, limit);
  sink += frame[0] + frame[4095];
  return r;
}

int
main (int argc, char **argv)
{
  char here;
  printf ("stacktest: main's frame at %p\n", (void *) &here);
  if (argc > 1 && strcmp (argv[1], "over") == 0)
    {
      printf ("stacktest over: recursing until the stack runs out\n");
      fflush (stdout);
      down (0, 1 << 30);
      printf ("WRONG: came back\n");
      return 1;
    }
  /* 12MB: 3000 frames of a little over 4KB.  */
  int d = down (0, 3000);
  printf ("stacktest: 3000 frames of 4KB+ (about 12MB) deep: reached %d\n", d);
  printf ("%s\n", d == 3000 ? "PASS" : "FAIL");
  return d != 3000;
}
