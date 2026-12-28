/* Copyright (c) 2026 Andrew Youll.  */
/* Host test shim for pthread/key.c and pthread/keydest.c: just what they
   use, with the field names of UnixLib's own structures.  */
#ifndef FAKE_PTHREAD_H
#define FAKE_PTHREAD_H
typedef int pthread_key_t;
#define PTHREAD_KEYS_MAX 1024
#define PTHREAD_DESTRUCTOR_ITERATIONS 50
struct __pthread_key
{
  pthread_key_t keyid;
  union { const void *constvalue; void *nonconst; } value;
  void (*destructor) (void *);
  struct __pthread_key *next;
};
struct __pthread_thread
{
  struct __pthread_key *keys;
  struct __pthread_key *key_cache;
};
typedef struct __pthread_thread *pthread_t;
extern pthread_t __pthread_running_thread;
extern int __pthread_disable_ints (void);
extern int __pthread_enable_ints (void);
extern int pthread_key_create (pthread_key_t *, void (*) (void *));
extern int pthread_key_delete (pthread_key_t);
extern int pthread_setspecific (pthread_key_t, const void *);
extern void *pthread_getspecific (pthread_key_t);
extern void __pthread_key_calldestructors (void);
#endif
