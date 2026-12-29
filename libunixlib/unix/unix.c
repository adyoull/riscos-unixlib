/* UnixLib process initialisation and finalisation.
   Copyright (c) 2002-2015 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <ctype.h>
#include <limits.h>
#include <locale.h>
#include <unistd.h>
#include <fcntl.h>
#include <swis.h>
#include <termios.h>
#include <time.h>
#include <fpu_control.h>
#include <sys/param.h>
#include <sys/wait.h>
#include <signal.h>

#include <unixlib/local.h>
#include <internal/fd.h>
#include <internal/local.h>
#include <internal/os.h>
#include <internal/unix.h>
#include <internal/sigstate.h>
#include <internal/swiparams.h>
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
#  include <internal/mwc.h>
#endif
#include <internal/machine-gmon.h>
#include <pthread.h>

/*#define DEBUG 1*/
#ifdef DEBUG
#  include <sys/debug.h>
#endif

static void initialise_unix_io (void);
static void check_fd_redirection (const char *filename,
				  unsigned int fd_to_replace);
static int get_fd_redirection (const char *redir);
static void get_io_redir (const char *cli);
static int verify_redirection (const char *redirection);
static const char *find_redirection_type (const char *command_line,
					  char redirection_type);
static void convert_command_line (struct proc *process, const char *cli,
				  int cli_size);

static void __badr (unsigned int fd) __attribute__ ((__noreturn__));

/* 2026 (P24, P27): the process whose __exit_status has begun (a vfork
   child's exit has its own process block), and whether that exit has
   reached the heap's removal.  */
static struct __sul_process *exit_proc;
static int exit_heap_gone, exit_agains;

/* 2026 (P105): a vfork child shares this memory, so what its exit
   (_exit after a failed exec) recorded here stayed for the parent: its
   next vfork child, given the freed block's address again, was taken
   for an exit begun before and "left at once" with OS_Exit, which ended
   the parent (the OpenJDK port's ProcessBuilder after a missing
   program); and the thread switcher kept to the child's exit thread
   (P41).  Saved before the vfork and put back in the parent
   (sys/vfork.c); a few levels for a vfork child that vforks.  */
#define EXIT_SAVES 4
static struct
{
  struct __sul_process *proc;
  int heap_gone, agains;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  int begun;
  struct __pthread_thread *thread;
  unsigned int munmaps, munmap_bytes;
#endif
} exit_saved[EXIT_SAVES];
static int exit_saves;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
extern volatile int __ul_exit_begun;
extern struct __pthread_thread *__ul_exit_thread;
extern unsigned int __ul_exit_munmaps, __ul_exit_munmap_bytes;
#endif

void
__ul_exit_state (int save)
{
  if (save)
    {
      if (exit_saves < EXIT_SAVES)
	{
	  exit_saved[exit_saves].proc = exit_proc;
	  exit_saved[exit_saves].heap_gone = exit_heap_gone;
	  exit_saved[exit_saves].agains = exit_agains;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
	  exit_saved[exit_saves].begun = __ul_exit_begun;
	  exit_saved[exit_saves].thread = __ul_exit_thread;
	  exit_saved[exit_saves].munmaps = __ul_exit_munmaps;
	  exit_saved[exit_saves].munmap_bytes = __ul_exit_munmap_bytes;
#endif
	}
      exit_saves++;
    }
  else if (exit_saves > 0)
    {
      if (--exit_saves < EXIT_SAVES)
	{
	  exit_proc = exit_saved[exit_saves].proc;
	  exit_heap_gone = exit_saved[exit_saves].heap_gone;
	  exit_agains = exit_saved[exit_saves].agains;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
	  __ul_exit_begun = exit_saved[exit_saves].begun;
	  __ul_exit_thread = exit_saved[exit_saves].thread;
	  __ul_exit_munmaps = exit_saved[exit_saves].munmaps;
	  __ul_exit_munmap_bytes = exit_saved[exit_saves].munmap_bytes;
#endif
	}
    }
}
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
volatile int __ul_exit_begun;	/* (P31) */
struct __pthread_thread *__ul_exit_thread;	/* (P41) */
unsigned int __ul_exit_munmaps, __ul_exit_munmap_bytes;
#endif

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
/* 2026 (P38): remove the heap's areas, and say in the exit trace whether
   they went.  __dynamic_area_exit removes them only when no forked child
   still shares them (__dynamic_area_refcount reaches 0); otherwise they
   are kept, and the count says how many share them still.  Also how many
   large blocks (P37) were still allocated.  For Strada's areas left
   after one session (5 Dec).  */
static void
exit_trace_heap (int again)
{
  unsigned int big = (unsigned int) __heap_big_blocks;
  __dynamic_area_exit ();
  unsigned int left = __dynamic_area_refcount;
  if (left == 0)
    __ul_mwc_trace (again ? "exit again: heap freed (large blocks)"
			  : "exit: heap freed (large blocks)", big, 0);
  else
    __ul_mwc_trace (again ? "exit again: heap kept, shared with a forked "
			    "child (still sharing, large blocks)"
			  : "exit: heap kept, shared with a forked child "
			    "(still sharing, large blocks)", left, big);
}
#endif

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
/* 2026 (P41): from the start of an exit the thread ticker doesn't take
   this core away from the exit to run another thread of the program,
   which still happens when this thread waits (a join, a mutex, a
   condition) as before.  An atexit handler that closes the Wimp task
   (riscos-gtk's does) could otherwise be preempted by a Wimp pump thread
   whose next Wimp_Poll, no longer a task's, never returns: the program
   stopped part-way through its exit with its files open, the desktop
   carrying on (stg2test exitfn, 5 Dec).  P46: from _exit () and fatal
   exits too (__exit_status).  UnixLib$ExitPin set to 0 keeps the old
   behaviour.  */
static void
exit_pin (void)
{
  if (__ul_exit_thread != NULL)
    return;
  char v[4];
  int len = 0;
  if (!(_swix (OS_ReadVarVal, _INR(0,4) | _OUT(2), "UnixLib$ExitPin",
	       v, sizeof (v) - 1, 0, 3, &len) == NULL
	&& len == 1 && v[0] == '0'))
    __ul_exit_thread = __pthread_running_thread;
}
#endif

/* 2026 (P27): exit () or _Exit () reached again once the exit's teardown
   has begun.  Strada's stage-2 exit (2 Dec, rc17): after "descriptors
   closed", exit (1) was called (UnixLib's error, exception and OS_Exit
   handlers all end in exit (EXIT_FAILURE)), ran the atexit handlers and
   __stdioexit, and that called exit (1) again, 10,814 times, holding
   core 0.  The streams and descriptors are gone by then: go straight to
   the second-time path of __exit_status.  */
