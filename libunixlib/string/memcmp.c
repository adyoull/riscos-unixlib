/* memcmp (), bcmp ()
 * Copyright (c) 2000-2008 UnixLib Developers
 * Copyright (c) 2026 Andrew Youll.
 *
 * 2026 (C5): a word at a time when both blocks have the same alignment
 * (it was about 5 instructions a byte).  Same results as before: the
 * difference of the first bytes that differ.
 */

#include <string.h>
#include <strings.h>
#include <stdint.h>
#include <internal/wordstr.h>
#include <internal/neon.h>

/* The word-at-a-time compare (C5), for short blocks, processors without
   NEON and the end of long blocks.  */
static inline __attribute__ ((always_inline)) int
memcmp_words (const unsigned char *p1, const unsigned char *p2, size_t n)
{
  if (__UL_SAMEALIGN (p1, p2))
    {
      while (n != 0 && !__UL_ALIGNED (p1))
	{
	  if (*p1 != *p2)
	    return *p1 - *p2;
	  p1++, p2++, n--;
	}
      const __ul_word_t *w1 = (const __ul_word_t *) p1;
      const __ul_word_t *w2 = (const __ul_word_t *) p2;
      while (n >= 16 && w1[0] == w2[0] && w1[1] == w2[1]
	     && w1[2] == w2[2] && w1[3] == w2[3])
	w1 += 4, w2 += 4, n -= 16;
      while (n >= 4 && *w1 == *w2)
	w1++, w2++, n -= 4;
      p1 = (const unsigned char *) w1;
      p2 = (const unsigned char *) w2;
    }

  for (; n != 0; p1++, p2++, n--)
    if (*p1 != *p2)
      return *p1 - *p2;
  return 0;
}

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
/* 2026 (C11): long blocks 16 bytes a time with NEON, at any alignment
   of either; the chunk that differs, and the rest, as before.  Out of
   line, and reached by a tail call, so that short calls set up no stack
   frame.  */
static int __attribute__ ((noinline))
memcmp_long (const unsigned char *p1, const unsigned char *p2, size_t n)
{
  if (__ul_neon ())
    {
      /* A stretch at a time, up to the nearer page boundary of the two
	 blocks rounded up to whole 16-byte chunks, after loads from ARM
	 code of each block's first and last byte in it: a 16-byte NEON
	 load running into a stack page ARMEABISupport hasn't mapped yet
	 kills the program (M3).  So no page is touched more than 15
	 bytes past what has been compared.  */
      while (n >= 16)
	{
	  size_t len = 0x1000 - ((uintptr_t) p1 & 0xFFF);
	  size_t len2 = 0x1000 - ((uintptr_t) p2 & 0xFFF);
	  if (len > len2)
	    len = len2;
	  len = (len + 15) & ~(size_t) 15;
	  if (len > n)
	    len = n & ~(size_t) 15;
	  (void) *(volatile const unsigned char *) p1;
	  (void) *(volatile const unsigned char *) (p1 + len - 1);
	  (void) *(volatile const unsigned char *) p2;
	  (void) *(volatile const unsigned char *) (p2 + len - 1);
	  size_t done = (const unsigned char *)
	    __ul_neon_memcmp16 (p1, p2, len / 16) - p1;
	  p1 += done, p2 += done, n -= done;
	  if (done != len)
	    break;
	}
    }
  return memcmp_words (p1, p2, n);
}
#endif

int
memcmp (const void *s1, const void *s2, size_t n)
{
  const unsigned char *p1 = s1;
  const unsigned char *p2 = s2;

#if defined(__ARM_EABI__) && !defined(__TARGET_SCL__)
  if (n >= 64)
    return memcmp_long (p1, p2, n);
#endif
  return memcmp_words (p1, p2, n);
}
strong_alias (memcmp, bcmp)
