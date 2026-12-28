/* Copyright (c) 2026 Andrew Youll.  */
/* posix_spawn, posix_spawnp and their attribute and file-action calls.
   2026 (P96): new, for the OpenJDK port (ProcessBuilder).

   Done as popen and system are.  On RISC OS a vfork child runs to its
   end before the parent goes on, and the file descriptors an exec'd
   program gets are set up before the vfork: so the file actions are
   done here, in the parent, around the vfork (each descriptor they
   touch is saved first and put back afterwards), and a failed one is
   reported as posix_spawn's error.  The process group and RESETIDS
   are set in the child; the exec'd program starts with every signal at
   its default and none blocked, so SETSIGDEF and SETSIGMASK need
   nothing.  A child that can't
   exec ends with status 127 (the pid is still returned), or with
   RISC OS's own status for a command that isn't found.  Scheduling
   attributes are accepted and ignored (RISC OS has none to set).
   (P98) From a thread on another core (MWC): ENOSYS, nothing done.  */

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <internal/unix.h>
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
#  include <internal/mwc.h>
#endif

struct __spawn_action
{
  enum { SPAWN_OPEN, SPAWN_CLOSE, SPAWN_DUP2 } tag;
  int fd;
  int newfd;			/* dup2 */
  int oflag;			/* open */
  mode_t mode;
  char *path;
};

#define SPAWN_KNOWN_FLAGS 0xFF

/* ---- attributes ------------------------------------------------- */

int
posix_spawnattr_init (posix_spawnattr_t *attr)
{
  memset (attr, 0, sizeof (*attr));
  return 0;
}

int
posix_spawnattr_destroy (posix_spawnattr_t *attr)
{
  (void) attr;
  return 0;
}

int
posix_spawnattr_getsigdefault (const posix_spawnattr_t *attr, sigset_t *s)
{
  *s = attr->__sd;
  return 0;
}

int
posix_spawnattr_setsigdefault (posix_spawnattr_t *attr, const sigset_t *s)
{
  attr->__sd = *s;
  return 0;
}

int
posix_spawnattr_getsigmask (const posix_spawnattr_t *attr, sigset_t *s)
{
  *s = attr->__ss;
  return 0;
}

int
posix_spawnattr_setsigmask (posix_spawnattr_t *attr, const sigset_t *s)
{
  attr->__ss = *s;
  return 0;
}

int
posix_spawnattr_getflags (const posix_spawnattr_t *attr, short int *flags)
{
  *flags = attr->__flags;
  return 0;
}

int
posix_spawnattr_setflags (posix_spawnattr_t *attr, short int flags)
{
  if (flags & ~SPAWN_KNOWN_FLAGS)
    return EINVAL;
  attr->__flags = flags;
  return 0;
}

int
posix_spawnattr_getpgroup (const posix_spawnattr_t *attr, pid_t *pgroup)
{
  *pgroup = attr->__pgrp;
  return 0;
}

int
posix_spawnattr_setpgroup (posix_spawnattr_t *attr, pid_t pgroup)
{
  attr->__pgrp = pgroup;
  return 0;
}

int
posix_spawnattr_getschedpolicy (const posix_spawnattr_t *attr, int *policy)
{
  *policy = attr->__policy;
  return 0;
}

int
posix_spawnattr_setschedpolicy (posix_spawnattr_t *attr, int policy)
{
  attr->__policy = policy;
  return 0;
}

int
posix_spawnattr_getschedparam (const posix_spawnattr_t *attr,
			       struct sched_param *param)
{
  *param = attr->__sp;
  return 0;
}

int
posix_spawnattr_setschedparam (posix_spawnattr_t *attr,
			       const struct sched_param *param)
{
  attr->__sp = *param;
  return 0;
}

/* ---- file actions ------------------------------------------------ */

int
posix_spawn_file_actions_init (posix_spawn_file_actions_t *fa)
{
  memset (fa, 0, sizeof (*fa));
  return 0;
}

