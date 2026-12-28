/* Copyright (c) 2026 Andrew Youll.  */
/* P64: <signal.h> on its own declares pthread_kill with pthread_t known;
   <stdio.h> still brings what the part-way <pthread.h> brought.  */
#include <signal.h>
int k (pthread_t t) { return pthread_kill (t, SIGINT); }
