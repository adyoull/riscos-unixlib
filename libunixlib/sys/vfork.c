/* Implementation of fork.
   Copyright (c) 2004-2013 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <errno.h>
#include <unistd.h>
#include <swis.h>
#include <stdlib.h>

#include <internal/unix.h>
#include <internal/os.h>
#include <internal/local.h>
#include <internal/dev.h>
#include <internal/swiparams.h>
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
#  include <internal/mwc.h>
#endif
#include <pthread.h>
#include <string.h>

/* #define DEBUG 1 */
#ifdef DEBUG
#  include <sys/debug.h>
#endif

/* (P80) sys/exec.c.  */
extern int __ul_exec_out_handle;

/* (P105) unix/unix.c: save (1) and put back (0) the exit's state.  */
extern void __ul_exit_state (int save);

/* (P81) An outer fork's block, while a fork made none.  */
static struct __ul_exec_redir *redir_aside;

static int __saved_pthread_system_running;
static const char *dde_prefix;

#ifdef __ARM_EABI__
/* 2026: the stack of an ARMEABI program is an ARMEABISupport stack,
   outside application space, so SharedUnixLibrary's copy of the parent
   for fork() doesn't include it.  The child runs on the parent's stack,
   and anything it does there after returning from the function that
   called fork() would be left for the parent.  So fork() keeps a copy of
   the stack in use when it was called (from its caller's frame up to the
   top) in the heap, which SharedUnixLibrary does copy, and the parent
   puts it back.  */
static void *fork_stack_copy;
static void *fork_stack_at;
static size_t fork_stack_size;

static int
fork_save_stack (void *sp)
{
  int handle;
  unsigned int base, top;

  fork_stack_copy = NULL;
  pthread_t self = __pthread_running_thread;
  if (self != NULL && self->mmap_stack != NULL
      && (unsigned int) sp >= (unsigned int) self->mmap_stack
      && (unsigned int) sp <= (unsigned int) self->mmap_stack + self->mmap_len)
    {
      /* 2026 (P16): a thread asked for another core (MWC) has an mmap
	 stack, which ARMEABISupport's stack calls don't know (review).  */
      base = (unsigned int) self->mmap_stack + 0x1000;
      top = (unsigned int) self->mmap_stack + self->mmap_len;
    }
  else if (_swix (ARMEABISupport_StackOp, _INR(0,1) | _OUT(1),
		  2 /* get stack */, sp, &handle)
	   || _swix (ARMEABISupport_StackOp, _INR(0,1) | _OUTR(1,2),
		     3 /* get bounds */, handle, &base, &top)
	   || (unsigned int) sp < base || (unsigned int) sp > top)
    return 0;			/* not an ARMEABISupport stack: nothing to do */
  fork_stack_size = top - (unsigned int) sp;
  if (fork_stack_size == 0)
    return 0;
  if ((fork_stack_copy = malloc (fork_stack_size)) == NULL)
    return -1;
  fork_stack_at = sp;
  memcpy (fork_stack_copy, sp, fork_stack_size);
  return 0;
}
#endif

/* Do everything that needs doing before the call to sul_fork.  */
int
__fork_pre (int isfork, void **sul_fork, pid_t *pid, void *sp)
{
  struct ul_global *gbl = &__ul_global;
  struct __sul_process *sulproc = gbl->sulproc;

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P98): not from a thread on another core (MWC).  The child
     would run there, on core 0's process: SharedUnixLibrary's fork, the
     exec and the switch back are core 0's alone (the OpenJDK port's
     ProcessBuilder on a worker died, 10 Dec).  Refused before anything
     is done: no atfork handlers, nothing parked.  */
  if (__ul_mwc_on && __ul_mwc_aux_self ())
    return __set_errno (ENOSYS);
