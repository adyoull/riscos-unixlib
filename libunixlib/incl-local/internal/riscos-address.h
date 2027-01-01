/* A pointer as RISC OS has it, and back. SWI registers and the other values
   shared with RISC OS are 32 bits; a program's memory is below 4GB, so
   __RA loses nothing. An address from RISC OS may be above 2GB: __RP takes it
   as unsigned, so that it isn't sign-extended with 64-bit pointers.
   Copyright (c) 2026 Rad Restoration.  */
#ifndef __INTERNAL_RISCOS_ADDRESS_H
#define __INTERNAL_RISCOS_ADDRESS_H
#define __RA(p) ((__UINT32_TYPE__) (__UINTPTR_TYPE__) (p))
#define __RP(a) ((void *) (__UINTPTR_TYPE__) (__UINT32_TYPE__) (a))
#endif
