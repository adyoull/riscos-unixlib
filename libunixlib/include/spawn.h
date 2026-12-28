/* Copyright (c) 2026 Andrew Youll.  */
/*
 * posix_spawn (POSIX.1-2008, Advanced Realtime).
 * 2026 (P96): new in riscos-unixlib, for the OpenJDK port
 * (ProcessBuilder).  Done with vfork and execve, as popen and system
 * are; the layout of the types is glibc's.
 */

#ifndef __SPAWN_H
#define __SPAWN_H 1

#ifndef __UNIXLIB_FEATURES_H
#include <features.h>
#endif

#include <sched.h>
#include <signal.h>
#include <sys/types.h>

__BEGIN_DECLS

/* Attributes for posix_spawn.  */
typedef struct
{
  short int __flags;
  pid_t __pgrp;
  sigset_t __sd;	/* signals set to SIG_DFL in the child */
  sigset_t __ss;	/* the child's signal mask */
  struct sched_param __sp;
  int __policy;
  int __pad[16];
} posix_spawnattr_t;

/* What to do to the child's file descriptors before it execs.  */
typedef struct
{
  int __allocated;
  int __used;
  struct __spawn_action *__actions;
  int __pad[16];
} posix_spawn_file_actions_t;

/* Flags for posix_spawnattr_setflags.  */
#define POSIX_SPAWN_RESETIDS		0x01
#define POSIX_SPAWN_SETPGROUP		0x02
#define POSIX_SPAWN_SETSIGDEF		0x04
#define POSIX_SPAWN_SETSIGMASK		0x08
#define POSIX_SPAWN_SETSCHEDPARAM	0x10
#define POSIX_SPAWN_SETSCHEDULER	0x20
#ifdef __USE_GNU
# define POSIX_SPAWN_USEVFORK		0x40
# define POSIX_SPAWN_SETSID		0x80
#endif

/* Run PATH with ARGV and ENVP (environ if NULL) as a new process, after
   FILE_ACTIONS and ATTRP (either may be NULL).  Its pid goes in *PID.  */
extern int posix_spawn (pid_t *__restrict __pid,
			const char *__restrict __path,
			const posix_spawn_file_actions_t *__restrict
			__file_actions,
			const posix_spawnattr_t *__restrict __attrp,
			char *const __argv[__restrict_arr],
			char *const __envp[__restrict_arr]);

/* The same, with FILE found as execvp finds it.  */
extern int posix_spawnp (pid_t *__pid, const char *__file,
			 const posix_spawn_file_actions_t *__file_actions,
			 const posix_spawnattr_t *__attrp,
			 char *const __argv[], char *const __envp[]);

extern int posix_spawnattr_init (posix_spawnattr_t *__attr) __THROW;
extern int posix_spawnattr_destroy (posix_spawnattr_t *__attr) __THROW;
extern int posix_spawnattr_getsigdefault (const posix_spawnattr_t *
					  __restrict __attr,
					  sigset_t *__restrict __sigdefault)
     __THROW;
extern int posix_spawnattr_setsigdefault (posix_spawnattr_t *__restrict
					  __attr,
					  const sigset_t *__restrict
					  __sigdefault) __THROW;
extern int posix_spawnattr_getsigmask (const posix_spawnattr_t *
				       __restrict __attr,
				       sigset_t *__restrict __sigmask) __THROW;
extern int posix_spawnattr_setsigmask (posix_spawnattr_t *__restrict __attr,
				       const sigset_t *__restrict __sigmask)
     __THROW;
extern int posix_spawnattr_getflags (const posix_spawnattr_t *__restrict
				     __attr,
				     short int *__restrict __flags) __THROW;
extern int posix_spawnattr_setflags (posix_spawnattr_t *_attr,
				     short int __flags) __THROW;
extern int posix_spawnattr_getpgroup (const posix_spawnattr_t *__restrict
				      __attr, pid_t *__restrict __pgroup)
     __THROW;
extern int posix_spawnattr_setpgroup (posix_spawnattr_t *__attr,
				      pid_t __pgroup) __THROW;
extern int posix_spawnattr_getschedpolicy (const posix_spawnattr_t *
					   __restrict __attr,
					   int *__restrict __schedpolicy)
     __THROW;
extern int posix_spawnattr_setschedpolicy (posix_spawnattr_t *__attr,
					   int __schedpolicy) __THROW;
extern int posix_spawnattr_getschedparam (const posix_spawnattr_t *
					  __restrict __attr,
					  struct sched_param *__restrict
					  __schedparam) __THROW;
extern int posix_spawnattr_setschedparam (posix_spawnattr_t *__restrict
					  __attr,
					  const struct sched_param *
					  __restrict __schedparam) __THROW;

extern int posix_spawn_file_actions_init (posix_spawn_file_actions_t *
					  __file_actions) __THROW;
extern int posix_spawn_file_actions_destroy (posix_spawn_file_actions_t *
					     __file_actions) __THROW;
extern int posix_spawn_file_actions_addopen (posix_spawn_file_actions_t *
					     __restrict __file_actions,
					     int __fd,
					     const char *__restrict __path,
					     int __oflag, mode_t __mode)
     __THROW;
extern int posix_spawn_file_actions_addclose (posix_spawn_file_actions_t *
					      __file_actions, int __fd)
     __THROW;
extern int posix_spawn_file_actions_adddup2 (posix_spawn_file_actions_t *
					     __file_actions,
					     int __fd, int __newfd) __THROW;

__END_DECLS

#endif
