/* get_phys_pages (), get_avphys_pages ()
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P71): <sys/sysinfo.h>, as glibc.  One function to a file.  */

#include <sys/sysinfo.h>

extern int __ul_mem_pages (unsigned int *pagesize, unsigned int *pages,
			   unsigned int *freepages);

long int
get_phys_pages (void)
{
  unsigned int pagesize, pages, freepages;
  if (__ul_mem_pages (&pagesize, &pages, &freepages) != 0)
    return -1;
  return (long int) pages;
}

long int
get_avphys_pages (void)
{
  unsigned int pagesize, pages, freepages;
  if (__ul_mem_pages (&pagesize, &pages, &freepages) != 0)
    return -1;
  return (long int) freepages;
}
