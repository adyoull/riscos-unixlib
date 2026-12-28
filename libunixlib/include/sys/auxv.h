/* Copyright (c) 2026 Andrew Youll.  */
/* getauxval.
   2026 (P109): new in riscos-unixlib, for libraries that ask the CPU's
   features as on Linux (pixman, libjpeg-turbo, libwebp...).  RISC OS
   has no auxiliary vector: the values are UnixLib's, read on core 0 when
   the program starts, so asking needs no SWI (a thread on another core,
   MWC, would wait for core 0).  */

#ifndef __SYS_AUXV_H
#define __SYS_AUXV_H 1

#include <features.h>

#ifndef AT_NULL
#define AT_NULL		0
#endif
#ifndef AT_PAGESZ
#define AT_PAGESZ	6
#endif
#ifndef AT_UID
#define AT_UID		11
#endif
#ifndef AT_EUID
#define AT_EUID		12
#endif
#ifndef AT_GID
#define AT_GID		13
#endif
#ifndef AT_EGID
#define AT_EGID		14
#endif
#ifndef AT_PLATFORM
#define AT_PLATFORM	15
#endif
#ifndef AT_HWCAP
#define AT_HWCAP	16
#endif
#ifndef AT_CLKTCK
#define AT_CLKTCK	17
#endif
#ifndef AT_SECURE
#define AT_SECURE	23
#endif
#ifndef AT_HWCAP2
#define AT_HWCAP2	26
#endif

/* AT_HWCAP's bits, as Linux gives them on 32-bit ARM.  */
#define HWCAP_ARM_SWP		1
#define HWCAP_ARM_HALF		2
#define HWCAP_ARM_THUMB		4
#define HWCAP_ARM_26BIT		8
#define HWCAP_ARM_FAST_MULT	16
#define HWCAP_ARM_FPA		32
#define HWCAP_ARM_VFP		64
#define HWCAP_ARM_EDSP		128
#define HWCAP_ARM_JAVA		256
#define HWCAP_ARM_IWMMXT	512
#define HWCAP_ARM_CRUNCH	1024
#define HWCAP_ARM_THUMBEE	2048
#define HWCAP_ARM_NEON		4096
#define HWCAP_ARM_VFPv3		8192
#define HWCAP_ARM_VFPv3D16	16384
#define HWCAP_ARM_TLS		32768
#define HWCAP_ARM_VFPv4		65536
#define HWCAP_ARM_IDIVA		131072
#define HWCAP_ARM_IDIVT		262144
#define HWCAP_ARM_VFPD32	524288
#define HWCAP_ARM_LPAE		1048576
#define HWCAP_ARM_EVTSTRM	2097152

/* The kernel's names (<asm/hwcap.h> on Linux), for code that uses them.  */
#ifndef HWCAP_NEON
#define HWCAP_NEON		HWCAP_ARM_NEON
#endif
#ifndef HWCAP_VFP
#define HWCAP_VFP		HWCAP_ARM_VFP
#endif
#ifndef HWCAP_VFPv3
#define HWCAP_VFPv3		HWCAP_ARM_VFPv3
#endif
#ifndef HWCAP_VFPv4
#define HWCAP_VFPv4		HWCAP_ARM_VFPv4
#endif

__BEGIN_DECLS

/* The value of TYPE, or 0 with errno ENOENT if there is none.  */
extern unsigned long int getauxval (unsigned long int __type) __THROW;

__END_DECLS

#endif