static void
exit_during_exit (int status, void *from)
{
  if (exit_proc == NULL || exit_proc != __ul_global.sulproc)
    return;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  __ul_mwc_trace ("exit: exit () during the exit, from", status,
		  (unsigned int) from);
#else
  (void) from;
#endif
  __exit_status (__W_EXITCODE (status & 0xff, 0));
}

/* Only called externally from here - see comment below */
extern void __dsp_exit(void);
extern void __midi_exit(void);	/* 2026: sound/midi.c */

static struct proc ___u;
struct proc *__u = &___u;	/* current process */

char *program_invocation_name, *program_invocation_short_name;

/* 2026: the command line being parsed, for __badr's message.  */
static const char *redir_cli;

static void
__badr (unsigned int fd)
{
  char msg[320];
  snprintf (msg, sizeof (msg),
	    "Bad redirection (descriptor %u, limit %u) in: %.240s", fd,
	    (unsigned int) __ul_global.sulproc->maxfd,
	    redir_cli ? redir_cli : "?");
  __unixlib_fatal (msg);
}

/* strtoul to avoid pulling in global verion for small executables.
   This version is limited to base 10, the first character is known to be
   a digit and has less error checking.  */
unsigned int
__decstrtoui (const char *nptr, const char **end)
{
  unsigned int result = 0;

  do
    result = result * 10 + (*nptr++ - '0');
  while (isdigit (*nptr));
  if (end)
    *end = nptr;

  return result;
}

/* strtoul to avoid pulling in global verion for small executables.
   This version is limited to exactly 2 hexadecimal characters.  */
static char
__hexstrtochar (const char *nptr)
{
  char result;

  if (*nptr >= 'A')
    result = (*nptr - 'A' + 10) << 4;
  else
    result = (*nptr - '0') << 4;

  nptr++;

  if (*nptr >= 'A')
    result += (*nptr - 'A' + 10);
  else
    result += (*nptr - '0');

  return result;
}

/* Free any remaining memory and file descriptors associated with a process */
void
__free_process (struct __sul_process *process)
{
  struct __sul_process *sulproc = __ul_global.sulproc;

  /* Close all file descriptors.  */
  if (process->file_descriptors)
    {
      unsigned int i;
      for (i = 0; i < process->maxfd; i++)
	{
	  struct __unixlib_fd *file_desc;

	  file_desc = (struct __unixlib_fd *)((char *)(process->file_descriptors) + i * process->fdsize);
	  if (file_desc->devicehandle)
	    {
	      /* 2026 (P25): during an exit, a descriptor can be left half
		 made by a thread on another core that MWC_TaskExit killed,
		 with a handle that points nowhere (Strada's web task, 2 Dec:
		 a data abort here, as its exit closed descriptors).  Skip a
		 handle that isn't readable memory rather than fault.  */
	      unsigned int flags = 0;
	      if (_swix (OS_ValidateAddress, _INR(0,1) | _OUT(_FLAGS),
			 file_desc->devicehandle,
			 (char *) file_desc->devicehandle + 16, &flags) != NULL
		  || (flags & _C))
		{
		  file_desc->devicehandle = NULL;
		  continue;
		}
	      __close (file_desc);
	    }
	}

      sulproc->sul_free (sulproc->pid, process->file_descriptors);
      process->file_descriptors = NULL;
    }

  if (process->environ)
    {
      sulproc->sul_free (sulproc->pid, process->environ);
      process->environ = NULL;
    }

  if (process->console)
    {
      if (__atomic_modify (&(process->console->refcount), -1) == 0)
	sulproc->sul_free(sulproc->pid, sulproc->console);
      process->console = NULL;
    }

  if (process->rs423)
    {
      if (__atomic_modify (&(process->rs423->refcount), -1) == 0)
	sulproc->sul_free(sulproc->pid, process->rs423);
      process->rs423 = NULL;
    }

  /* Free all zombie children of this process */
  struct __sul_process *child, *next_child;
  for (child = process->children; child != NULL; child = next_child)
    {
      next_child = child->next_child;
      if (child->status.zombie)
	__free_process (child);
      else
	{
	  /* The child is still running, so we can't free it */
	  child->ppid = 1;
	  child->next_child = NULL;
	}
    }
  process->children = NULL;

  /* If this a process struct from a zombie child, then free it */
  if (process->status.zombie)
    sulproc->sul_free (sulproc->pid, process);
}

/* Initialise the UnixLib world.  Create a new process structure, initialise
   the UnixLib library and parse command line arguments.
   This function is called by __main () in sys/_syslib.s.

   No calls to 'brk', 'sbrk' or 'malloc' should occur before calling
   this function.  */
/* 2026 (P90): see internal/unix.h.  */
unsigned int __ul_cpu_arch1;

