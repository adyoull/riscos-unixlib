/* Copyright (c) 2026 Andrew Youll.  */
/* Host test shim.  */
typedef struct { int errnum; char errmess[252]; } _kernel_oserror;
#define OS_ReadVarVal 0x23
#define EOPSYS 200
extern _kernel_oserror *__os_swi (int, int *);
extern void __ul_seterr (const _kernel_oserror *, int);
#define __set_errno(e) (errno = (e))