#endif

  /* Reset redirection variables.  They are set in exec(), when it is called,
     and consuled at __fork_post() time.  */
  gbl->rewindpipeoffset = -1;
  gbl->changeredir0 = -1;
  gbl->changeredir1 = -1;

  /* Supporting fork when dynamic areas are in use is difficult.
     We would have to take a copy of the main heap DA, and also any mmaped
     regions. Then, when the child exits, we would have to restore them all
     to the same address as from where we copied them from, but the child may
     have free'd some of the original DAs so we would not get the same
     address. Also, if the child ever runs concurrently with the parent, we
     could not support mapping both tasks copies of the DAs to the same
     address.  */
  if (isfork && gbl->dynamic_num != -1)
    return __set_errno (EINVAL);

  if (gbl->pthread_system_running)
    {
      __pthread_atfork_callprepare ();
      __pthread_stop_ticker ();
    }

#ifdef __ARM_EABI__
  /* 2026: the copy is taken after the prepare handlers have run and the
     ticker has stopped (it was taken first): what the restore puts back
     is then the stack as it is when the child starts, including what
     the handlers changed in our callers' frames, and no thread switch
     can happen in the middle of the copy.  */
  if (isfork && fork_save_stack (sp) < 0)
    {
      if (gbl->pthread_system_running)
	{
	  __pthread_start_ticker ();
	  __pthread_atfork_callparentchild (1);
	}
      return __set_errno (ENOMEM);
    }
#else
  (void) sp;
#endif

  /* Save __ul_global.pthread_system_running, as the child process
     will always set it to 0 on exit.  */
  __saved_pthread_system_running = gbl->pthread_system_running;

  /* Take a snapshot of DDEUtils_Prefix value.  */
  dde_prefix = __get_dde_prefix ();

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P17): the child runs in this application space: hold threads
     on other cores off it (MWC_Park, with none of them holding the big
     lock) until the parent is back.  */
  __ul_mwc_park ();
#endif

#if __UNIXLIB_FEATURE_ITIMERS
  /* Stop any interval timers.  */
  __stop_itimers ();
#endif

  __env_riscos ();

  /* 2026 (P81): a block in the RMA for the child's exec to say what it
     redirected (sys/exec.c); freed in __fork_post's parent half.  If
     there's no memory for it, the old way (right for vfork only).  */
  {
    struct __ul_exec_redir *blk;
    if (_swix (OS_Module, _IN (0) | _IN (3) | _OUT (2), 6,
	       sizeof (struct __ul_exec_redir), &blk) == NULL)
      {
	blk->set = 0;
	blk->handle = -1;
	blk->prev = __ul_exec_redir;
	__ul_exec_redir = blk;
      }
    else
      {
	/* No block: none for this child (an outer one is kept aside,
	   not reused or freed).  */
	redir_aside = __ul_exec_redir;
	__ul_exec_redir = NULL;
      }
  }

  *sul_fork = (void *)sulproc->sul_fork;
  *pid = sulproc->pid;

  /* 2026 (P105): what a child's exit records in this (shared) memory is
     put back in the parent (unix/unix.c).  */
  __ul_exit_state (1);

  return 0;
}