void
__unixinit (void)
{
  struct ul_global *gbl = &__ul_global;
  struct __sul_process *sulproc = gbl->sulproc;

#ifdef DEBUG
  debug_printf ("-- __unixinit: new process\n");
#endif

  /* 2026 (P69): clock () counts from here.  */
  __ul_clock_base = __ul_clock_os ();

  /* 2026 (P90, the OpenJDK port): the CPU architecture, for uname (),
     found here on core 0; a thread on another core can't find it.  */
  __ul_cpu_arch1 = __get_cpu_arch () + 1;
  {
    /* 2026 (P109): getauxval's AT_HWCAP, read here on core 0.  */
    extern void __ul_auxv_init (void);
    __ul_auxv_init ();
  }

  /* Calls to 'brk', 'sbrk' or 'malloc' can occur once the call
     to '__resource_initialise' has completed.  */
  __resource_initialise (__u);

  /* Record the initial escape key status. If escape is disabled (as it
     might be if we are being run as an ANSI task from Nettle) then we
     want to ensure the tty driver does not reenable it. */
  SWI_OS_Byte (0xe5, 0, 0xff, &gbl->escape_disabled, NULL);

  /* Initialise the pthread system */
  __pthread_prog_init ();
  __unixlib_signal_initialise (__u);
  /* Initialise ctype tables to the C locale.  */
  __build_ctype_tables (&__locale_global, -2);
  /* Define and initialise the Unix I/O.  */
  initialise_unix_io ();
  __stdioinit ();

  /* When the DDEUtils module is loaded, we can support chdir() without the
     RISC OS CSD being changed. When not loaded, chdir() will work by changing
     CSD for all processes.

     IMPORTANT NOTE: because of bugs in DDEUtils' path processing we don't set
     DDEUtils_Prefix at the beginning of each process.
     Symptoms of these bugs are "ADFS::HardDisc4.$ is a directory" RISC OS
     error when Font_FindFont is done for a font not yet in the font cache.
     These problems are known to be solved in RISC OS Adjust 1.  */
  __u->dde_prefix = __get_dde_prefix ();
#if __UNIXLIB_SET_DDEPREFIX != 0
  if (__u->dde_prefix == NULL)
    (void) SWI_DDEUtils_Prefix ("@");
#endif

  /* Set up the environment */
  if (sulproc->environ)
    {
      /* We have inherited an environment from our parent */
      environ = sulproc->environ;
    }
  else
    {
      /* We have no parent, so populate our environment with a subset of the
	 RISC OS global environment. */
      char *call = NULL;
      int environlen = 10;
      int environentries = 0;

      environ = malloc (environlen * sizeof (char *));
      if (environ == NULL)
	__unixlib_fatal ("Cannot allocate memory for environ");

      do
	{
	  char *value = __getenv_from_os ("*", NULL, 0, &call);
	  if (value)
	    {
	      if (environentries >= environlen)
		{
		  environlen += 10;
		  environ = realloc (environ, environlen * sizeof (char *));
		  if (environ == NULL)
		    __unixlib_fatal ("Cannot allocate memory for environ");
		}
	      environ[environentries++] = value;
	    }
	}
      while (call);

      /* Terminate the list and shrink it to the exact size needed.  */
      environ = realloc (environ, (environentries + 1) * sizeof (char *));
      if (environ == NULL)
	__unixlib_fatal ("Cannot allocate memory for environ");
      environ[environentries] = NULL;
    }

  /* Get command line.  __ul_global.cli's pointing to the command line block
     returned by OS_GetEnv in __main ().  */
#ifdef DEBUG
  debug_printf ("-- __unixinit (getting cli) __ul_global.cli=%s\n", gbl->cli);
#endif

  /* Since the command line limit of RISC OS is only 255 characters,
     extra data can be passed through a DDEUtils buffer setup by the calling
     application.  If such command line information exists, then obtain
     it and append it to our existing command line.  */
  size_t arg_size;
  if (SWI_DDEUtils_GetCLSize (&arg_size) != NULL)
    arg_size = 0;

  /* 2026: the command line ends at its first control character, as the
     PRM has it for OS_GetEnv (CR or LF as well as NUL).  strlen ran on
     to a NUL: after a vfork child's exec, the next program run with a
     shorter command line than an earlier one saw that one's tail after
     its CR, and parsed it as redirection ("Bad redirection").  */
  size_t com_size = 0;
  while ((unsigned char) gbl->cli[com_size] >= ' ')
    com_size++;
  size_t cli_size = com_size + arg_size;
  char *cli = malloc (cli_size + 2);
  if (cli != NULL)
    {
      memcpy (cli, gbl->cli, com_size);
      if (arg_size != 0)
	{
	  /* Append DDEUtils argument line.  */
	  cli[com_size] = ' ';
	  if (SWI_DDEUtils_GetCL (cli + com_size + 1) != NULL)
	    __unixlib_fatal ("Cannot get command line");
	  cli[com_size + 1 + arg_size] = '\0';
	}
      else
	cli[com_size] = '\0';
    }

  /* Set command line length to zero otherwise the next process will also get
     it.  */
  (void) SWI_DDEUtils_SetCLSize (0);

  if (cli == NULL)
    __unixlib_fatal ("Command line too long (not enough memory)");

  /* Find any environment variables that may influence parts of UnixLib's
     decision making.  */
  __runtime_features (cli);

#ifdef DEBUG
  debug_printf ("-- __unixinit: create argv: cli_size=%d\n", cli_size);
#endif
  /* Parse the command line, looking for I/O redirection.  */
  redir_cli = cli;
  get_io_redir (cli);
  redir_cli = NULL;
  /* Convert the command line to a argv block.  */
  convert_command_line (__u, cli, cli_size);
  free (cli);

  /* Determine program_invocation_name and program_invocation_short_name.  */
  program_invocation_name = __u->argv[0];
  if (&__program_name)
    program_invocation_short_name = (char *)__program_name;
  else
    {
      /* argv[0] can be a RISC OS or Unix path.  */
      const int ropath = (__get_riscosify_control () & __RISCOSIFY_NO_PROCESS);
      char *argv0 = __u->argv[0];
      for (char *c = argv0; *c; ++c)
	{
	  if (ropath && (*c == ':' || *c == '.') || !ropath && *c == '/')
	    argv0 = c + 1;
	}
      program_invocation_short_name = argv0;
    }

  /* The libm code requires strict IEEE double precision arithmetic.
     The compiler generates code assuming that the AC bit is turned on.
     See fpu_control.h for further information.  */
  /* _FPU_SETCW (_FPU_IEEE); */
  _FPU_SETCW (_FPU_DEFAULT);

#ifdef DEBUG
  __debug ("__unixinit: process creation complete");
#endif
}

void
exit (int status)
{
  exit_during_exit (status, __builtin_return_address (0));	/* (P27) */
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P17): on another core, core 0 ends the program.  */
  __ul_mwc_exit_if_aux (1, status);
  __ul_exit_begun = 1;		/* (P31) */
  exit_pin ();			/* (P41) */
  /* 2026 (P24): with UnixLib$MWCTrace set, each step of the exit is
     traced (core 0 only; nothing otherwise), to place a program that
     stops while exiting.  */
  __ul_mwc_trace ("exit: atexit and destructors", status,
		  (unsigned int) __pthread_running_thread);
#endif
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P33): an experiment for Strada's close lock (4 Dec), opt-in:
     with UnixLib$ExitTicker set to 0, the thread ticker (and its Wimp
     filters and UpCall 6 handler) stops here, before the atexit handlers
     and destructors run, instead of at the end of the exit.  Threads
     then switch only when one waits or yields; a handler that busy-waits
     for another thread without yielding would hang.  */
  {
    char v[4];
    int len = 0;
    if (__ul_global.pthread_system_running && __pthread_ticker_owner ()
	&& _swix (OS_ReadVarVal, _INR(0,4) | _OUT(2), "UnixLib$ExitTicker",
		  v, sizeof (v) - 1, 0, 3, &len) == NULL
	&& len == 1 && v[0] == '0')
      {
	__pthread_stop_ticker ();
	__ul_mwc_trace ("exit: ticker stopped before the atexit handlers",
			0, 0);
      }
  }
#endif
  /* Execute atexit functions in the reverse order of their
     registration.
     Although this accesses globals, we don't want to disable threads
     whilst calling the functions. Anything calling atexit from an already
     registered function is on dodgy ground anyway. */
  __cxa_finalize (NULL);
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  __ul_mwc_trace ("exit: atexit and destructors done", status,
		  __ul_exit_munmaps);	/* (P31) munmaps so far */
#endif

  _Exit (status);
}

/* ISOC99: Terminate the program with `status' without calling any of
   the functions registered with `atexit'.  */
