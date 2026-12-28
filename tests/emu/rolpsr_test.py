#!/usr/bin/env python3
# Copyright (c) 2026 Andrew Youll.
"""The big lock and pthread_yield on RISC OS on Linux (P188, Unicorn).

There everything runs in the processor's own user mode, where the mode, I
and F bits that MRS reads are UNKNOWN.  Unicorn, like a Cortex-A72, gives
USR; here every MRS CPSR in the library is made to give other values, as a
newer core may, and the HAL's PSR routines are faked.  Core 0 must still
take the big lock, and pthread_yield must save a USR PSR.

  tests/emu/rolpsr_test.py [build dir]   (default build/work/build)
"""
import os
import sys

from unicorn import UC_HOOK_CODE
from unicorn.arm_const import (UC_ARM_REG_R0, UC_ARM_REG_SP, UC_ARM_REG_LR,
                               UC_ARM_REG_PC, UC_ARM_REG_CPSR, UC_ARM_REG_R12)

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
import emulib
from emulib import Machine, SCRATCH

BUILD = sys.argv[1] if len(sys.argv) > 1 else os.path.join(emulib.REPO, "build/work/build")
BLOCK, PV, PVCODE = SCRATCH + 0x1000, SCRATCH + 0x2000, SCRATCH + 0x3000
WORKSEM = 92
GETCPSR, SETCPSR_C_UNSTACK, STOREUSR = 80, 108, 124
fails = checks = 0


def check(cond, what):
    global fails, checks
    checks += 1
    if not cond:
        fails += 1
        print("FAIL:", what)


def machine(elf, low, rol, virtual=0x10):
    """LOW: the low byte MRS gives.  VIRTUAL: the HAL's."""
    m = Machine(elf, lambda m, n, r: None)
    m.asked = 0

    def code(uc, addr, size, _):
        if PVCODE <= addr < PVCODE + 0x100:
            what = addr - PVCODE
            lr = uc.reg_read(UC_ARM_REG_LR)
            if what == GETCPSR:
                m.asked += 1
                uc.reg_write(UC_ARM_REG_R0, 0x60000000 | virtual)
            elif what == SETCPSR_C_UNSTACK:
                sp = uc.reg_read(UC_ARM_REG_SP)
                for i, reg in enumerate((UC_ARM_REG_R0, UC_ARM_REG_R0 + 1,
                                         UC_ARM_REG_R0 + 2, UC_ARM_REG_R0 + 3,
                                         UC_ARM_REG_R12, UC_ARM_REG_LR)):
                    uc.reg_write(reg, m.r(sp + 4 * i))
                uc.reg_write(UC_ARM_REG_SP, sp + 24)
                lr += 4
            uc.reg_write(UC_ARM_REG_PC, lr)
            return
        word = m.r(addr)
        if word & 0x0FFF0FFF == 0x010F0000:             # MRS Rd, CPSR
            rd = word >> 12 & 15
            v = uc.reg_read(UC_ARM_REG_CPSR) & ~0xFF | low
            uc.reg_write(UC_ARM_REG_R0 + rd if rd < 13 else UC_ARM_REG_LR, v)
            uc.reg_write(UC_ARM_REG_PC, addr + 4)

    m.uc.hook_add(UC_HOOK_CODE, code)
    for off in (GETCPSR, SETCPSR_C_UNSTACK, STOREUSR):
        m.w(PV + off, PVCODE + off)
    m.call("t_init", BLOCK, PV if rol else 0)
    return m


elf = emulib.link("rolpsr_stub.c", BUILD)
CORE0 = 1
for fn in ("t_protect", "t_disable"):
    for low in (0x10, 0x00, 0x1F, 0xD3, 0xFF):
        m = machine(elf, low, True)
        m.call(fn)
        check(m.r(BLOCK + WORKSEM) == 1, "%s, MRS &%02X: semaphore" % (fn, low))
        check(m.r(m.syms["bkl"]) == CORE0,
              "%s, RISC OS on Linux, MRS gives &%02X: core 0 has no big lock" % (fn, low))
        check(m.asked == 1, "%s: the HAL is asked once" % fn)
    m = machine(elf, 0x10, True, virtual=0x13)
    m.call(fn)
    check(m.r(m.syms["bkl"]) == 0, "%s, virtual SVC mode: no lock taken" % fn)
    m = machine(elf, 0x10, False)
    m.call(fn)
    check(m.r(m.syms["bkl"]) == CORE0 and m.asked == 0, "%s, native, USR" % fn)
    for low in (0x13, 0x90, 0x93):
        m = machine(elf, low, False)
        m.call(fn)
        check(m.r(m.syms["bkl"]) == 0, "%s, native, &%02X: no lock taken" % (fn, low))

for rol in (True, False):
    for low in (0x10, 0x00, 0x1F, 0xD3, 0xFF) if rol else (0x10,):
        m = machine(elf, low, rol)
        m.w(m.syms["__ul_mwc_on"], 0)
        m.call("t_yield", until=m.syms["__pthread_callback"])
        psr = m.r(BLOCK + 16 * 4)
        check(psr & 0xFF == 0x10, "pthread_yield, %s, MRS gives &%02X: PSR saved &%08X"
              % ("RISC OS on Linux" if rol else "native", low, psr))
        check(m.r(BLOCK + 15 * 4) == m.syms["__pthread_yield_return"],
              "pthread_yield: the pc saved")

print("rolpsr_test: %d checks, %d failed" % (checks, fails))
sys.exit(fails != 0)
