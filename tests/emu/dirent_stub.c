/* Copyright (c) 2026 Andrew Youll.  */
/* Entry points for tests/emu/dirent_test.py (P189).  Not a RISC OS
   program.  */
#define __UL_RAW_RUNNING_THREAD 1
#include <dirent.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unixlib/local.h>
#include <internal/unix.h>

int __riscosify_control;
static struct __sul_process proc;
static struct __pthread_thread thread;
static char heap[0x400000] __attribute__ ((aligned (8)));
static size_t used;

void *malloc (size_t n)
{
  size_t at = used;
  used += (n + 7) & ~7u;
  return used > sizeof heap ? NULL : memset (heap + at, 0xA5, n);
}
void free (void *p) { (void) p; }

void
t_init (int control)
{
  __ul_global.sulproc = &proc;
  __ul_global.pagesize = 4096;
  __pthread_running_thread = &thread;
  __riscosify_control = control;
  if (control == 0)
    __sfixinit ("c:h");
}
int t_flag_noprocess (void) { return __RISCOSIFY_NO_PROCESS | __RISCOSIFY_NO_SUFFIX | __RISCOSIFY_NO_REVERSE_SUFFIX; }
DIR *t_opendir (const char *n) { return opendir (n); }
const char *t_readdir (DIR *d) { struct dirent *e = readdir (d); return e ? e->d_name : NULL; }
long t_telldir (DIR *d) { return telldir (d); }
void t_seekdir (DIR *d, long p) { seekdir (d, p); }
void t_rewinddir (DIR *d) { rewinddir (d); }
int t_closedir (DIR *d) { return closedir (d); }
