/* The structures of the Socket SWIs, as the Internet module has them.  With
   64-bit pointers (LP64) the program's msghdr, iovec and ifconf are larger,
   so the wrappers in sys/socket.h give the module 32-bit copies.  The buffers
   they point to must be below 4GB.
   Copyright (c) 2026 Rad Restoration.  */
#ifndef __INTERNAL_SOCKET32_H
#define __INTERNAL_SOCKET32_H
#ifdef __LP64__

#include <stdint.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/uio.h>

struct __iovec32 { uint32_t base, len; };
struct __msghdr32
{
  uint32_t name, namelen, iov;
  int32_t iovlen;
  uint32_t control, controllen;
  int32_t flags;
};
struct __ifconf32 { int32_t len; uint32_t buf; };
/* struct ifconf (net/if.h, which not every file that includes this one can see) */
struct __ifconf64 { int len; void *buf; };

/* the most vectors in one call, as Linux has it */
#define __IOV_LIMIT 1024

static __inline__ void __attribute__ ((always_inline))
__iov_to_32 (struct __iovec32 *__to, const struct iovec *__from, int __count)
{
  for (int i = 0; i < __count; i++)
    {
      __to[i].base = (uint32_t) (uintptr_t) __from[i].iov_base;
      __to[i].len = __from[i].iov_len > 0xffffffffu ? 0xffffffffu : (uint32_t) __from[i].iov_len;
    }
}

static __inline__ void __attribute__ ((always_inline))
__msghdr_to_32 (struct __msghdr32 *__to, const struct msghdr *__from, const struct __iovec32 *__iov)
{
  __to->name = (uint32_t) (uintptr_t) __from->msg_name;
  __to->namelen = __from->msg_namelen;
  __to->iov = (uint32_t) (uintptr_t) __iov;
  __to->iovlen = __from->msg_iovlen;
  __to->control = (uint32_t) (uintptr_t) __from->msg_control;
  __to->controllen = __from->msg_controllen;
  __to->flags = __from->msg_flags;
}

#endif /* __LP64__ */
#endif
