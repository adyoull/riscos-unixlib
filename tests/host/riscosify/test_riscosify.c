/* Copyright (c) 2026 Andrew Youll.  */
/* Host test for common/riscosify.c (__riscosify): Unix names to RISC OS
   names, with no RISC OS underneath (no UnixFS$ directories, no MimeMap,
   no files), so only the name rules are checked. The vectors are the
   examples in riscosify.c's own comments, plus (2026) names starting with
   a run of slashes, which mean one "/" (riscos-gtk: Claws Mail made
   "///RAM::RamDisc0.$/Textfile.txt" from a file:/// URI).  */
extern void __sdirinit (void);
#include <pwd.h>
#include <stdio.h>
#include <string.h>
#include <unixlib/local.h>

_kernel_oserror err = { 1, "no RISC OS here" };
_kernel_oserror *_kernel_swi (int n, _kernel_swi_regs *i, _kernel_swi_regs *o)
{ (void) n; (void) i; (void) o; return &err; }
_kernel_oserror *__os_swi (int n, int *r) { (void) n; (void) r; return &err; }
/* (P83) Objects that "exist": NAME=TYPE pairs (1 file, 2 directory);
   none unless a test sets them.  */
static const char *const *fake_objects;
_kernel_oserror *SWI_OS_File_ReadCatInfo (const char *f, unsigned *a, unsigned *b,
					  unsigned *c, unsigned *d, unsigned *e)
{
  (void) b; (void) c; (void) d; (void) e;
  for (const char *const *o = fake_objects; o && *o; o += 2)
    if (!strcmp (*o, f))
      {
	*a = (unsigned) (o[1][0] - '0');
	return NULL;
      }
  if (fake_objects)
    {
      *a = 0;			/* not found */
      return NULL;
    }
  return &err;
}
int __get_riscosify_control (void) { return 0; }
struct passwd *__pwddefault (void)
{
  static struct passwd p = { "user", "", 0, 0, "", "/home", "" };
  return &p;
}

static int checks, failures;

static void
t (const char *in, const char *want)
{
  char buf[256];
  const char *got = __riscosify (in, 0, 0, buf, sizeof buf, NULL) ? buf : "(NULL)";
  checks++;
  if (strcmp (got, want) != 0)
    {
      failures++;
      printf ("FAIL: %-36s -> %-28s want %s\n", in, got, want);
    }
}

int
main (void)
{
  __sfixinit ("c:cc:f:h:i:ii:l:o:p:s:y");	/* as unix/features.c */
  __sdirinit ();
  /* From riscosify.c's comments (behaviour before 2026, unchanged).  */
  t ("/idefs::hd/$/fred/preset/s", "idefs::hd.$.fred.preset.s");
  t ("/idefs::hd/$/fred/preset.s", "idefs::hd.$.fred.s.preset");
  t ("/HostFS:$/jo.html", "HostFS:$.jo/html");
  t ("/arm/rname.c", "$.arm.c.rname");
  t ("/<GCC$Dir>/config", "<GCC$Dir>.config");
  t ("/gcc:/libgcc.o", "gcc:o.libgcc");
  t ("/gcc:libgcc.o", "gcc:o.libgcc");
  t ("/dev/tty", "tty:");
  t ("RAM::RamDisc0.$.Textfile/txt", "RAM::RamDisc0.$.Textfile/txt");

  /* A run of leading slashes is one "/".  */
  t ("///RAM::RamDisc0.$/Textfile.txt", "RAM::RamDisc0.$.Textfile/txt");
  t ("//RAM::RamDisc0.$/Textfile.txt", "RAM::RamDisc0.$.Textfile/txt");
  t ("/RAM::RamDisc0.$/Textfile.txt", "RAM::RamDisc0.$.Textfile/txt");
  t ("////idefs::hd/$/fred/preset/s", "idefs::hd.$.fred.preset.s");
  t ("///HostFS:$/jo.html", "HostFS:$.jo/html");
  t ("///<GCC$Dir>/config", "<GCC$Dir>.config");
  t ("//gcc:/libgcc.o", "gcc:o.libgcc");
  t ("///arm/rname.c", "$.arm.c.rname");
  t ("///dev/tty", "tty:");

  /* 2026 (P83): NAME/<suffix> with no such RISC OS object, when NAME is
     a directory: the Unix "c" inside it (Octave's gap 17); otherwise
     the RISC OS name, as before.  */
  t ("run/c", "run/c");				/* nothing exists */
  static const char *const run_dir[] = { "run", "2", NULL };
  fake_objects = run_dir;
  t ("run/c", "run.c");				/* "run" is a directory */
  t ("run/c/partC.m", "run.c.partC/m");	/* as before */
  t ("getopt/c", "getopt/c");			/* no "getopt" directory */
  static const char *const both[] = { "run", "2", "run/c", "1", NULL };
  fake_objects = both;
  t ("run/c", "run/c");				/* the RISC OS file exists */
  static const char *const run_file[] = { "run", "1", NULL };
  fake_objects = run_file;
  t ("run/c", "run/c");				/* "run" is a file */
  fake_objects = NULL;

  /* 2026 (P85): a hidden file named like a suffix isn't swapped.  */
  t (".h", "/h");
  t ("dir/.c", "dir./c");
  t ("x.h", "h.x");
  t (".octaverc", "/octaverc");

  printf ("riscosify: %d checks, %d failed\n", checks, failures);
  return failures != 0;
}