pid_t
__fork_post (pid_t pid, int isfork)
{
  struct ul_global *gbl = &__ul_global;

#ifdef __ARM_EABI__
  /* 2026: the child drops the flag that makes SharedUnixLibrary free the
     parent's ARMEABISupport stack (see below) first, before anything
     that could end the child: a signal taken as UnixLib's handlers go
     back in (__env_unixlib) would otherwise exit with it still set.  */
  if (pid == 0)
    gbl->sulproc->status.is_armeabi = 0;
#endif

  __env_unixlib ();

  gbl->pthread_system_running = __saved_pthread_system_running;

  /* 2026 (P105): back in the parent: the exit state as it was.  */
  if (pid != 0)
    __ul_exit_state (0);

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P17): back in the parent, after its handlers are back in
     (MWC_Resume re-chains MWC's exit handler).  */
  if (pid != 0)
    __ul_mwc_resume ();
#endif

  if (pid == 0)
    {
      /* We are the child */
      if (isfork)
        {
          int regs[10];
	  struct ul_memory *mem = &__ul_memory;

          /* Read the new application space limit.  */
          regs[0] = 14;
          regs[1] = 0;
          __os_swi (OS_ChangeEnvironment, regs);
	  mem->appspace_himem = mem->appspace_limit = regs[1];
        }

      /* There are now two processes sharing the dynamic area.  */
      __atomic_modify (&__dynamic_area_refcount, 1);

#ifdef __ARM_EABI__
      /* 2026: the child's process structure is a copy of its parent's,
	 including the parent's ARMEABISupport stack handle and the flag
	 that tells SharedUnixLibrary to free that stack when the process
	 exits.  The stack isn't the child's to free: freeing it left the
	 parent on a freed stack, and (5.0.3.1-rc5) a null handle made
	 ARMEABISupport abort.  So the child drops the flag.  A UnixLib
	 program the child execs sets it again with its own stack.  */
      if (fork_stack_copy)
	{
	  free (fork_stack_copy);
	  fork_stack_copy = NULL;
	}

      /* 2026: as in POSIX, only the thread that called fork () exists in
	 the child.  The others' stacks are ARMEABISupport stacks, outside
	 what SharedUnixLibrary copies, so they are the parent's own: a
	 child that let them run (a yield in an atexit handler joining a
	 thread, a mutex, sleep) changed the parent's stacks under it, and
	 a thread that finished in the child freed its stack from under the
	 parent.  So the child's thread list is cut down to the forking
	 thread: the others are never scheduled and never cleaned up (their
	 stacks are freed by the parent).  They are marked fork_gone, so
	 joining one that hadn't finished gives ESRCH, and taken off any
	 mutex or condition variable they were waiting on, so a signal or an
	 unlock in the child reaches the child's own threads.  Not for
	 vfork, whose child shares the parent's memory.  (In a fork child
	 all this is in the child's copy of application space:
	 SharedUnixLibrary puts the parent's back when the child exits.)  */
      if (isfork && gbl->pthread_system_running)
	{
	  pthread_t self = __pthread_running_thread;

	  for (pthread_t th = __pthread_thread_list; th != NULL; th = th->next)
	    {
	      pthread_t *link = NULL;

	      if (th == self)
		continue;
	      th->fork_gone = 1;
	      if ((th->state == STATE_COND_WAIT
		   || th->state == STATE_COND_TIMED_WAIT) && th->cond)
		link = &th->cond->waiting;
	      else if (th->mutex)
		/* Set exactly while it is on the mutex's list, including
		   when it has been woken but hasn't run yet to take itself
		   off (lock.c).  */
		link = &th->mutex->waiting;
	      for (; link && *link; link = &(*link)->nextwait)
		if (*link == th)
		  {
		    *link = th->nextwait;
		    break;
		  }
	    }
	  if (self->joined && self->joined->fork_gone)
	    self->joined = NULL;
	  __pthread_thread_list = self;
	  self->next = NULL;
	  gbl->pthread_num_running_threads = 1;
	}
#endif

      if (gbl->pthread_system_running)
        __pthread_atfork_callparentchild (0);

      /* Record the fact that this child process was the result of
	 fork().  */
      gbl->sulproc->status.forked = 1;
    }
  else
    {
      /* We are the parent (including the case when sul_fork failed).  */

#ifdef __ARM_EABI__
      /* Put back the stack the child shared (see fork_save_stack).  This
	 function's own frame is below the saved part.  */
      if (fork_stack_copy)
	{
	  memcpy (fork_stack_at, fork_stack_copy, fork_stack_size);
	  free (fork_stack_copy);
	  fork_stack_copy = NULL;
	}
#endif

      /* Reset the DDEUtils' Prefix variable to the value before the fork,
         in case the child has changed it. */
      if (dde_prefix)
        {
          (void) SWI_DDEUtils_Prefix (dde_prefix);
          free ((void *)dde_prefix);
	  dde_prefix = NULL;
        }

      /* Disable escape if necessary (in case the child enabled it).  */
      if (gbl->escape_disabled)
        SWI_OS_Byte (229, 1, 0, NULL, NULL);

      /* Restore RISC OS in/out redirection.
         When the stdout of our child process was a DEV_PIPE, we need to rewind it to
	 to point where we exec'ed the child so we can read its output.  */
      int prev_fh_in, prev_fh_out;
      const _kernel_oserror *err;
      /* 2026 (P81): what the child's exec recorded.  After a vfork it is
	 also in this program's variables; after a fork only in the RMA
	 block (__ul_exec_redir): the child's writes to application space
	 went when this one's was put back.  So a fork's parent never put
	 its redirection back or patched the closed handle: the forked
	 command that failed took the parent's stdout file with it
	 (Octave's async system, 10 Dec).  */
      struct __ul_exec_redir *r = __ul_exec_redir;
      int use_r = r != NULL && r->set;
      int saved_in = use_r ? r->saved_in : gbl->changeredir0;
      int saved_out = use_r ? r->saved_out : gbl->changeredir1;
      int rewind = use_r ? r->rewind : gbl->rewindpipeoffset;
      const char *out_path = gbl->ul_out_pathname;
      if (use_r)
	out_path = r->path[0] ? r->path : NULL;
      int closed = use_r ? r->handle : __ul_exec_out_handle;
      if ((err = SWI_OS_ChangeRedirection (saved_in, saved_out,
					   &prev_fh_in, &prev_fh_out)) == NULL)
	{
	  /* The following is a hack for non-RISC OS 6 kernels when we've
	     exec'd non-UL binaries under IO redirection.  Those kernels will
	     close any handle we gave OS_ChangeRedirection.
	     We're reopening and patching our underlying RISC OS file handle.
             Note we only do this for the out handle as for the in handle we
             don't know where in the stream we should seek.  */
	  if (out_path != NULL && prev_fh_out == 0)
	    {
	      /* 2026 (P80, Octave's gap 24): the handle that was closed
		 is the one the child's exec redirected output to: the
		 child's fd 1.  That is often not the parent's fd 1: for
		 popen (cmd, "r") it is the pipe.  Patching the parent's
		 fd 1, as before, sent all its later output into the pipe
		 file and left its own stdout file open for good (once a
		 popen'd command failed: the kernel closes the handles on
		 an error).  So every descriptor of the parent on the
		 closed handle gets the new one, and no other.  */
	      (void) SWI_OS_Find_Open (OSFIND_OPENUP, out_path, &prev_fh_out);
	      if (prev_fh_out != 0)
		{
		  struct __sul_process *sp = gbl->sulproc;
		  for (unsigned int x = 0; x < sp->maxfd; x++)
		    {
		      struct __unixlib_fd *fd = getfd (x);
		      if (fd->devicehandle
			  && (fd->devicehandle->type == DEV_RISCOS
			      || fd->devicehandle->type == DEV_PIPE)
			  && (int) fd->devicehandle->handle == closed)
			fd->devicehandle->handle = (void *) prev_fh_out;
		    }
		  __fs_past_end_forget (prev_fh_out);
		  __off_t extent;
		  if (SWI_OS_Args_GetExtent (prev_fh_out, &extent) == NULL)
		    (void) SWI_OS_Args_SetFilePtr (prev_fh_out, extent);
		}
	    }

	  if (rewind != -1)
	    (void) SWI_OS_Args_SetFilePtr (prev_fh_out, rewind);
	}
      if (gbl->ul_out_pathname != NULL)
	{
	  free ((void *)gbl->ul_out_pathname);
	  gbl->ul_out_pathname = NULL;
	}
      __ul_exec_out_handle = -1;
      gbl->rewindpipeoffset = -1;
      if (r != NULL)
	{
	  __ul_exec_redir = r->prev;
	  (void) _swix (OS_Module, _INR (0, 2), 7, 0, r);
	}
      else if (redir_aside != NULL)
	{
	  __ul_exec_redir = redir_aside;
	  redir_aside = NULL;
	}

      if (gbl->pthread_system_running)
        {
          __pthread_start_ticker ();
          __pthread_atfork_callparentchild (1);
        }

      /* Raise SIGCHLD because the child process has now terminated
         or stopped.  The default action is to ignore this.  */
      if (pid != -1)
        raise (SIGCHLD);
    }

  /* sul_fork can only fail due to lack of memory.  */
  if (pid == -1)
    (void)__set_errno (ENOMEM);

  return pid;
}

