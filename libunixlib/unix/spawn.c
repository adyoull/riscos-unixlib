/* posix_spawn, posix_spawnp and their attribute and file-action calls.
   2026 (P96): new, for the OpenJDK port (ProcessBuilder).

   Done as popen and system are: vfork, then in the child the file
   actions, the signal mask and defaults and the process group, then
   execve.  As with vfork and exec elsewhere in UnixLib, a child that
   can't exec ends with status 127 (the pid is still returned): the
   child's writes to memory don't reach the parent here, so the reason
   can't be passed back.  Scheduling attributes are accepted and
   ignored (RISC OS has none to set).  */

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <internal/unix.h>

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

/* In the child: everything before the exec.  0, or -1 if something
   failed.  */
static int
child_setup (const posix_spawn_file_actions_t *fa,
	     const posix_spawnattr_t *attr)
{
  if (attr != NULL)
    {
      short flags = attr->__flags;
      if ((flags & POSIX_SPAWN_SETPGROUP) && setpgid (0, attr->__pgrp) != 0)
	return -1;
      if (flags & POSIX_SPAWN_SETSIGDEF)
	for (int sig = 1; sig < NSIG; sig++)
	  if (sigismember (&attr->__sd, sig) == 1)
	    signal (sig, SIG_DFL);
      if ((flags & POSIX_SPAWN_SETSIGMASK)
	  && sigprocmask (SIG_SETMASK, &attr->__ss, NULL) != 0)
	return -1;
      if (flags & POSIX_SPAWN_RESETIDS)
	{
	  if (setgid (getgid ()) != 0 || setuid (getuid ()) != 0)
	    return -1;
	}
    }
  if (fa != NULL)
    for (int i = 0; i < fa->__used; i++)
      {
	const struct __spawn_action *a = &fa->__actions[i];
	switch (a->tag)
	  {
	  case SPAWN_OPEN:
	    {
	      int fd = open (a->path, a->oflag, a->mode);
	      if (fd < 0)
		return -1;
	      if (fd != a->fd)
		{
		  if (dup2 (fd, a->fd) < 0)
		    return -1;
		  close (fd);
		}
	      break;
	    }
	  case SPAWN_CLOSE:
	    /* (POSIX allows an fd that isn't open.)  */
	    (void) close (a->fd);
	    break;
	  case SPAWN_DUP2:
	    if (dup2 (a->fd, a->newfd) < 0)
	      return -1;
	    break;
	  }
      }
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

  int save = errno;
  pid_t child = vfork ();
  if (child < 0)
    {
      int err = errno;
      (void) __set_errno (save);
      return err;
    }
  if (child == 0)
    {
      if (child_setup (fa, attr) == 0)
	execve (path, argv, envp != NULL ? envp : environ);
      _exit (127);
    }
  if (pid != NULL)
    *pid = child;
  (void) __set_errno (save);
  return 0;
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
