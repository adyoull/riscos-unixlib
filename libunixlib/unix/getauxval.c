/* Copyright (c) 2026 Andrew Youll.  */
/* getauxval.
   2026 (P109): new, see <sys/auxv.h>.  */

#include <errno.h>
#include <sys/auxv.h>
#include <time.h>
#include <unistd.h>
#include <swis.h>

#include <internal/unix.h>

static unsigned long int hwcap;
static const char *platform = "v7l";

/* At start-up, on core 0 (unix/unix.c, after __ul_cpu_arch1).  */
void
__ul_auxv_init (void)
{
  unsigned int arch = __ul_cpu_arch1 ? __ul_cpu_arch1 - 1 : 0;
  unsigned long int h = HWCAP_ARM_HALF | HWCAP_ARM_THUMB
			| HWCAP_ARM_FAST_MULT;
  if (__ul_global.cpu_flags & 1)	/* __CPUCAP_HAVE_SWP (asm_dec.s) */
    h |= HWCAP_ARM_SWP;
  if (arch >= 5)
    h |= HWCAP_ARM_EDSP;
  if (arch >= 6)
    h |= HWCAP_ARM_TLS;

  /* VFPSupport_Features 0: r1 = MVFR0, r2 = MVFR1.  */
  int mvfr0, mvfr1;
  if (_swix (VFPSupport_Features, _IN(0) | _OUTR(1,2), 0, &mvfr0, &mvfr1)
      == NULL)
    {
      h |= HWCAP_ARM_VFP;
      if (arch >= 7 && (mvfr0 & 0xf00) != 0)	/* double precision */
	h |= HWCAP_ARM_VFPv3;
      if ((mvfr0 & 0xf) == 2)			/* 32 registers */
	h |= HWCAP_ARM_VFPD32;
      else if (h & HWCAP_ARM_VFPv3)
	h |= HWCAP_ARM_VFPv3D16;
      if ((mvfr1 & 0xf0000000) != 0)		/* fused multiply-add */
	h |= HWCAP_ARM_VFPv4;
      if ((mvfr1 & 0xf00) != 0 && (mvfr1 & 0xf000) != 0)
	h |= HWCAP_ARM_NEON;			/* as string/neon.c */
    }
  hwcap = h;
  platform = arch >= 8 ? "v8l" : arch == 7 ? "v7l" : arch == 6 ? "v6l"
	     : arch == 5 ? "v5l" : "v4l";
}

unsigned long int
getauxval (unsigned long int type)
{
  switch (type)
    {
    case AT_HWCAP:
      return hwcap;
    case AT_HWCAP2:
      return 0;
    case AT_PAGESZ:
      return 4096;
    case AT_CLKTCK:
      return CLOCKS_PER_SEC;
    case AT_PLATFORM:
      return (unsigned long int) platform;
    case AT_SECURE:
      return 0;
    case AT_UID:
      return getuid ();
    case AT_EUID:
      return geteuid ();
    case AT_GID:
      return getgid ();
    case AT_EGID:
      return getegid ();
    }
  (void) __set_errno (ENOENT);
  return 0;
}
