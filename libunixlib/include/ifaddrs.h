/* Copyright (c) 2026 Andrew Youll.  */
/*
 * getifaddrs, freeifaddrs: the network interfaces and their addresses.
 * 2026 (P97): new in riscos-unixlib, for the OpenJDK port
 * (java.net.NetworkInterface).  The layout is glibc's (and the BSDs').
 */

#ifndef __IFADDRS_H
#define __IFADDRS_H 1

#ifndef __UNIXLIB_FEATURES_H
#include <features.h>
#endif

#include <sys/socket.h>

__BEGIN_DECLS

struct ifaddrs
{
  struct ifaddrs *ifa_next;	/* the next, or NULL */
  char *ifa_name;		/* its name, e.g. "lo0" */
  unsigned int ifa_flags;	/* IFF_ flags (net/if.h) */
  struct sockaddr *ifa_addr;	/* its address */
  struct sockaddr *ifa_netmask;	/* its netmask */
  union
  {
    struct sockaddr *ifu_broadaddr;	/* with IFF_BROADCAST */
    struct sockaddr *ifu_dstaddr;	/* with IFF_POINTOPOINT */
  } ifa_ifu;
#ifndef ifa_broadaddr
# define ifa_broadaddr ifa_ifu.ifu_broadaddr
#endif
#ifndef ifa_dstaddr
# define ifa_dstaddr ifa_ifu.ifu_dstaddr
#endif
  void *ifa_data;		/* NULL here */
};

/* A list of the interfaces with an IPv4 address, in *IFAP; 0, or -1 and
   errno.  Give it back with freeifaddrs.  */
extern int getifaddrs (struct ifaddrs **__ifap) __THROW;
extern void freeifaddrs (struct ifaddrs *__ifa) __THROW;

__END_DECLS

#endif
