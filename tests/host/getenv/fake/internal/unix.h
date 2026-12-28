/* Copyright (c) 2026 Andrew Youll.  */
/* Host test shim.  */
#include <pthread.h>
#define __UNIX_ENV_PREFIX "UnixEnv$"
#define PTHREAD_UNSAFE
struct fake_global { int pthread_system_running; };
extern struct fake_global __ul_global;
extern void __pthread_disable_ints (void);
extern void __pthread_enable_ints (void);
