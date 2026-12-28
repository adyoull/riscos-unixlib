/* vasprintf ()
   Copyright (c) 2026 UnixLib Developers.
   Copyright (c) 2026 Andrew Youll.  */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 2026 (P165, from riscos-mesa, 22 Dec): this was libiberty's, which walked
   the format itself to guess the length and took every integer as an int:
   after a %lld or %llx (or a %a, %F, %zu, %jd...) the next %s was read from
   the wrong place, and strlen crashed (panfrost's "modifier=0x%llx%s%s").
   Now vsnprintf gives the length, so the two can't disagree.  Most strings
   fit in BUF and are formatted once.  */
int
__vasprintf (char **result, const char *format, va_list args)
{
  char buf[256];
  va_list ap;

  va_copy (ap, args);
  int len = vsnprintf (buf, sizeof (buf), format, ap);
  va_end (ap);

  *result = NULL;
  if (len < 0)
    return -1;
  char *s = malloc ((size_t) len + 1);
  if (s == NULL)
    return -1;
  if ((size_t) len < sizeof (buf))
    memcpy (s, buf, (size_t) len + 1);
  else if (vsnprintf (s, (size_t) len + 1, format, args) != len)
    {
      free (s);
      return -1;
    }
  *result = s;
  return len;
}
weak_alias (__vasprintf, vasprintf)
