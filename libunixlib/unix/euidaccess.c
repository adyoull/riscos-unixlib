/* euidaccess ()
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P68): GNU: access () with the effective user and group IDs.
   RISC OS has one user, so the same as access ().  */

#include <unistd.h>

int
euidaccess (const char *name, int type)
{
  return access (name, type);
}
