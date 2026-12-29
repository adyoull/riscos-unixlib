/* Copyright (c) 2026 Andrew Youll.  */
/* exitmwctest: a program quits while its threads on other cores are busy
   (P194 to P197; after the Multicore project's MWCL10).  Load MWC first.
     exitmwctest kinds [threads of each kind]
   What the threads do:
     m  malloc and free of big blocks    M  mmap and munmap
     h  malloc and free of small blocks  b  nothing but count
     s  usleep   P  a SWI all the time   f  a shared file mapping, made and
   unmapped (of the file ExitMWCTmp in the current directory)
   How it quits (else main returns):
     t  a thread on another core calls exit    _  _exit instead of exit
     x  exec, of this program again, from a core-0 thread whose stack is in
	UnixLib's own mmap area (that run adds a line to the file ExitMWCExec:
	its output doesn't go where this one's was redirected to)
   One line for each run; a run that goes wrong stops the machine, crashes, or
   ends with another return code than 0.  Every thread's stack is in the own
   mmap area, as in OpenJDK.  */
#define _GNU_SOURCE
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include <swis.h>

int __unixlib_mmap_stacks = 1;

#define MAX 24
static char kind[MAX];
static volatile unsigned int count[MAX];
static int under;
static char *self;

static void *
work (void *a)
{
  int k = (int) (long) a;
  for (;; count[k]++)
    switch (kind[k])
      {
      case 'm':
	{
	  char *volatile p = malloc (300000);
	  if (p)
	    p[0] = p[250000] = 1;
	  free (p);
	  break;
	}
      case 'M':
	{
	  char *p = mmap (0, 1 << 20, PROT_READ | PROT_WRITE,
			  MAP_PRIVATE | MAP_ANON, -1, 0);
	  if (p != MAP_FAILED)
	    {
	      p[5000] = 1;
	      munmap (p, 1 << 20);
	    }
	  break;
	}
      case 'h':
	{
	  void *volatile p[20];
	  for (int i = 0; i < 20; i++)
	    p[i] = malloc (50 + i * 37);
	  for (int i = 0; i < 20; i++)
	    free (p[i]);
	  break;
	}
      case 'b':
	for (volatile int i = 0; i < 100000; i++)
	  ;
	break;
      case 's':
	usleep (2000);
	break;
      case 'P':
	_swix (OS_Byte, _INR (0, 1), 0, 1);
	break;
      case 'f':
	{
	  int fd = open ("ExitMWCTmp", O_RDWR);
	  if (fd < 0)
	    {
	      usleep (10000);
	      break;
	    }
	  char *p = mmap (0, 8192, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	  close (fd);
	  if (p != MAP_FAILED)
	    {
	      p[1] = 'x';
	      munmap (p, 8192);
	    }
	  break;
	}
      }
  return NULL;
}

static void *
ender (void *a)
{
  usleep (50000);
  if (under)
    _exit (0);
  exit (0);
  return a;
}

static void *
execer (void *a)
{
  execl (self, self, "again", (char *) NULL);
  perror ("exec");
  exit (1);
  return a;
}

int
main (int argc, char **argv)
{
  const char *how = argc > 1 ? argv[1] : "m";
  int n = argc > 2 ? atoi (argv[2]) : 2, c = 0;
  pthread_t t;
  pthread_attr_t mwc;
  setvbuf (stdout, NULL, _IONBF, 0);
  if (strcmp (how, "again") == 0)
    {
      FILE *f = fopen ("ExitMWCExec", "a");
      if (f == NULL)
	return 1;
      fputs ("run by exec\n", f);
      return 0;
    }
  self = argv[0];
  under = strchr (how, '_') != NULL;
  pthread_attr_init (&mwc);
  pthread_attr_setmwc_np (&mwc, 1);
  if (strchr (how, 'f'))
    {
      static char page[8192];
      int fd = open ("ExitMWCTmp", O_RDWR | O_CREAT | O_TRUNC, 0644);
      memset (page, '.', sizeof (page));
      if (fd < 0 || write (fd, page, sizeof (page)) != sizeof (page))
	puts ("no ExitMWCTmp");
      close (fd);
    }
  for (const char *q = how; *q; q++)
    if (strchr ("mMhbsPf", *q))
      for (int i = 0; i < n && c < MAX; i++)
	{
	  kind[c] = *q;
	  if (pthread_create (&t, &mwc, work, (void *) (long) c) == 0)
	    c++;
	}
  usleep (150000 + (_swi (OS_ReadMonotonicTime, _RETURN (0)) % 7) * 3000);
  printf ("%s: %d workers, %d threads:", how, pthread_mwc_workers_np (), c);
  for (int i = 0; i < c; i++)
    printf (" %c%u", kind[i], count[i]);
  puts ("; quitting");
  if (strchr (how, 'x'))
    {
      pthread_attr_t core0;
      pthread_attr_init (&core0);
      pthread_attr_setmwc_np (&core0, 0);
      pthread_create (&t, &core0, execer, NULL);
      for (;;)
	pause ();
    }
  if (strchr (how, 't'))
    {
      pthread_create (&t, &mwc, ender, NULL);
      for (;;)
	usleep (1000);
    }
  if (under)
    _exit (0);
  return 0;
}