void
_Exit (int status)
{
  exit_during_exit (status, __builtin_return_address (0));	/* (P27) */
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  __ul_mwc_exit_if_aux (2, status);	/* (P17) */
  __ul_exit_begun = 1;		/* (P31) */
#endif
  /* Close all open streams, write out buffered output data and
     delete tmpfile() temporary files.  */
  __stdioexit ();
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  __ul_mwc_trace ("exit: streams closed", status, 0);
#endif

  /* 2026 (peer review): the low 8 bits, as POSIX has it; a UnixLib
     parent's waitpid sees all of them.  It used to keep only 0-127, so
     exit (128) reported success.  What RISC OS itself is given (where
     128-255 mean a death by signal) is limited in __exit_status.  */
  status = status & 0xff;

  __exit_status (__W_EXITCODE (status, 0));
}

/* POSIX _exit: 'status' is a plain exit code, as for exit().
   2026: in GCCSDK UnixLib _exit itself took a wait status
   (<sys/wait.h> encoding), so a program's _exit(1) was reported to its
   parent as death by signal 1, and _exit(3) as signal 3.  The low 8
   bits, as exit () keeps.  */
void
_exit (int status)
{
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  __ul_mwc_exit_if_aux (2, status);	/* (P17) */
#endif
  __exit_status (__W_EXITCODE (status & 0xff, 0));
}

/* 2026 (P59, from riscos-unixlib-web W47, W47b, by Andrew Youll): the exit
   handler's (__h_exit) way out.  OS_Exit reaches UnixLib's exit handler
   only when something other than UnixLib's own exit calls it (that puts
   the parent's handlers back first): in practice the Wimp's Watchdog,
   when Alt+Break's "Stop" is chosen for the current task.  It calls
   OS_Exit from a callback, so whichever of the program's threads was
   running is stopped at any point: inside malloc, holding a stream's
   lock, half way through changing an object.  This used to call exit
   (EXIT_FAILURE): the atexit functions, the C++ static destructors and
   the stdio flush ran from there, on the 4 KB signal handler stack (which
   nothing checks), with the other threads still being switched to.  A
   big C++ program then hung, with the desktop, or crashed.  Now it ends
   as SIGKILL would on Unix: thread switching stops first (threads on
   other cores are stopped by __exit_status, P17), so the running thread
   is the only one left; then only the releases __exit_status makes: the
   ticker and its filters, the descriptors (sockets closed, so other
   tasks see the end of their connections), the dynamic areas and the
   handlers.  Those that would use the heap (the MallocStats and Profile
   files, an unlinked file's removal) are left out.  A UnixLib parent
   sees SIGKILL.  */
int __unixlib_stopped attribute_hidden;

void
__unixlib_exit_handler (void)
{
  __unixlib_stopped = 1;

  /* W47b: the main thread's VFP context, before any VFP instruction:
     after the Watchdog's error box the task's context isn't the active
     one, and the first VFP instruction on the way out was an undefined
     instruction: SIGILL, then an exit within the exit.  */
  __pthread_vfp_main_context ();

  /* No more thread switches.  __pthread_prog_fini then skips this, and
     still detaches from PThreadTicker and frees the RMA block.  */
  if (__ul_global.pthread_system_running)
    __pthread_stop_ticker ();
  __ul_global.pthread_system_running = 0;

  __exit_status (__W_EXITCODE (0, SIGKILL));
}

static void exit_status_1 (int return_code) __attribute__ ((__noreturn__));

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
/* 2026 (P106): call FN (ARG) on the stack whose top is SP; it never
   returns.  r0 is a clobber, so no input is given in it.  */
static void __attribute__ ((noreturn, noinline))
call_on_stack (void (*fn) (int), int arg, void *sp)
{
  __asm__ volatile ("mov	sp, %2\n\t"
		    "mov	fp, #0\n\t"
		    "mov	r0, %1\n\t"
		    "blx	%0\n\t"
		    : : "r" (fn), "r" (arg), "r" (sp)
		    : "r0", "lr", "memory");
  __builtin_unreachable ();
}

extern int __pmp_mmap_holds (const void *addr, size_t len);

/* Of the signal handler stack's 64 KB (sys/_syslib.s), left for handlers.  */
#define LEAVE_STACK_GAP 0x4000

/* If this runs on a stack in UnixLib's own mmap area, call FN (ARG) on the
   signal handler stack instead (it never returns).  Else return.
   2026 (P194, from Multicore): thread switching must be held off first, and
   FN starts below the top.  The switcher and the delivery of a signal start
   at the top of this stack: a tick wrote over the exit's own frames, and
   core 0 then went on at any address.  The gap is for a callback that
   delivers a signal (Escape, Internet events), which the hold doesn't
   stop.  */
void
__ul_leave_own_stack (void (*fn) (int), int arg)
{
  char here;
  char *top = __ul_global.signalhandler_sp;
  if (top != NULL && __pmp_mmap_holds (&here, 1)
      && !__pmp_mmap_holds (top - 4, 4))
    call_on_stack (fn, arg, (void *) (((unsigned int) top & ~7u)
				      - LEAVE_STACK_GAP));
}

/* 2026 (P24): no other thread runs from here on: the rest of the exit takes
   away what they'd need (the ticker, files, the heap).  A thread switch in
   between (a callback already set by the ticker, say) could leave the exit
   on a thread that never runs again, and the program (a Wimp task whose
   pump thread then loops) holding the machine.  The switcher's semaphore is
   raised for good; it's never lowered.  Not in a fork ()/vfork () child: the
   semaphore is the parent's, whose threads go on afterwards (found on the
   Pi: ForkThreads).
   (P194) It's also the big lock, so with it taken before MWC_TaskExit no
   thread on another core is ended inside malloc, or anything else that
   holds it.  (Core 0 takes the lock over from a thread that has died:
   P94, P125.)  */
static void
exit_hold (void)
{
  /* (Not the second time round: the block the semaphore is in may have
     been freed.)  */
  if (exit_proc != NULL && exit_proc == __ul_global.sulproc)
    return;
  if (__ul_global.pthread_system_running && __pthread_ticker_owner ())
    __pthread_disable_ints ();
}
#endif

/* Final process termination. 'return_code' is a 16-bit
   encoded quantity as defined by <sys/wait.h>.
   Also called via __unixlib_fatal() so don't assume too much.
   2026: was _exit.  */
void
__exit_status (int return_code)
{
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P106): an exit from a thread whose stack is in UnixLib's own
     mmap area (P100's opt-in stacks; riscos-unixlib-web's, W30) ran the
     area's removal on that stack: the removal faulted, the exit "again"
     path then found the heap's count already taken down, and the
     program's heap and mmap areas were left behind (Strada: about 1 GB
     after two sessions, 11 Dec).  The rest of the exit runs on the
     signal handler stack instead (nothing returns to this stack).  On
     another core, core 0 does the exit (first, as before).  */
  __ul_mwc_exit_if_aux (2, WIFSIGNALED (return_code)
			   ? 128 + WTERMSIG (return_code)
			   : WEXITSTATUS (return_code));
  exit_hold ();			/* (P194) */
  __ul_leave_own_stack (exit_status_1, return_code);
