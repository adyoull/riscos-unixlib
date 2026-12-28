/* memchr ()
 * Copyright (c) 2000-2008 UnixLib Developers
 * Copyright (c) 2026 Andrew Youll.
 *
 * 2026 (C5): a word at a time once aligned (it was about 2 instructions
 * a byte).  Same results as before.
 */

#include <string.h>
#include <stdint.h>
#include <internal/wordstr.h>
#include <internal/neon.h>

/* The word-at-a-time search (C5), for short blocks, processors without
   NEON and the tail of long blocks.  */
static inline __attribute__ ((always_inline)) void *
memchr_words (const unsigned char *p, unsigned int c, size_t n)
{
  while (n != 0 && !__UL_ALIGNED (p))
    {
      if (*p == c)
	return (void *) p;
      p++, n--;
    }

  const __ul_word_t *w = (const __ul_word_t *) p;
  unsigned int pattern = c * __UL_ONES;
  /* Two words a time, then one.  The second word is only read once the
     first has no match: a caller may give an N larger than the object
     (POSIX: memchr stops at the first match), so nothing past the word
     holding the match is read (review, 2026-11-25).  */
  while (n >= 8)
    {
      if (__UL_HASZERO (w[0] ^ pattern))
	break;
      if (__UL_HASZERO (w[1] ^ pattern))
	{
	  w++, n -= 4;
	  break;
	}
      w += 2, n -= 8;
    }
  if (n >= 4 && !__UL_HASZERO (*w ^ pattern))
    w++, n -= 4;

  for (p = (const unsigned char *) w; n != 0; p++, n--)
    if (*p == c)
      return (void *) p;
  return NULL;
}

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
/* 2026 (C11): long blocks 32 bytes a time with NEON, once the start is
   32-byte aligned; the rest as before.  Out of line, and reached by a
   tail call, so that short calls set up no stack frame.  */
static void * __attribute__ ((noinline))
memchr_long (const unsigned char *p, unsigned int c, size_t n)
{
  if (__ul_neon ())
    {
      while (((uintptr_t) p & 31) != 0)
	{
	  if (*p == c)
	    return (void *) p;
	  p++, n--;
	}
      /* A page at a time: a load from ARM code first maps a stack page
	 ARMEABISupport hasn't mapped yet (M3), and no page past the one
	 holding the match is touched.  */
      const unsigned char *end = p + (n & ~(size_t) 31);
      while (p != end)
	{
	  size_t len = 0x1000 - ((uintptr_t) p & 0xFFF);
	  if (len > (size_t) (end - p))
	    len = end - p;
	  (void) *(volatile const unsigned char *) p;
	  const unsigned char *b = __ul_neon_memchr32 (p, c, len / 32);
	  if (b != NULL)
	    {
	      while (*b != c)
		b++;
	      return (void *) b;
	    }
	  p += len;
	}
      n &= 31;
    }
  return memchr_words (p, c, n);
}
#endif

void *
memchr (const void *s, int c_, size_t n)
{
  const unsigned char *p = s;
  unsigned int c = (unsigned char) c_;

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  if (n >= 96)
    return memchr_long (p, c, n);
#endif
  return memchr_words (p, c, n);
}
