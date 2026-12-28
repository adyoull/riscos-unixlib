/* Copyright (c) 2026 Andrew Youll.  */
/* Host test shim (P74).  */
extern volatile int __ul_mwc_on;
extern void __pthread_wake (pthread_t thread);
extern void __pthread_block (void);
extern int __ul_mwc_owner_gone (pthread_t thread);
extern int __pthread_held (void);
