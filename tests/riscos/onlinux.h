/* Copyright (c) 2026 Andrew Youll.  */
/* on_linux (): whether this is RISC OS on Linux (it has the IXSupport
   module), where some native things differ and QEMU makes others slow.  */
#include <stddef.h>
#include <swis.h>
static inline int
on_linux (void)
{
  return _swix (OS_Module, _INR (0, 1), 18, "IXSupport") == NULL;
}