int
posix_spawn_file_actions_destroy (posix_spawn_file_actions_t *fa)
{
  for (int i = 0; i < fa->__used; i++)
    if (fa->__actions[i].tag == SPAWN_OPEN)
      free (fa->__actions[i].path);
  free (fa->__actions);
  memset (fa, 0, sizeof (*fa));
  return 0;
}

static struct __spawn_action *
add_action (posix_spawn_file_actions_t *fa)
{
  if (fa->__used == fa->__allocated)
    {
      int n = fa->__allocated ? fa->__allocated * 2 : 8;
      struct __spawn_action *a = realloc (fa->__actions, n * sizeof (*a));
      if (a == NULL)
	return NULL;
      fa->__actions = a;
      fa->__allocated = n;
    }
  struct __spawn_action *a = &fa->__actions[fa->__used++];
  memset (a, 0, sizeof (*a));
  return a;
}

static int
bad_fd (int fd)
{
  return fd < 0 || fd >= sysconf (_SC_OPEN_MAX);
}

int
posix_spawn_file_actions_addopen (posix_spawn_file_actions_t *fa, int fd,
				  const char *path, int oflag, mode_t mode)
{
  if (bad_fd (fd))
    return EBADF;
  char *copy = strdup (path);
  if (copy == NULL)
    return ENOMEM;
  struct __spawn_action *a = add_action (fa);
  if (a == NULL)
    {
      free (copy);
      return ENOMEM;
    }
  a->tag = SPAWN_OPEN;
  a->fd = fd;
  a->path = copy;
  a->oflag = oflag;
  a->mode = mode;
  return 0;
}

int
posix_spawn_file_actions_addclose (posix_spawn_file_actions_t *fa, int fd)
{
  if (bad_fd (fd))
    return EBADF;
  struct __spawn_action *a = add_action (fa);
  if (a == NULL)
    return ENOMEM;
  a->tag = SPAWN_CLOSE;
  a->fd = fd;
  return 0;
}

int
posix_spawn_file_actions_adddup2 (posix_spawn_file_actions_t *fa, int fd,
				  int newfd)
{
  if (bad_fd (fd) || bad_fd (newfd))
    return EBADF;
  struct __spawn_action *a = add_action (fa);
  if (a == NULL)
    return ENOMEM;
  a->tag = SPAWN_DUP2;
  a->fd = fd;
  a->newfd = newfd;
  return 0;
}

/* ---- spawn ------------------------------------------------------- */

/* In the child: the attributes.  0, or -1 if something failed.  */
static int
child_setup (const posix_spawnattr_t *attr)
{
  if (attr != NULL)
    {
      short flags = attr->__flags;
      if ((flags & POSIX_SPAWN_SETPGROUP) && setpgid (0, attr->__pgrp) != 0)
	return -1;
      /* SETSIGDEF and SETSIGMASK need nothing: the vfork child shares
	 this program's memory, so changing its handlers or mask here
	 would change the parent's, and the program the child execs
	 starts with every signal at its default and none blocked.  */
      if (flags & POSIX_SPAWN_RESETIDS)
	{
	  if (setgid (getgid ()) != 0 || setuid (getuid ()) != 0)
	    return -1;
	}
    }
  return 0;
}

/* The descriptors the file actions change: saved (a copy above them
   all), or -1 if it wasn't open.  */
struct fa_saved
{
  int fd, copy;
};

static int
fa_target (const struct __spawn_action *a)
{
  return a->tag == SPAWN_DUP2 ? a->newfd : a->fd;
}

/* Put the saved descriptors back and free the list.  */
static void
fa_restore (struct fa_saved *sv, int n)
{
  for (int i = n - 1; i >= 0; i--)
    {
      if (sv[i].copy >= 0)
	{
	  (void) dup2 (sv[i].copy, sv[i].fd);
	  (void) close (sv[i].copy);
	}
      else
	(void) close (sv[i].fd);
    }
  free (sv);
}

/* Save what the file actions will change, then do them.  0, or an
   errno (nothing left changed).  */
