/* 2026 (C11): does the processor have NEON?  Asked once, of VFPSupport.
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <swis.h>
#include <internal/neon.h>

/* 0 not yet asked, 1 yes, -1 no.  */
int __ul_neon_state;

int
__ul_neon_check (void)
{
  int mvfr0, mvfr1;

  /* VFPSupport_Features 0: r1 = MVFR0, r2 = MVFR1.  MVFR1 bits 8-11 are
     the Advanced SIMD loads and stores, bits 12-15 its integer
     instructions (as sys/_syslib.s checks at start-up for a NEON
     build).  */
  if (_swix (VFPSupport_Features, _IN(0)|_OUTR(1,2), 0, &mvfr0, &mvfr1) != NULL
      || (mvfr1 & 0xf00) == 0 || (mvfr1 & 0xf000) == 0)
    return __ul_neon_state = -1, 0;
  return __ul_neon_state = 1;
}
