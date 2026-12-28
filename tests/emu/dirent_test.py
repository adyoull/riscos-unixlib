#!/usr/bin/env python3
# Copyright (c) 2026 Andrew Youll.
"""readdir, telldir and seekdir with OS_GBPB 10's offsets as filing systems
may give them (P189, from fheroes2: Fat32FS), in Unicorn.

  tests/emu/dirent_test.py [build dir]   (default build/work/build)
"""
import os
import random
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
import emulib
from emulib import Machine, SCRATCH

BUILD = sys.argv[1] if len(sys.argv) > 1 else os.path.join(emulib.REPO, "build/work/build")
END = 0xFFFFFFFF
fails = checks = 0


def check(cond, what):
    global fails, checks
    checks += 1
    if not cond:
        fails += 1
        print("FAIL:", what)


class FS:
    """A filing system: DIRS {name: [(leaf, type)]}.  offset (i): what stands
    for "entry I comes next"; most: entries a call; empties: every other call
    reads nothing; last: whether the call with the last entry says -1 (else
    the next one does)."""

    def __init__(self, dirs, offset=lambda i: i, most=1000, empties=False, last=True):
        self.dirs, self.offset, self.most = dirs, offset, most
        self.empties, self.last, self.calls = empties, last, 0
        self.other = set()

    def swi(self, m, num, r):
        if num == 0x0C and r[0] == 10:
            return self.gbpb(m, r)
        if num == 0x29 and r[0] == 37:          # canonicalise
            name = self.string(m, r[1])
            if r[2]:
                m.uc.mem_write(r[2], name.encode() + b"\0")
            return {5: r[5] - len(name) - (0 if r[2] else 0)}
        if num == 0x08:                          # OS_File: does it exist
            return {0: 2 if self.string(m, r[1]) in self.dirs else 1,
                    2: 0xFFFFFF00, 3: 0, 4: 0, 5: 3}
        self.other.add((num, r[0]))
        return 0x1E6

    def string(self, m, a):
        s = bytearray()
        while m.uc.mem_read(a, 1)[0] >= 32:
            s += m.uc.mem_read(a, 1)
            a += 1
        return s.decode()

    def gbpb(self, m, r):
        self.calls += 1
        items = self.dirs[self.string(m, r[1])]
        places = {self.offset(i) & END: i for i in range(len(items) + 1)}
        if r[4] and r[4] not in places:
            return 0xD6                          # not an offset it gave
        i = 0 if r[4] == 0 else places[r[4]]
        if self.empties and self.calls & 1:
            return {3: 0, 4: r[4]}
        buf, n, at = r[2], 0, r[2]
        while i < len(items) and n < min(r[3], self.most):
            leaf, kind = items[i]
            rec = struct.pack("<5I", 0xFFFFFF00, 0, 10, 3, kind) + leaf.encode() + b"\0"
            rec += b"\0" * (-len(rec) & 3)
            if at + len(rec) > buf + r[5]:
                break
            m.uc.mem_write(at, rec)
            at += len(rec)
            n += 1
            i += 1
        end = i == len(items) and (self.last or n == 0)
        return {3: n, 4: END if end else self.offset(i)}


def machine(elf, fs, suffixes=False):
    m = Machine(elf, fs.swi)
    m.call("t_init", 0 if suffixes else m.call("t_flag_noprocess"))
    m.w(SCRATCH + 0x800, 0)
    return m


def opendir(m, name):
    m.uc.mem_write(SCRATCH + 0x900, name.encode() + b"\0")
    return m.call("t_opendir", SCRATCH + 0x900) & END


def read(m, d):
    a = m.call("t_readdir", d) & END
    if a == 0:
        return None
    return bytes(m.uc.mem_read(a, 256)).split(b"\0")[0].decode()


def everything(m, d, limit=5000):
    out = []
    while len(out) < limit:
        n = read(m, d)
        if n is None:
            return out
        out.append(n)
    return out


elf = emulib.link("dirent_stub.c", BUILD)
rnd = random.Random(189)
jumps = [0]
for _ in range(2000):
    jumps.append(jumps[-1] + rnd.choice((1, 1, 1, 2, 3, 5)))
kinds = {
    "FileCore (one an entry)": lambda i: i,
    "sevens": lambda i: 7 * i,
    "FAT slots, uneven": lambda i: jumps[i],
    "all short names, then a long one": lambda i: i if i < 300 else i + 4,
    "high numbers": lambda i: i and 0x80000000 + 32 * i,
    "going down": lambda i: i and 0x7000 - i,
}
for kind, off in kinds.items():
    for size in (0, 1, 5, 700):
        for most, empties, last in ((1000, False, True), (1, True, False), (50, False, False)):
            if size == 700 and most == 1:
                continue
            names = ["file%d%s" % (i, "x" * (i % 11)) for i in range(size)]
            what = "%s, %d entries, %d a call%s" % (kind, size, most, ", empty calls" * empties)
            fs = FS({"d": [(n, 1) for n in names]}, off, most, empties, last)
            m = machine(elf, fs)
            d = opendir(m, "d")
            check(d != 0, what + ": opendir")
            if not d:
                continue
            check(everything(m, d) == names, what + ": the list")
            check(read(m, d) is None, what + ": still at the end")
            m.call("t_rewinddir", d)
            check(everything(m, d) == names, what + ": again after rewinddir")
            m.call("t_rewinddir", d)
            places = []
            for n in names:
                places.append(m.call("t_telldir", d))
                read(m, d)
            for i in rnd.sample(range(size), min(size, 6)):
                m.call("t_seekdir", d, places[i])
                got = [read(m, d) for _ in range(3)]
                check(got == (names[i:i + 3] + [None] * 3)[:3],
                      "%s: seekdir to entry %d gives %s" % (what, i, got))
            check(m.call("t_closedir", d) == 0, what + ": closedir")

fs = FS({"d": [("f%d" % i, 1) for i in range(700)]}, lambda i: i and 40, 100)
real = fs.gbpb
fs.gbpb = lambda m, r: {3: real(m, [r[0], r[1], r[2], r[3], 0, r[5]])[3], 4: 40}
m = machine(elf, fs)
got = everything(m, opendir(m, "d"))
check(len(got) < 5000, "an offset that never changes: it ends")

# A suffix directory's files are listed in its parent's place for it
for kind in ("FileCore (one an entry)", "FAT slots, uneven"):
    for size in (3, 600):
        cfiles = ["src%d" % i for i in range(size)]
        plain = ["zz%d" % i for i in range(size)]
        fs = FS({"d": [("aa", 1), ("c", 2)] + [(n, 1) for n in plain],
                 "d.c": [(n, 1) for n in cfiles]}, kinds[kind], 50)
        want = [".", "..", "aa"] + [n + ".c" for n in cfiles] + plain
        m = machine(elf, fs, True)
        d = opendir(m, "d")
        what = "suffix directory, %s, %d files: " % (kind, size)
        places, got = [], []
        while len(got) < 3000:
            places.append(m.call("t_telldir", d))
            n = read(m, d)
            if n is None:
                break
            got.append(n)
        check(got == want, what + "the list")
        for i in (0, 1, 2, 4, 5, size + 1, size + 4):
            m.call("t_seekdir", d, places[i])
            got = [read(m, d) for _ in range(3)]
            check(got == (want + [None] * 3)[i:i + 3],
                  "%sseekdir to entry %d gives %s, not %s" % (what, i, got, want[i:i + 3]))

print("dirent_test: %d checks, %d failed" % (checks, fails))
sys.exit(fails != 0)
