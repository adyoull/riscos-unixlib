/* Copyright (c) 2026 Andrew Youll.  */
/* if_nametoindex, if_indextoname, if_nameindex, if_freenameindex.
   2026 (P101): new, for the OpenJDK port (java.net.NetworkInterface).

   An interface's index is its place (1, 2, ...) among the distinct
   names in the Internet module's SIOCGIFCONF list, which it keeps in
   the order the interfaces were attached: the same for each call while
   the interfaces don't change.  */

#include <errno.h>
#include <net/if.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#include <internal/unix.h>

/* The distinct names, IF_NAMESIZE bytes each (NUL-terminated), in
   *NAMES (malloc'd); their number, or -1 with errno set.  */
static int
if_names (char **names)
{
  *names = NULL;
  int s = socket (AF_INET, SOCK_DGRAM, 0);
  if (s < 0)
    return -1;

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
  close (s);

  /* At most one name per entry, and each entry is at least this big.  */
  int most = ifc.ifc_len / (int) (offsetof (struct ifreq, ifr_ifru)
				  + sizeof (struct sockaddr)) + 1;
  char *list = malloc ((size_t) most * IF_NAMESIZE);
  if (list == NULL)
    {
      free (buf);
      return __set_errno (ENOMEM);
    }
  int n = 0;
  for (int off = 0; off + (int) offsetof (struct ifreq, ifr_ifru)
		    + (int) sizeof (struct sockaddr) <= ifc.ifc_len; )
    {
      const struct ifreq *ifr = (const struct ifreq *) (buf + off);
      const struct sockaddr *sa = &ifr->ifr_addr;
      int salen = sa->sa_len > sizeof (struct sockaddr)
		  ? sa->sa_len : (int) sizeof (struct sockaddr);
      off += offsetof (struct ifreq, ifr_ifru) + salen;

      char name[IF_NAMESIZE];
      memcpy (name, ifr->ifr_name, IF_NAMESIZE);
      name[IF_NAMESIZE - 1] = '\0';
      if (name[0] == '\0')
	continue;
      int k;
      for (k = 0; k < n; k++)
	if (strcmp (list + k * IF_NAMESIZE, name) == 0)
	  break;
      if (k == n && n < most)
	memcpy (list + n++ * IF_NAMESIZE, name, IF_NAMESIZE);
    }
  free (buf);
  *names = list;
  return n;
}

unsigned int
if_nametoindex (const char *ifname)
{
  if (ifname == NULL)
    return 0;
  int save = errno;
  char *names;
  int n = if_names (&names);
  unsigned int index = 0;
  for (int k = 0; k < n && index == 0; k++)
    if (strncmp (names + k * IF_NAMESIZE, ifname, IF_NAMESIZE) == 0)
      index = k + 1;
  free (names);
  if (n >= 0)
    {
      if (index == 0)
	(void) __set_errno (ENXIO);	/* (as glibc: errno ENODEV/ENXIO) */
      else
	(void) __set_errno (save);
    }
  return index;
}

char *
if_indextoname (unsigned int ifindex, char *ifname)
{
  if (ifname == NULL)
    {
      (void) __set_errno (EINVAL);
      return NULL;
    }
  char *names;
  int n = if_names (&names);
  if (n < 0)
    return NULL;
  char *result = NULL;
  if (ifindex >= 1 && ifindex <= (unsigned int) n)
    {
      memcpy (ifname, names + (ifindex - 1) * IF_NAMESIZE, IF_NAMESIZE);
      result = ifname;
    }
  else
    (void) __set_errno (ENXIO);
  free (names);
  return result;
}

/* One allocation: the array (ended by {0, NULL}), then the names.  */
struct if_nameindex *
if_nameindex (void)
{
  char *names;
  int n = if_names (&names);
  if (n < 0)
    return NULL;
  struct if_nameindex *ix = malloc ((size_t) (n + 1) * sizeof (*ix)
				    + (size_t) n * IF_NAMESIZE);
  if (ix == NULL)
    {
      free (names);
      (void) __set_errno (ENOBUFS);
      return NULL;
    }
  char *to = (char *) (ix + n + 1);
  for (int k = 0; k < n; k++)
    {
      memcpy (to + k * IF_NAMESIZE, names + k * IF_NAMESIZE, IF_NAMESIZE);
      ix[k].if_index = k + 1;
      ix[k].if_name = to + k * IF_NAMESIZE;
    }
  ix[n].if_index = 0;
  ix[n].if_name = NULL;
  free (names);
  return ix;
}

void
if_freenameindex (struct if_nameindex *ptr)
{
  free (ptr);
}
