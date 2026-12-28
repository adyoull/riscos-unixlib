/* Copyright (c) 2026 Andrew Youll.  */
/* Entry points for tests/emu/rolpsr_test.py (P188).  Not a RISC OS
   program.  */
#define __UL_RAW_RUNNING_THREAD 1
#include <string.h>
#include <pthread.h>
#include <internal/unix.h>
#include <internal/mwc.h>

static struct __pthread_thread thread;
extern int __ul_bkl_protect_slow (unsigned int);
extern void __ul_bkl_disable_slow (void);

void
t_init (void *block, void *pvops)
{
  __ul_global.pthread_callevery_rma = block;
  __ul_global.pthread_system_running = 1;
  __ul_global.pvops = pvops;
  __pthread_running_thread = &thread;
  __ul_mwc_on = 1;
}

int t_protect (void) { return __ul_bkl_protect_slow (0); }
void t_disable (void) { __ul_bkl_disable_slow (); }
void t_yield (void) { pthread_yield (); }
