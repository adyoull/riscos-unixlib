/* Copyright (c) 2026 Andrew Youll.  */
/* sigsustest: sigsuspend, and the sleeps that use it, aren't left waiting by
   a signal that comes just before the wait (P180, found by Multicore).
     - a signal already pending when sigsuspend lets it in: 200 times;
     - usleep and nanosleep with three other threads busy on this core, so
       that the alarm is often due before the wait starts;
     - two threads in usleep at once.
   Outside the desktop (F12, or before it) usleep waits for an alarm with
   sigsuspend; in a task window it doesn't, so run it full screen.  Stops
   with a message if nothing moves for 5 s.  Must print PASS.  */
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <swis.h>

static volatile int stop, caught, moves, other;
static const char *volatile what = "";

static void
on_usr1 (int sig)
{
  (void) sig;
  caught++;
}

static unsigned int
cs (void)
{
  unsigned int t = 0;
  _swix (OS_ReadMonotonicTime, _OUT(0), &t);
  return t;
}

static void *
busy (void *arg)
{
  int last = -1;
  unsigned int since = cs ();
  while (!stop)
    {
      for (volatile int i = 0; i < 20000; i++)
	;
      if (moves != last)
	last = moves, since = cs ();
      else if (arg && cs () - since > 500)
	{
	  char m[100];
	  int n = snprintf (m, sizeof m, "WRONG: %s never ended (after %d)\n"
			    "sigsustest: FAIL\n", what, moves);
	  write (1, m, n);
	  _exit (1);
	}
    }
  return NULL;
}

static void *
sleeper (void *arg)
{
  (void) arg;
  while (!stop)
    {
      usleep (10000);
      other++;
    }
  return NULL;
}

int
main (void)
{
  pthread_t t[3], s;
  sigset_t none, usr1;
  struct sigaction sa;
  int bad = 0, task = 0;
  setvbuf (stdout, NULL, _IONBF, 0);
  _swix (Wimp_ReadSysInfo, _IN(0) | _OUT(0), 5, &task);
  printf ("sigsustest: %s\n", task ? "in a desktop program or task window:"
	  " usleep doesn't use sigsuspend here" : "outside the desktop");
  memset (&sa, 0, sizeof sa);
  sa.sa_handler = on_usr1;
  sigaction (SIGUSR1, &sa, NULL);
  sigemptyset (&none);
  sigemptyset (&usr1);
  sigaddset (&usr1, SIGUSR1);
  for (int i = 0; i < 3; i++)
    pthread_create (&t[i], NULL, busy, (void *) (i == 0));

  what = "sigsuspend with the signal pending";
  sigprocmask (SIG_BLOCK, &usr1, NULL);
  for (int i = 0; i < 200; i++, moves++)
    {
      raise (SIGUSR1);
      bad += caught != i;
      bad += sigsuspend (&none) != -1 || errno != EINTR;
      bad += caught != i + 1;
    }
  sigprocmask (SIG_UNBLOCK, &usr1, NULL);
  printf ("%s: 200 times, %d wrong\n", what, bad);

  what = "usleep";
  unsigned int t0 = cs ();
  for (int i = 0; i < 200; i++, moves++)
    usleep (1000 + i * 50);
  what = "nanosleep";
  for (int i = 0; i < 30; i++, moves++)
    {
      struct timespec d = { 0, 45000000 };
      nanosleep (&d, NULL);
    }
  printf ("usleep, 200 times, and nanosleep, 30 times: %u cs\n", cs () - t0);

  what = "usleep in two threads";
  pthread_create (&s, NULL, sleeper, NULL);
  t0 = cs ();
  for (int i = 0; i < 200; i++, moves++)
    usleep (13000);
  printf ("%s: 200 here, %d there: %u cs\n", what, other, cs () - t0);
  bad += other < 20;
  stop = 1;
  for (int i = 0; i < 3; i++)
    pthread_join (t[i], NULL);
  pthread_join (s, NULL);
  printf ("sigsustest: %s\n", bad ? "FAIL" : "PASS");
  return bad != 0;
}
