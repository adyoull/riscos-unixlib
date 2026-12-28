/* Copyright (c) 2026 Andrew Youll.  */
/* Host test shim.  */
#include <errno.h>
struct __pthread_callevery_block { volatile int pthread_worksemaphore; };
struct ul_global
{
  int pthread_system_running;
  int executing_signalhandler;
  struct __pthread_callevery_block *pthread_callevery_rma;
};
extern struct ul_global __ul_global;
static inline int __set_errno (int val) { errno = val; return -1; }
/* (P69) The library's own centisecond clock (clock () as it was).  */
extern clock_t __ul_clock_os (void);

