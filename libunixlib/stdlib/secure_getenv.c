/* secure_getenv ()
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P68): GNU: getenv (), except in a set-user-ID or set-group-ID
   program, which RISC OS doesn't have; so always getenv ().  */

#include <stdlib.h>

char *
secure_getenv (const char *name)
{
  return getenv (name);
}
