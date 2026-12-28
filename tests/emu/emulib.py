# Copyright (c) 2026 Andrew Youll.
"""What rolpsr_test.py and dirent_test.py share: link a stub with the built
libunixlib.a and run its functions in Unicorn, with the SWIs faked."""
import os
import struct
import subprocess
import tempfile

from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_INTR
from unicorn.arm_const import (UC_ARM_REG_R0, UC_ARM_REG_SP, UC_ARM_REG_LR,
                               UC_ARM_REG_PC, UC_ARM_REG_CPSR, UC_ARM_REG_R12,
                               UC_ARM_REG_C1_C0_2, UC_ARM_REG_FPEXC)

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TOOL = os.path.join(os.environ.get("GCCSDK_ENV", os.path.expanduser("~/gccsdk/env")),
                    "bin/arm-riscos-gnueabihf-")
LOAD, RET, STACK, SCRATCH = 0x100000, 0xFFF0, 0x2000000, 0x3000000
VFLAG = 1 << 28


def link(stub, build):
    out = os.path.join(tempfile.mkdtemp(), "stub.elf")
    subprocess.run([TOOL + "gcc", "-O2", "-static", "-nostdlib", "-nostartfiles",
                    "-Wl,-Ttext=0x%x" % LOAD, "-Wl,-e,t_init", "-D_GNU_SOURCE=1",
                    "-D__UNIXLIB_CHUNKED_STACK=0",
                    "-I", os.path.join(REPO, "libunixlib/incl-local"),
                    "-isystem", os.path.join(REPO, "libunixlib/include"),
                    os.path.join(REPO, "tests/emu", stub),
                    "-L", os.path.join(build, ".libs"), "-lunixlib", "-lgcc",
                    "-o", out], check=True)
    return out


class Machine:
    """swi (machine, number, registers r0-r7) returns {register: value}, or
    a number: that error."""

    def __init__(self, elf, swi):
        nm = subprocess.run([TOOL + "nm", elf], check=True, capture_output=True,
                            text=True).stdout
        self.syms = {p[2]: int(p[0], 16) for p in map(str.split, nm.splitlines())
                     if len(p) == 3}
        self.fake = swi
        self.uc = uc = Uc(UC_ARCH_ARM, UC_MODE_ARM)
        uc.reg_write(UC_ARM_REG_C1_C0_2, uc.reg_read(UC_ARM_REG_C1_C0_2) | (0xF << 20))
        uc.reg_write(UC_ARM_REG_FPEXC, 0x40000000)
        d = open(elf, "rb").read()
        phoff, = struct.unpack_from("<I", d, 28)
        size, count = struct.unpack_from("<HH", d, 42)
        segs = [struct.unpack_from("<IIIIII", d, phoff + i * size) for i in range(count)]
        segs = [s for s in segs if s[0] == 1]
        top = max(s[2] + s[5] for s in segs)
        uc.mem_map(LOAD, (top - LOAD + 0xFFFFF) & ~0xFFFFF)
        for s in segs:
            uc.mem_write(s[2], d[s[1]:s[1] + s[4]])
        uc.mem_map(0, 0x10000)
        uc.mem_map(STACK - 0x20000, 0x20000)
        uc.mem_map(SCRATCH, 0x100000)
        uc.hook_add(UC_HOOK_INTR, self._swi)

    def r(self, addr):
        return struct.unpack("<I", self.uc.mem_read(addr, 4))[0]

    def w(self, addr, val):
        self.uc.mem_write(addr, struct.pack("<I", val & 0xFFFFFFFF))

    def reg(self, n):
        return self.uc.reg_read(UC_ARM_REG_R0 + n)

    def _swi(self, uc, _intno, _data):
        num = self.r(uc.reg_read(UC_ARM_REG_PC) - 4) & 0xFFFFFF & ~0x20000
        if num == 0x71:                 # OS_CallASWIR12
            num = uc.reg_read(UC_ARM_REG_R12) & ~0x20000
        uc.reg_write(UC_ARM_REG_CPSR, uc.reg_read(UC_ARM_REG_CPSR) & ~VFLAG)
        res = self.fake(self, num, [self.reg(i) for i in range(8)])
        if isinstance(res, int):
            self.uc.mem_write(SCRATCH, struct.pack("<I", res) + b"faked\0")
            res = {0: SCRATCH}
            uc.reg_write(UC_ARM_REG_CPSR, uc.reg_read(UC_ARM_REG_CPSR) | VFLAG)
        for n, v in (res or {}).items():
            uc.reg_write(UC_ARM_REG_R0 + n, v & 0xFFFFFFFF)

    def call(self, name, *args, until=RET, count=20000000):
        for i, a in enumerate(args):
            self.uc.reg_write(UC_ARM_REG_R0 + i, a & 0xFFFFFFFF)
        self.uc.reg_write(UC_ARM_REG_SP, STACK - 0x100)
        self.uc.reg_write(UC_ARM_REG_LR, RET)
        self.uc.emu_start(self.syms[name], until, count=count)
        pc = self.uc.reg_read(UC_ARM_REG_PC)
        if pc != until:
            raise RuntimeError("%s stopped at &%X" % (name, pc))
        v = self.reg(0)
        return v - (1 << 32) if v & 0x80000000 else v
