/* Copyright (c) 2026 Andrew Youll.  */
/* Host test prelude: rename the few calls the fake RISC OS provides
   (system headers first, so their declarations keep the real names). */
#include <stddef.h>
#include <pthread.h>
#include <time.h>
#include <stdlib.h>
#include <unistd.h>
int fake_yield (void);
long fake_clock (void);
char *fake_getenv (const char *);
int fake_getpid (void);
#define pthread_yield fake_yield
/* pthread/heldwait.c, linked in: the hold is modelled by the fakes.  */
void fake_testcancel (void);
#define pthread_testcancel fake_testcancel
void __pthread_enable_ints (void);
void __pthread_disable_ints (void);
int __pthread_held_wait (int);
#define clock fake_clock
/* (P69) The library's own timing reads __ul_clock_os (), clock () as it
   was: the same fake clock here.  */
#define __ul_clock_os fake_clock
#define getenv fake_getenv
#define getpid fake_getpid
