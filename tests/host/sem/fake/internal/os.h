/* Copyright (c) 2026 Andrew Youll.  */
/* Host test stub: <internal/os.h> (P134: sem.c includes it always, for
   __ul_clock_os; test_sem.c defines it, with a simulated clock).  */
#include <time.h>
extern clock_t __ul_clock_os (void);