#endif
  exit_status_1 (return_code);
}

static void
exit_status_1 (int return_code)
{
  struct ul_global *gbl = &__ul_global;
  struct __sul_process *sulproc = gbl->sulproc;
  int status;

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* 2026 (P17): threads on other cores: from one of them (a fatal error
     there), core 0 ends the program; on core 0, stop them all before
     anything they could use goes (MWC_TaskExit, before __env_riscos).
     The exit status of a signal death isn't kept from an aux thread:
     core 0 exits with the low bits.  */
  __ul_mwc_exit_if_aux (2, WIFSIGNALED (return_code) ? 128 + WTERMSIG (return_code)
			   : WEXITSTATUS (return_code));
  /* 2026 (P46): pinned at once, and the trace (file SWIs, where the
     ticker could switch) only once this process's exit is recorded
     below.  Strada's stage 2 (6 Dec): WebKit's main thread called _exit
     on a worker; core 0's exit traced "exit: status" and then another
     thread's exit (1) began, before this one had marked the process as
     exiting, so neither reached the heap's removal: about 600 MB of the
     task's areas were left.  */
  exit_pin ();
  __ul_exit_begun = 1;		/* (P31) */
#endif

  /* 2026 (P24): a fault while exiting (in the steps below, or in what
     they call) raises a signal whose default action exits again.  The
     second time round the teardown can't be repeated (the thread ticker's
     RMA block is freed, files closed, perhaps the heap gone), and going
     through it again could fault again for ever, holding the machine
     (Strada's stage-2 exit, 2 Dec).  So the second time, put the RISC OS
     handlers back and leave at once.  Per process: a vfork child's exit
     has its own process block, so the parent's later exit isn't taken
     for a second one.  */
  {
    if (sulproc != NULL && exit_proc == sulproc)
      {
	int rc = WIFSIGNALED (return_code) ? (128 | WTERMSIG (return_code))
					   : (WEXITSTATUS (return_code) & 127);
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
	__ul_mwc_trace ("exit: again, so leaving at once", return_code, rc);
#endif
	/* 2026 (P27): the first time back here, remove what would hold
	   the machine or leak if left: the heap's dynamic areas (if the
	   first exit didn't get that far), then, with the RISC OS handlers
	   back, the thread ticker, its Filter Manager filters (rc16's stop:
	   filters into a task that had gone) and UpCall 6 (all of it done
	   at most once).  Not again if that faults.  */
	if (++exit_agains == 1)
	  {
	    if (!exit_heap_gone)
	      {
		exit_heap_gone = 1;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
		exit_trace_heap (1);
#else
		__dynamic_area_exit ();
#endif
	      }
	    __env_riscos ();
	    __pthread_prog_fini ();
	  }
	__env_riscos ();
	_swix (OS_Exit, _INR(0,2), 0, 0x58454241, rc);	/* "ABEX" */
	for (;;)
	  ;
      }
    exit_proc = sulproc;
  }
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  __ul_mwc_trace ("exit: status", return_code,
		  (unsigned int) __pthread_running_thread);
#endif

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* (Thread switching is held off already: exit_hold, in __exit_status.)  */
  __ul_mwc_task_exit ();
#else
  /* 2026 (P24): from here on no other thread runs (see exit_hold).  */
  if (gbl->pthread_system_running && __pthread_ticker_owner ())
    __pthread_disable_ints ();
#endif

  /* 2026 (P52): UnixLib$MallocStats' last line, while the heap is still
     there.  */
  {
    extern void __ul_malloc_stats_exit (void);
    if (!__unixlib_stopped)	/* (P59) */
      __ul_malloc_stats_exit ();
  }
#if !defined(__TARGET_SCL__)
  /* 2026 (P58): UnixLib$Profile's file, however the program ends (P59:
     not when stopped from outside: it uses stdio and the heap).  */
  if (!__unixlib_stopped)
    __pthread_prof_write ();
#endif

#ifndef __ARM_EABI__
  /* Disable profiling. If profiling was not enabled, then this function
     will have nothing to do.  */
  gmon_machine_cleanup ();
#endif

  /* Interval timers must be stopped.  */
  __stop_itimers ();


  /* De-register with DigitalRenderer in case of an exception */
  __dsp_exit();
  __midi_exit();	/* 2026: notes off, if this program used /dev/midi */

  /* Convert the 16-bit return code into an 8-bit equivalent
     for compatibility with RISC OS.

     The exit code:
	if bit 7 == 0
	   bits 0..6 = normal exit code
	else
	  {
	     bits 0..5 = signal number that terminated the process.
	     bit 6 == 1 if process core dumped
	  }
  */

  if (WIFSIGNALED (return_code))
    {
      /* Process terminated with a signal.  */
      status = WTERMSIG (return_code);
      sulproc->status.return_code = 0;
      sulproc->status.signal_exit = 1;
      sulproc->status.signal = status;
      status |= (1 << 7);

      if (WCOREDUMP (return_code))
	{
	  status |= (1 << 6);
	  sulproc->status.core_dump = 1;
	}
      else
	sulproc->status.core_dump = 0;
    }
  else
    {
      status = WEXITSTATUS (return_code);
      sulproc->status.return_code = status;
      sulproc->status.core_dump = 0;
      sulproc->status.signal_exit = 0;
      /* 2026: a UnixLib parent gets all 8 bits from return_code above;
	 RISC OS gets at most 127, as bit 7 means a death by signal.  */
      if (status > 127)
	status = 127;
    }

  /* Reset the DDEUtils' Prefix variable to the value at startup.  */
  if (__u->dde_prefix)
    (void) SWI_DDEUtils_Prefix (__u->dde_prefix);

  /* Re-enable Escape (in case SIGINT handler fired in ttyicanon) */
  if (!gbl->escape_disabled)
    SWI_OS_Byte (229, 0, 0, NULL, NULL);

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  {
    /* 2026 (P57): shared file mappings written back while their
       descriptors are still open.  */
    extern void __ul_mmap_files_exit (void);
    __ul_mmap_files_exit ();
  }
#endif
  __free_process (sulproc);
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  __ul_mwc_trace ("exit: descriptors closed", status, 0);
#endif
  /* 2026 (Z2, from riscos-unixlib-web W18): the running thread's VFP
     context may be in the heap.  */
  __pthread_vfp_main_context ();
  exit_heap_gone = 1;
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  exit_trace_heap (0);
#else
  __dynamic_area_exit ();
#endif
  __env_riscos ();

  /* pthread timers must be stopped.  2026 (P24): last, once the RISC OS
     handlers are back: it frees the RMA block that UnixLib's callback
     handler works from, and a callback could otherwise still come to
     that handler with the block gone.  Switching is held off above, so
     the ticker running until here does nothing.  */
  __pthread_prog_fini ();
#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  /* (P31) What was unmapped since the exit began.  ARMEABISupport frees
     the rest of the task's mappings itself, after this.  */
  __ul_mwc_trace ("exit: munmaps during the exit (count, bytes)",
		  __ul_exit_munmaps, __ul_exit_munmap_bytes);
  __ul_mwc_trace ("exit: to SharedUnixLibrary", status, 0);
#endif

#ifdef DEBUG
  debug_printf ("-- __exit(): Calling sul_exit with return code=%d\n", status);
#endif

  sulproc->sul_exit (sulproc->pid, status);
}

