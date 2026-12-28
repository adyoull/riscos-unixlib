/* get_nprocs (), get_nprocs_conf ()
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P71): <sys/sysinfo.h>, as glibc.  One function to a file.  */

#include <sys/sysinfo.h>
#include <unistd.h>

int
get_nprocs (void)
{
  long n = sysconf (_SC_NPROCESSORS_ONLN);
  return n > 0 ? (int) n : 1;
}

int
get_nprocs_conf (void)
{
  long n = sysconf (_SC_NPROCESSORS_CONF);
  return n > 0 ? (int) n : 1;
}
