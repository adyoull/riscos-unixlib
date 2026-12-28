/* sysinfo ()
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.

   2026 (P71): <sys/sysinfo.h>, as glibc.  One function to a file.  */

#include <errno.h>
#include <string.h>
#include <swis.h>
#include <sys/sysinfo.h>

#include <internal/os.h>
#include <internal/unix.h>

extern int __ul_mem_pages (unsigned int *pagesize, unsigned int *pages,
			   unsigned int *freepages);

/* The page size, the pages of RAM and the pages in the free pool.  */
int
__ul_mem_pages (unsigned int *pagesize, unsigned int *pages,
		unsigned int *freepages)
{
  int psize, npages, freebytes;
  const _kernel_oserror *err;
  if ((err = _swix (OS_ReadMemMapInfo, _OUTR(0,1), &psize, &npages)) != NULL)
    return __ul_seterr (err, EINVAL);
  if (psize <= 0)
    return __set_errno (EINVAL);
  /* Dynamic area 6 is the free pool.  */
  if (_swix (OS_ReadDynamicArea, _IN(0)|_OUT(1), 6, &freebytes) != NULL)
    freebytes = 0;
  *pagesize = (unsigned int) psize;
  *pages = (unsigned int) npages;
  *freepages = (unsigned int) freebytes / (unsigned int) psize;
  return 0;
}

int
sysinfo (struct sysinfo *info)
{
  unsigned int pagesize, pages, freepages;
  if (info == NULL)
    return __set_errno (EFAULT);
  if (__ul_mem_pages (&pagesize, &pages, &freepages) != 0)
    return -1;
  memset (info, 0, sizeof (*info));
  info->uptime = (long int) ((unsigned long) __ul_clock_os () / 100);
  info->totalram = pages;
  info->freeram = freepages;
  info->procs = 1;
  info->mem_unit = pagesize;
  return 0;
}