int
__alloc_file_descriptor (int start)
{
  struct ul_global *gbl = &__ul_global;
  struct __sul_process *sulproc = gbl->sulproc;
  unsigned int i;

  PTHREAD_UNSAFE

  /* Look for a spare file descriptor.  */
  for (i = start; i < sulproc->maxfd; i++)
    if (getfd (i)->devicehandle == NULL)
      {
#ifdef DEBUG
	debug_printf ("-- __alloc_file_descriptor: found free descriptor %d\n",
		      i);
#endif
	return i;
      }

  /* Set errno to indicate the unavailability of file handles.  */
  return __set_errno (EMFILE);
}

void
__stop_itimers (void)
{
  struct itimerval new_timer;

  /* Interval timers are not implemented in task windows nor in WIMP
     programs so we don't need to stop them.  */
  if (__get_taskhandle () != 0)
    return;

  /* Stop all interval timers.  */
  new_timer.it_interval.tv_sec = 0;
  new_timer.it_interval.tv_usec = 0;
  new_timer.it_value.tv_sec = 0;
  new_timer.it_value.tv_usec = 0;
  setitimer (ITIMER_REAL, &new_timer, 0);
  setitimer (ITIMER_VIRTUAL, &new_timer, 0);
  setitimer (ITIMER_PROF, &new_timer, 0);
}

/* Define and initialise the Unix I/O.  */
static void
initialise_unix_io (void)
{
  struct __sul_process *sulproc = __ul_global.sulproc;

  if (sulproc->file_descriptors != NULL)
    return;

  sulproc->file_descriptors = sulproc->sul_malloc (sulproc->pid,
						   sulproc->maxfd * sulproc->fdsize);
  if (sulproc->file_descriptors == NULL)
    __unixlib_fatal ("Cannot allocate file descriptor memory");

  /* Set all file descriptors to unallocated status.  */
  for (unsigned int i = 0; i < sulproc->maxfd; i++)
    getfd (i)->devicehandle = NULL;

  /* These are guaranteed to be the first files opened. stdin, stdout and
     stderr will receive file descriptor numbers 0, 1 and 2 respectively.  */

  /* Open a file descriptor for reading from the tty (stdin) and writing to
     the tty (stdout) when there is no CLI redirection done by RISC OS,
     otherwise take RISC OS own files handles as basis for stdin and/or
     stdout.  */
  const _kernel_oserror *err;
  int prev_fh_in, prev_fh_out;
  if ((err = SWI_OS_ChangeRedirection (-1, -1, &prev_fh_in, &prev_fh_out)) != NULL)
    __unixlib_fatal (err->errmess);
  if ((prev_fh_in ? __open_fh (STDIN_FILENO, prev_fh_in, O_RDONLY, 0777)
		  : __open_fn (STDIN_FILENO, "/dev/tty", O_RDONLY, 0777)) < 0)
    __unixlib_fatal ("Cannot open stdin");
  if ((prev_fh_out ? __open_fh (STDOUT_FILENO, prev_fh_out, O_WRONLY | O_CREAT, 0666)
		   : __open_fn (STDOUT_FILENO, "/dev/tty", O_WRONLY | O_CREAT, 0666)) < 0)
    __unixlib_fatal ("Cannot open stdout");

  /* Duplicate the file descriptor for stdout, to create a suitable file
     descriptor for stderr.  */
  if (fcntl (STDOUT_FILENO, F_DUPFD, STDERR_FILENO) < 0)
    __unixlib_fatal ("Cannot open stderr");
}

/* Attempt to re-direct a file descriptor based on the file descriptor
   number that was passed on the command line.  */
static void
check_fd_redirection (const char *filename, unsigned int fd_to_replace)
{
  /* <&- means shut.
     <&[fd] would mean dup this fd.  */

  if (*filename == '-')
    {
      close (fd_to_replace);
      return;
    }

  if (isdigit (*filename))
    {
      unsigned int dup_fd = __decstrtoui (filename, NULL);

      if (dup_fd >= __ul_global.sulproc->maxfd)
	__badr (dup_fd);

      if (dup_fd != fd_to_replace)
	{
	  /* Duplicate the file descriptor.  */
	  dup2 (dup_fd, fd_to_replace);
	}
    }
  else
    __badr ((unsigned int) -1);
}

/* Translate the file descriptor part of [fd]>filename into a number.  */
static int
get_fd_redirection (const char *redir)
{
  unsigned int fd, multiplier;

  /* On entry, *redir will point to either a left or right chevron.  */
  redir--;

  /* Since we're reading the number backwards, we will use a multiplier
     to correctly position the digit into the number.  */
  multiplier = 1;

  fd = 0;
  while (*redir && isdigit (*redir))
    {
      fd += (*redir - '0') * multiplier;
      multiplier *= 10;
      redir--;
    }
  if (fd >= __ul_global.sulproc->maxfd)
    __badr (fd);

  return fd;
}

