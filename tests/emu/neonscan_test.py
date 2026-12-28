#!/usr/bin/env python3
# Copyright (c) 2026 Andrew Youll.
"""C11: memchr and memcmp with and without the NEON loops, in an ARM
emulator (Unicorn), on the built libunixlib.a.

Run twice: once with VFPSupport_Features reporting NEON (the NEON loops
are used for long blocks), once with it failing (the word-at-a-time code
only).  Each time:
- results against Python for blocks of 0-300 bytes at every alignment
  (0-31, and both arguments of memcmp independently), a byte that is
  absent, present once, or present many times, and differences at every
  position;
- memchr with an N far larger than the object, the match in the
  object's last 32 bytes and the object ending at an unmapped page:
  nothing past the page is read;
- memcmp of blocks ending at an unmapped page.

  tests/emu/neonscan_test.py [build dir]   (default build/work/build)
"""
import os
import random
import struct
import subprocess
import sys
import tempfile

from unicorn import (Uc, UcError, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_INTR)
from unicorn.arm_const import (UC_ARM_REG_PC, UC_ARM_REG_SP, UC_ARM_REG_LR,
                               UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2,
                               UC_ARM_REG_R12, UC_ARM_REG_CPSR,
                               UC_ARM_REG_C1_C0_2, UC_ARM_REG_FPEXC)

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
BUILD = sys.argv[1] if len(sys.argv) > 1 else os.path.join(REPO, "build/work/build")
TOOL = os.path.join(os.environ.get("GCCSDK_ENV", os.path.expanduser("~/gccsdk/env")),
                    "bin/arm-riscos-gnueabihf-")
LOAD = 0x100000
RET = 0xFFF0
STACK = 0x800000
BUF = 0x30000000          # 64 KB
EDGE = 0x50000000         # 8 KB, nothing after it
X = 0x20000
VFLAG = 1 << 28
OS_CallASWIR12 = 0x71
VFPSupport_Features = 0x58EC8
fails = checks = 0


def check(cond, what):
    global fails, checks
    checks += 1
    if not cond:
        fails += 1
        if fails <= 20:
            print("FAIL:", what)


def build():
    out = os.path.join(tempfile.mkdtemp(), "neonscan.elf")
    subprocess.run([TOOL + "gcc", "-O2", "-static", "-nostdlib", "-nostartfiles",
                    "-Wl,-Ttext=0x%x" % LOAD, "-Wl,-e,t_main",
                    "-isystem", os.path.join(REPO, "libunixlib/include"),
                    os.path.join(REPO, "tests/emu/neonscan_stub.c"),
                    "-L", os.path.join(BUILD, ".libs"), "-lunixlib", "-lgcc",
                    "-o", out], check=True)
    d = open(out, "rb").read()
    phoff, = struct.unpack_from("<I", d, 28)
    phentsize, phnum = struct.unpack_from("<HH", d, 42)
    segs = []
    for i in range(phnum):
        t, off, va, _, fs, ms = struct.unpack_from("<IIIIII", d, phoff + i * phentsize)
        if t == 1:
            segs.append((va, d[off:off + fs], ms))
    syms = {}
    for line in subprocess.run([TOOL + "nm", out], check=True, capture_output=True,
                               text=True).stdout.splitlines():
        p = line.split()
        if len(p) == 3:
            syms[p[2]] = int(p[0], 16)
    return segs, syms


