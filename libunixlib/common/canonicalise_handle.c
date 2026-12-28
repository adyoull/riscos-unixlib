/* Canonicalise handle.
   Copyright (c) 2011 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include <internal/local.h>
#include <internal/os.h>

char *
__canonicalise_handle (int fhandle)
{
  size_t bufsize;
  const _kernel_oserror *err;

  /* 2026 (P149): first straight into a buffer big enough for most names,
     one OS_Args 7 rather than two (one for the size, one for the name).
     The caller frees it, as before.  */
  enum { FIRST_TRY = 1024 };
  char *first = malloc (FIRST_TRY);
  if (first != NULL)
    {
      size_t more = 1;
      /* Only with the name's terminator in the buffer (review: a filing
	 system that left r5 as it was would otherwise be believed).  */
      if ((err = SWI_OS_Args_Canonicalise (fhandle, first, FIRST_TRY,
					   &more)) == NULL
	  && more == 0 && memchr (first, '\0', FIRST_TRY) != NULL)
	return first;
      free (first);
      /* Too long, or an error: the old way, as before (review: a filing
	 system might refuse a short buffer).  */
    }

  if ((err = SWI_OS_Args_Canonicalise (fhandle, NULL, 0,
				       &bufsize)) != NULL)
    {
      __ul_seterr (err, EOPSYS);
      return NULL;
    }

  char *rslt = malloc (bufsize);
  if (rslt == NULL)
    return NULL;

  if ((err = SWI_OS_Args_Canonicalise (fhandle, rslt, bufsize, NULL)) != NULL)
    {
      free (rslt);
      __ul_seterr (err, EOPSYS);
      return NULL;
    }

  return rslt;
}