static const char *
check_io_redir (const char *p, int fd, int mode)
{
  if (isdigit (p[-1]))
    fd = get_fd_redirection (p);
  else if (p[-1] == '>' && isdigit (p[-2]))
    fd = get_fd_redirection (p - 1);

#ifdef DEBUG
  debug_printf ("-- check_io_redir: redirecting fd %d\n", fd);
#endif

  /* Skip any whitespace that precedes the filename e.g '< filename'.  */
  p++; /* skip the '<' */
  while (*p && isspace (*p))
    p++;

  char fn[256];
  char *ptr = fn;
  if (*p == '"')
    {
      /* Filename is double quoted, find the matching ending double quote.  */
      ++p;
      while (ptr != fn + sizeof (fn) && *p != '"')
	{
	  switch (*p)
	    {
	      case '\0':
		__unixlib_fatal ("Wrongly quoted redirection filename");
		break;
	      case '\\':
		++p;
		/* Fall through.  */
	      default:
		*ptr++ = *p++;
		break;
	    }
	}
    }
  else
    {
      /* Search through a string and look for a terminator that is one of
	 NUL, space, newline or carriage-return.  */
      while (ptr != fn + sizeof (fn) && *p != '\0' && *p != ' ')
	*ptr++ = *p++;
    }
  if (ptr == fn + sizeof (fn))
    __unixlib_fatal ("Redirection filename too long");
  *ptr = '\0';

#ifdef DEBUG
  debug_printf ("-- check_io_redir: filename='%s', mode=%08x\n",
		fn, mode);
#endif

  /* Check the >& construct.  */
  if (fn[0] == '&')
    check_fd_redirection (fn + 1, fd);
  else
    {
      /* Close the file descriptor, if it was defined and open.  */
      if (!BADF (fd))
	__close (getfd (fd));

      fd = __open_fn (fd, fn, mode, 0666);
      if (fd < 0)
	{
	   char failure[300];
	   snprintf (failure, sizeof (failure),
		     "Cannot open %s for I/O redirection", fn);
	   __unixlib_fatal (failure);
	}

      if (((mode & O_WRONLY) || (mode & O_RDWR)) && ! (mode & O_TRUNC))
	/* Seek to the end of the file, because we are appending.  */
	lseek (fd, 0, SEEK_END);
    }
  return p;
}

static void
get_io_redir (const char *cli)
{
  /* By default, we redirect file descriptor 0 (stdin).  */
#ifdef DEBUG
  debug_printf ("-- get_io_redir: checking <\n");
#endif
  for (const char *p = cli; (p = find_redirection_type (p, '<')) != NULL; ++p)
    {
      /* A redirector `<>' means read/write.  */
      int mode = (p[1] == '>') ? O_RDWR : O_RDONLY;
      p = check_io_redir (p, STDIN_FILENO, mode);
      /* 2026: a filename at the end of the line leaves p on the NUL; the
	 ++p would step past it and look for redirections in whatever is
	 in memory after the command line ("Bad redirection" at random,
	 from what an earlier program left in application space).  */
      if (*p == '\0')
	break;
    }
  
  /* By default, we redirect file descriptor 1 (stdout).  */
  const int mode = O_WRONLY | O_CREAT;
#ifdef DEBUG
  debug_printf ("-- get_io_redir: checking >\n");
#endif
  for (const char *p = cli; (p = find_redirection_type (p, '>')) != NULL; ++p)
    {
      if (p[-1] != '<')
	{
	  /* p might point to:
	     1. >
	     2. >>
	     3. 2>
	     4. 2>>
	  */
	  if (isdigit (p[0]))
	    ++p;
	  if (p[0] == '>' && p[1] == '>')
	    p = check_io_redir (++p, STDOUT_FILENO, mode);
	  else if (p[0] == '>')
	    p = check_io_redir (p, STDOUT_FILENO, mode | O_TRUNC);
	  if (*p == '\0')
	    break;		/* (2026: as above) */
	}
    }
}

/* Verify that 'redirection' is actually pointing to a redirection
   operator. Return 0 if it is not, return 1 if it is.  */
static int
verify_redirection (const char *redir)
{
#ifdef DEBUG
  debug_printf ("-- verify_redirection: %s\n", redir);
#endif

  /* So we've found a re-direction operator.  We must watch out
     for the filename <spec$dir>.file since these chevrons so not
     refer to re-direction.  */

  /* Check for special 'give away' character sequences that we can
     be sure are re-direction operators:
	1. >>
	2. >&[a number]
	3. <&[a number]
	4. >&-
	5. <&-
	6. <>
	7. >[space]
	8. <[space]
	9. [a number]>
	10. [a number]<
	11. [a number]<>

     Without the [a number] >& can refer to the start of a valid
     RISC OS pathname.  */
  if (redir[0] == '>' && redir[1] == '>')
    return 1;

  if (redir[1] == '&'
      && (redir[2] == '-' || isdigit (redir[2])))
    return 1;


  /* This should match:
     "2>foo"
     "2<foo"
  */
  int x = 0;
  if (isdigit (redir[x]))
    {
      while (redir[x] && isdigit (redir[x]))
	x++;

      if (redir[x] == '<' || redir[x] == '>')
	return 1;
    }

  if (redir[0] == '<')
    {
      const char *t = redir;

      /* Check for a construct like <<spec$dir>.file.  or for `<>'  */
      if (redir[1] == '<' || redir[1] == '>')
	return 1;

      while (*t && *t != ' ' && *t != '>')
	t++;

      /* If there's no right chevron on the rest of the cli, then we
	 must have a proper re-direction operator.  */
      if (*t == '\0' || *t == ' ')
	return 1;

      /* It was a RISC OS filename.  */
      return 0;
    }

  /* The output re-direction operator (right chevron) is very easy
     to check.  The only position in which it can appear is in the
     middle of a RISC OS filename e.g. <spec$dir>.file.  If there
     is a space before this chevron, then it *must* be referring
     to a re-direction operator.

     An array index of -1 is safe here, because it is impossible for
     a right chevron to appear at the start of the command line
     (unless you are the idiot who regularly uses > for a filename). */
  if (redir[0] == '>' && redir[-1] == ' ')
    return 1;

  return 0;
}

static const char *
find_redirection_type (const char *cmdline, char redirection_type)
{
  const char * const org_cmdline = cmdline;

  while (1)
    {
      /* Look for redirection operator `redirection_type'.  */
      while (*cmdline && *cmdline != redirection_type)
	{
	  while (*cmdline && *cmdline != redirection_type
		 && *cmdline != '"' && *cmdline != '\'')
	    cmdline++;

	  if (*cmdline == '"')
	    {
	      /* Skip over anything in double quotes */
	      cmdline++;
	      while (*cmdline && *cmdline != '"')
		cmdline++;
	      if (*cmdline == '"')
		cmdline++;
	    }
	  else if (*cmdline == '\'')
	    {
	      /* Skip over anything in single quotes, unless it is an
		 apostrophe in a filename */
	      cmdline++;
	      if (cmdline[-2] == ' ')
		{
		  while (*cmdline && *cmdline != '\'')
		    cmdline++;
		  if (*cmdline == '\'')
		    cmdline++;
		}
	    }
	}

      if (*cmdline == '\0')
	/* Operator `redirection_type' doesn't exist.  */
	return NULL;

      /* Cope with "2> foobar" */
      while (cmdline != org_cmdline && isdigit (cmdline[-1]))
	cmdline --;

      if (verify_redirection (cmdline))
	return cmdline;
      /* Skip a character otherwise we loop on <foo$bar>.  */
      cmdline ++;
    }
}

/* Convert a command line that is contained as a single string, with
   arguments delimited by spaces, into a zero terminated string with
   index markers.  */
