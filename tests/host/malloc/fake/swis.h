/* Copyright (c) 2026 Andrew Youll.  */
#define OS_Find 0x0D
#define OS_Args 0x09
#define OS_GBPB 0x0C
#define OS_ReadVarVal 0x23
#define _IN(n) (1u<<(n))
#define _INR(a,b) 0
#define _OUT(n) 0
#define _OUTR(a,b) 0
typedef struct { int errnum; char errmess[252]; } _kernel_oserror;
_kernel_oserror *_swix (int, unsigned int, ...);
