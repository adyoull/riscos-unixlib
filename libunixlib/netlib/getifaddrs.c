/* Copyright (c) 2026 Andrew Youll.  */
/* getifaddrs, freeifaddrs.
   2026 (P97): new, for the OpenJDK port (java.net.NetworkInterface).

   The Internet module's SIOCGIFCONF lists each interface's addresses as
   4.4BSD does: a name, then a sockaddr of sa_len bytes (at least
   sizeof (struct sockaddr)).  Each IPv4 address becomes one entry, with
   its flags, netmask and broadcast or point-to-point address from the
   per-interface ioctls.  */

#include <errno.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#include <internal/unix.h>

/* One allocation per entry: the entry, its name and its addresses.  */
struct ifa_block
{
  struct ifaddrs ifa;
  char name[IFNAMSIZ + 1];
  struct sockaddr_in addr, netmask, other;
};

static int
copy_in (struct sockaddr_in *to, const struct sockaddr *from)
{
  if (from->sa_family != AF_INET)
    return 0;
  memset (to, 0, sizeof (*to));
  memcpy (to, from, sizeof (*to));
  to->sin_len = sizeof (*to);
  return 1;
}

int
getifaddrs (struct ifaddrs **ifap)
{
  if (ifap == NULL)
    return __set_errno (EINVAL);
  *ifap = NULL;

  int s = socket (AF_INET, SOCK_DGRAM, 0);
  if (s < 0)
    return -1;

  /* Ask with a bigger buffer until the list fits with room to spare.  */
  struct ifconf ifc;
  char *buf = NULL;
  int size = 1024;
  for (;;)
    {
      char *nbuf = realloc (buf, size);
      if (nbuf == NULL)
	{
	  free (buf);
	  close (s);
	  return __set_errno (ENOMEM);
	}
      buf = nbuf;
      ifc.ifc_len = size;
      ifc.ifc_buf = buf;
      if (ioctl (s, SIOCGIFCONF, &ifc) < 0)
	{
	  int err = errno;
	  free (buf);
	  close (s);
	  return __set_errno (err);
	}
      if (ifc.ifc_len + (int) sizeof (struct ifreq) * 2 < size
	  || size >= 256 * 1024)
	break;
      size *= 2;
    }

  struct ifaddrs *head = NULL, **tail = &head;
  for (int off = 0; off + (int) offsetof (struct ifreq, ifr_ifru)
		    + (int) sizeof (struct sockaddr) <= ifc.ifc_len; )
    {
      const struct ifreq *ifr = (const struct ifreq *) (buf + off);
      const struct sockaddr *sa = &ifr->ifr_addr;
      int salen = sa->sa_len > sizeof (struct sockaddr)
		  ? sa->sa_len : (int) sizeof (struct sockaddr);
      off += offsetof (struct ifreq, ifr_ifru) + salen;

      struct ifa_block *b = calloc (1, sizeof (*b));
      if (b == NULL)
	{
	  freeifaddrs (head);
	  free (buf);
	  close (s);
	  return __set_errno (ENOMEM);
	}
      if (!copy_in (&b->addr, sa))
	{
	  free (b);		/* not IPv4 (a link-level address) */
	  continue;
	}
      memcpy (b->name, ifr->ifr_name, IFNAMSIZ);
      b->ifa.ifa_name = b->name;
      b->ifa.ifa_addr = (struct sockaddr *) &b->addr;

      struct ifreq q;
      memset (&q, 0, sizeof (q));
      memcpy (q.ifr_name, ifr->ifr_name, IFNAMSIZ);
      if (ioctl (s, SIOCGIFFLAGS, &q) == 0)
	b->ifa.ifa_flags = (unsigned short) q.ifr_flags;
      memset (&q.ifr_ifru, 0, sizeof (q.ifr_ifru));
      if (ioctl (s, SIOCGIFNETMASK, &q) == 0)
	{
	  /* (A netmask may come back with family 0.)  */
	  q.ifr_netmask.sa_family = AF_INET;
	  if (copy_in (&b->netmask, &q.ifr_netmask))
	    b->ifa.ifa_netmask = (struct sockaddr *) &b->netmask;
	}
      if (b->ifa.ifa_flags & (IFF_BROADCAST | IFF_POINTOPOINT))
	{
	  memset (&q.ifr_ifru, 0, sizeof (q.ifr_ifru));
	  int req = (b->ifa.ifa_flags & IFF_POINTOPOINT)
		    ? SIOCGIFDSTADDR : SIOCGIFBRDADDR;
	  if (ioctl (s, req, &q) == 0 && copy_in (&b->other, &q.ifr_addr))
	    b->ifa.ifa_broadaddr = (struct sockaddr *) &b->other;
	}
      *tail = &b->ifa;
      tail = &b->ifa.ifa_next;
    }

  free (buf);
  close (s);
  *ifap = head;
  return 0;
}

void
freeifaddrs (struct ifaddrs *ifa)
{
  while (ifa != NULL)
    {
      struct ifaddrs *next = ifa->ifa_next;
      free (ifa);		/* the block starts with it */
      ifa = next;
    }
}