def run(segs, syms, neon):
    uc = Uc(UC_ARCH_ARM, UC_MODE_ARM)
    lo = min(v for v, _, _ in segs) & ~0xFFFFF
    top = max(v + m for v, _, m in segs)
    uc.mem_map(lo, (top - lo + 0xFFFFF) & ~0xFFFFF)
    for v, b, _ in segs:
        uc.mem_write(v, b)
    uc.mem_map(0, 0x10000)
    uc.mem_map(STACK - 0x10000, 0x10000)
    uc.mem_map(BUF, 0x10000)
    uc.mem_map(EDGE, 0x2000)
    uc.mem_map(0x7F000000, 0x1000)       # error block
    uc.reg_write(UC_ARM_REG_C1_C0_2, uc.reg_read(UC_ARM_REG_C1_C0_2) | (0xF << 20))
    uc.reg_write(UC_ARM_REG_FPEXC, 0x40000000)
    swis = []

    def swi(uc, intno, data):
        pc = uc.reg_read(UC_ARM_REG_PC)
        num = struct.unpack("<I", uc.mem_read(pc - 4, 4))[0] & 0xFFFFFF & ~X
        if num == OS_CallASWIR12:
            num = uc.reg_read(UC_ARM_REG_R12) & ~X
        swis.append(num)
        cpsr = uc.reg_read(UC_ARM_REG_CPSR)
        if num == VFPSupport_Features and neon:
            uc.reg_write(UC_ARM_REG_R0, 0)
            uc.reg_write(UC_ARM_REG_R1, 0x10110222)     # MVFR0
            uc.reg_write(UC_ARM_REG_R2, 0x11111111)     # MVFR1: NEON
            uc.reg_write(UC_ARM_REG_CPSR, cpsr & ~VFLAG)
        else:                                           # an error
            uc.mem_write(0x7F000000, struct.pack("<I", 0x1E6) + b"No such SWI\0")
            uc.reg_write(UC_ARM_REG_R0, 0x7F000000)
            uc.reg_write(UC_ARM_REG_CPSR, cpsr | VFLAG)
    uc.hook_add(UC_HOOK_INTR, swi)

    def call(fn, a, b, c):
        uc.reg_write(UC_ARM_REG_R0, a)
        uc.reg_write(UC_ARM_REG_R1, b)
        uc.reg_write(UC_ARM_REG_R2, c)
        uc.reg_write(UC_ARM_REG_SP, STACK - 0x100)
        uc.reg_write(UC_ARM_REG_LR, RET)
        try:
            uc.emu_start(syms[fn], RET, count=2000000)
        except UcError as e:
            return "error %s" % e
        r = uc.reg_read(UC_ARM_REG_R0)
        return r - (1 << 32) if fn == "memcmp" and r & 0x80000000 else r

    def sign(x):
        return (x > 0) - (x < 0)

    rnd = random.Random(7 if neon else 8)
    what = "NEON" if neon else "no NEON"
    # memchr
    for n in list(range(0, 300, 1)) + [511, 1000, 4000]:
        for _ in range(3):
            off = rnd.randrange(32)
            data = bytearray(rnd.randrange(1, 255) for _ in range(n))
            kind = rnd.randrange(3)
            c = 0
            if kind and n:
                for _ in range(1 if kind == 1 else rnd.randrange(1, 5)):
                    data[rnd.randrange(n)] = 0
            uc.mem_write(BUF + off, bytes(data) + b"\xff" * 64)
            want = data.find(b"\0")
            r = call("memchr", BUF + off, 0x100, n)       # c = 0x100 is 0
            check(r == (BUF + off + want if want >= 0 else 0),
                  "%s memchr n %d off %d: %s, want %d" % (what, n, off, r, want))
    # memchr: an object at the end of a page, N far too big
    for size in (40, 64, 96, 100, 200, 1000):
        for pos in (size - 1, size - 2, size - 31, size - 33):
            if pos < 0:
                continue
            start = EDGE + 0x2000 - size
            data = bytearray(b"\x01" * size)
            data[pos] = 0x55
            uc.mem_write(start, bytes(data))
            r = call("memchr", start, 0x55, 0x100000)
            check(r == start + pos, "%s memchr past the object (size %d, at %d): %s" %
                  (what, size, pos, r))
    # memcmp
    for n in list(range(0, 200)) + [255, 256, 300, 1000, 4000]:
        for _ in range(3):
            o1, o2 = rnd.randrange(32), rnd.randrange(32)
            a = bytes(rnd.randrange(256) for _ in range(n))
            b = bytearray(a)
            if n and rnd.randrange(4):
                i = rnd.randrange(n)
                b[i] = (b[i] + rnd.randrange(1, 256)) & 0xFF
            uc.mem_write(BUF + o1, a)
            uc.mem_write(BUF + 0x8000 + o2, bytes(b))
            r = call("memcmp", BUF + o1, BUF + 0x8000 + o2, n)
            want = 0
            for x, y in zip(a, b):
                if x != y:
                    want = x - y
                    break
            check(not isinstance(r, str) and sign(r) == sign(want) and
                  (want == 0 or r == want),
                  "%s memcmp n %d offs %d %d: %s, want %d" % (what, n, o1, o2, r, want))
    # memcmp at the edge
    for n in (64, 100, 1000, 4096):
        start = EDGE + 0x2000 - n
        uc.mem_write(start, b"\x07" * n)
        uc.mem_write(EDGE, b"\x07" * n)
        r = call("memcmp", start, EDGE, n)
        check(r == 0, "%s memcmp ending at the page end, n %d: %s" % (what, n, r))
    state, = struct.unpack("<i", uc.mem_read(syms["__ul_neon_state"], 4))
    check(state == (1 if neon else -1), "%s: __ul_neon_state %d" % (what, state))
    check(swis.count(VFPSupport_Features) == 1,
          "%s: VFPSupport_Features asked once (%d)" % (what, swis.count(VFPSupport_Features)))


def main():
    segs, syms = build()
    run(segs, syms, True)
    run(segs, syms, False)
    print("neonscan_test: %d checks, %d failed" % (checks, fails))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
