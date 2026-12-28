/* Copyright (c) 2026 Andrew Youll.  */
/* Host test shim (P74).  */
struct __pthread_callevery_block { volatile int pthread_worksemaphore; };
struct ul_global { int pthread_system_running; int executing_signalhandler;
		   struct __pthread_callevery_block *pthread_callevery_rma; };
extern struct ul_global __ul_global;
