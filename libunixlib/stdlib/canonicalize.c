/* canonicalize_file_name ()
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P68): GNU: realpath () into a buffer of its own, which the caller
   frees.  */

#include <stdlib.h>

char *
canonicalize_file_name (const char *name)
{
  return realpath (name, NULL);
}