static void
convert_command_line (struct proc *process, const char *cli, int cli_size)
{
  /* A temporary buffer for the command line arguments, holds a
     particular argument prior to it being added to the argv array.  */
  char *temp = (char *) malloc (cli_size + 1);

  int argc = 0;
  char **argv = (char **) malloc ((argc + 2) * sizeof (char *));
  if (temp == NULL || argv == NULL)
    goto fatal;
  while (*cli)
    {
      char *p;

      /* Set to 1 if we are storing an empty argument, for example
	 -classpath ''  */
      int empty_arg = 0;

      /* Skip any white space.  */
      while (isspace (*cli))
	cli++;

      /* Finish if we have reached the end of the command line.  */
      if (*cli == '\0')
	break;

      p = temp;

      /* We check for *cli != NULL here because of a command line like:
	    main 5>fred

	 verify_redirection will catch this and move cli onto the
	 terminating character (in this case, the null).  NULL is not
	 a space, so we'd start writing garbage into the argv array.  */
      while (*cli && ! isspace (*cli))
	{
	  /* Don't check for a redirection operator in the first argument
	     because that is the program name.  */
	  if (argc != 0 && verify_redirection (cli))
	    {
	      /* We don't add redirection operators to the argument list.
		 So skip all characters up until the next real argument.  */

	      /* We have to watch out for stuff like:
		   1. <> filename
		   2. < filename
		   3. > filename
		   4. >> filename.  */

	      /* Just incrementing cli by one here converts a <> filename
		 into a > filename.  We're not interested in the re-direction
		 stuff anyway.  */
	      while (*cli && isdigit (*cli))
		cli++;

	      if ((cli[0] == '<' || cli[0] == '>') && cli[1] == '>')
		cli++;

	      if (cli[1] == ' ')
		{
		  /* Skip the chevron.  */
		  cli++;

		  /* Skip any initial whitespace after the chevron.  */
		  while (*cli && isspace (*cli))
		    cli++;
		}

	      /* By the time we've reached here, we should have >filename
		 or just filename.  */

	      /* Skip the filename bit after the chevron.  */
	      while (*cli && !isspace (*cli))
		cli++;
	    }
	  else if (*cli == '\\')
	    {
	      /* Escape character.  */
	      switch (*++cli)
		{
		case '\0':
		  break;

		case 'x':
		  if (cli[1] == '\0' || cli[2] == '\0')
		    break;

		  *p++ = __hexstrtochar (cli + 1);
		  cli += 3;
		  break;
		default:
		  *p++ = *cli++;
		}
	    }
	  else if (*cli == '\"')
	    {
	      /* Argument is enclosed in double-quotes.  */

	      /* Skip first quote.  */
	      cli++;
	      /* Keep copying characters into the argv_string until we reach
		 the terminating quotation mark.  */
	      while (*cli != '\0' && *cli != '\"')
		{
		  /* Look out for escape characters.  */
		  if (*cli == '\\')
		    {
		      switch (*++cli)
			{
			case '\0':
			  break;

			case 'x':
			  if (cli[1] == '\0' || cli[2] == '\0')
			    break;

			  *p++ = __hexstrtochar (cli + 1);
			  cli += 3;
			  break;
			default:
			  *p++ = *cli++;
			}
		    }
		  else
		    *p++ = *cli++;
		}
	      /* If we've finished on the quotation mark then skip over it.  */
	      if (*cli == '\"')
		{
		  if (cli[-1] == '\"')
		    empty_arg = 1;
		  cli++;
		}
	    }
	  else if (*cli == '\'' && isspace(cli[-1]))
	    {
	      /* The argument is contained within single quotes. We also
		 hackily check for a space before it - this avoids problems
		 with filenames with apostrophes in them.  */
	      cli++;
	      while (*cli != '\0' && *cli != '\'')
		{
		  if (cli[0] == '\\' && cli[1] == 'x' && cli[2] && cli[3])
		    {
		      /* Sort out escape sequences that are added by UnixLib */
		      *p++ = __hexstrtochar (cli + 2);
		      cli += 4;
		    }
		  else
		    *p++ = *cli++;
		}
	      /* If we've finished on the single quote mark, then skip it.  */
	      if (*cli == '\'')
		{
		  if (cli[-1] == '\'')
		    {
		      /* The argument was given as an empty argument.
			 A circumstance like this occurs with commands like
			    -classpath ''
			 We must therefore store an empty argument.
		      */
		      empty_arg = 1;
		    }
		  cli++;
		}
	    }
	  else
	    *p++ = *cli++;
	}

      *p = '\0';
      /* We have now reached a space delimiter.  Add the argument to
	 the argv list, if one was actually made.  */
      if (p != temp || empty_arg)
	{
	  argc ++;
	  argv = (char **) realloc (argv, (argc + 1) * sizeof (char *));
	  argv[argc - 1] = strdup (temp);
	  if (argv == NULL || argv[argc - 1] == NULL)
	    goto fatal;
	}
    }

  /* Set the last item to NULL */
  argv[argc] = NULL;

  free (temp);

  /* Convert the process filename, either to a RISC OS full path, either
     to an Unix full path.
     Note that there is a fundamental problem in any pre RISC OS 6 version
     when you start a process via a temporary FS selection and that the
     current FS get taken instead.  Use "/ADFS::MyDisc.$.my_risc_os_process"
     or "run ADFS::MyDisc.$.my_risc_os_process" instead of
     "ADFS::MyDisc.$.my_risc_os_process" to avoid this problem.  */
  const char *canon_argv0 = __canonicalise_path (argv[0], "Run$Path");
  if (canon_argv0 == NULL)
    goto fatal;

  const char *input_argv0;
  int filetype;
  int objtype, loadaddr;
  if (SWI_OS_File_ReadCatInfo (canon_argv0, &objtype, &loadaddr, NULL, NULL,
			       NULL) != NULL
      || objtype != 1)
    {
#ifdef DEBUG
      __os_print ("WARNING: cannot stat() process filename\r\nDid you use a temporary FS used to startup? If so, better use '*run' instead.\r\n");
#endif
      filetype = __RISCOSIFY_FILETYPE_NOTFOUND;
      /* Use the uncanonicalised argv[0] as input for unixify.  */
      input_argv0 = argv[0];
    }
  else
    {
      filetype = (loadaddr & 0xfff00000U) == 0xfff00000U ? (loadaddr >> 8) & 0xfff : __RISCOSIFY_FILETYPE_NOTFOUND;
      input_argv0 = canon_argv0;
    }

  /* Convert to Unix full path, if needed.  */
  char *uargv0;
  if ((uargv0 = __unixify_std (input_argv0, NULL, 0, filetype)) == NULL)
    goto fatal;

  free ((void *)canon_argv0);
  free (argv[0]);
  argv[0] = uargv0;

  process->argc = argc;
  process->argv = argv;

  return;

fatal:
  __unixlib_fatal ("Failed to process command line");
}