static int
fa_apply (const posix_spawn_file_actions_t *fa, struct fa_saved **svp,
	  int *nsv)
{
  *svp = NULL;
  *nsv = 0;
  if (fa == NULL || fa->__used == 0)
    return 0;
  struct fa_saved *sv = calloc (fa->__used, sizeof (*sv));
  if (sv == NULL)
    return ENOMEM;
  int high = 0, n = 0;
  for (int i = 0; i < fa->__used; i++)
    {
      int t = fa_target (&fa->__actions[i]);
      if (t >= high)
	high = t + 1;
      if (fa->__actions[i].tag == SPAWN_DUP2 && fa->__actions[i].fd >= high)
	high = fa->__actions[i].fd + 1;
    }
  for (int i = 0; i < fa->__used; i++)
    {
      int t = fa_target (&fa->__actions[i]), seen = 0;
      for (int j = 0; j < n; j++)
	seen |= sv[j].fd == t;
      if (seen)
	continue;
      sv[n].fd = t;
      sv[n].copy = fcntl (t, F_GETFD) >= 0 ? fcntl (t, F_DUPFD, high) : -1;
      n++;
    }
  for (int i = 0; i < fa->__used; i++)
    {
      const struct __spawn_action *a = &fa->__actions[i];
      int ok = 1;
      switch (a->tag)
	{
	case SPAWN_OPEN:
	  {
	    (void) close (a->fd);
	    int fd = open (a->path, a->oflag, a->mode);
	    if (fd < 0)
	      ok = 0;
	    else if (fd != a->fd)
	      {
		ok = dup2 (fd, a->fd) >= 0;
		(void) close (fd);
	      }
	    break;
	  }
	case SPAWN_CLOSE:
	  /* (POSIX allows an fd that isn't open.)  */
	  (void) close (a->fd);
	  break;
	case SPAWN_DUP2:
	  ok = dup2 (a->fd, a->newfd) >= 0;
	  break;
	}
      if (!ok)
	{
	  int err = errno;
	  fa_restore (sv, n);
	  return err;
	}
    }
  *svp = sv;
  *nsv = n;
  return 0;
}

static int
spawn (pid_t *pid, const char *path,
       const posix_spawn_file_actions_t *fa, const posix_spawnattr_t *attr,
       char *const argv[], char *const envp[])
{
  if (path == NULL || argv == NULL)
    return EINVAL;
  if (attr != NULL && (attr->__flags & ~SPAWN_KNOWN_FLAGS))
    return EINVAL;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P98): vfork and exec are core 0's alone; refused on a thread
     on another core (MWC) before any file action is done.  */
  if (__ul_mwc_on && __ul_mwc_aux_self ())
    return ENOSYS;
#endif

  int save = errno;
  struct fa_saved *sv;
  int nsv;
  int err = fa_apply (fa, &sv, &nsv);
  if (err != 0)
    {
      (void) __set_errno (save);
      return err;
    }
  pid_t child = vfork ();
  if (child == 0)
    {
      if (child_setup (attr) == 0)
	execve (path, argv, envp != NULL ? envp : environ);
      _exit (127);
    }
  err = child < 0 ? errno : 0;
  if (sv != NULL)
    fa_restore (sv, nsv);
  if (err == 0 && pid != NULL)
    *pid = child;
  (void) __set_errno (save);
  return err;
}

int
posix_spawn (pid_t *pid, const char *path,
	     const posix_spawn_file_actions_t *fa,
	     const posix_spawnattr_t *attr,
	     char *const argv[], char *const envp[])
{
  return spawn (pid, path, fa, attr, argv, envp);
}

/* execvp in UnixLib doesn't search PATH (RISC OS finds a program by its
   name, Run$Path and aliases, when execve runs it), so neither does
   this.  */
int
posix_spawnp (pid_t *pid, const char *file,
	      const posix_spawn_file_actions_t *fa,
	      const posix_spawnattr_t *attr,
	      char *const argv[], char *const envp[])
{
  return spawn (pid, file, fa, attr, argv, envp);
}
