/* access ()
 * Copyright (c) 2000-2006 UnixLib Developers
 * Copyright (c) 2026 Andrew Youll.
 */

#include <errno.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <pthread.h>
#include <unixlib/local.h>
#include <internal/dev.h>
#include <internal/unix.h>

int
access (const char *path, int mode)
{
  struct stat stats;

  PTHREAD_UNSAFE

  /* 2026 (P146): a RISC OS file's stat without the inode number, which
     access doesn't use (a canonicalise and more).  Anything else (a
     device) through stat as before.  */
  int r;
  if (__getdevtype (path, __get_riscosify_control ()) == DEV_RISCOS)
    {
      memset (&stats, 0, sizeof (stats));
      r = __fsstat_ino (path, &stats, 0);
    }
  else
    r = stat (path, &stats);
  if (r)
    return -1;

  /* Clear any bad bits.  */
  mode &= (X_OK | W_OK | R_OK);

  /* Write access.  */
  if (mode & W_OK)
    if (!(stats.st_mode & (S_IWUSR | S_IWGRP)))
      return __set_errno (EACCES);

  /* Read/execute access.  */
  if (mode & (R_OK | X_OK))
    if (!(stats.st_mode & (S_IRUSR | S_IXUSR | S_IRGRP | S_IXGRP)))
      return __set_errno (EACCES);

  return 0;
}
