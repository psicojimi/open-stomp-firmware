"""build 212: Battery Saving's sleep (apps/v7-ui/idle.h) in Unicorn, with GPT2 and the cycle counter modelled.

    python3 -I tests/emu_idle.py firmware/build/v7-ui.elf

It checks the registers and the clock's arithmetic only: whether the real chip sleeps and wakes well is the pedal's to say.
"""
import struct
import sys
from pathlib import Path

from elftools.elf.elffile import ELFFile
from unicorn import (UC_ARCH_ARM, UC_HOOK_CODE, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE, UC_MODE_MCLASS, UC_MODE_THUMB, Uc)
from unicorn.arm_const import (UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_PRIMASK, UC_ARM_REG_SP, UC_CPU_ARM_CORTEX_M7)

sys.path.insert(0, str(Path(__file__).resolve().parent))
import thumb_it  # noqa: E402

CLPCR, CCGR0, GPT, CYC, ICPR3 = 0x400FC054, 0x400FC068, 0x401F0000, 0xE0001004, 0xE000E28C
elf = ELFFile(open(sys.argv[1], "rb"))
syms = list(elf.get_section_by_name(".symtab").iter_symbols())
sym = {s.name: s["st_value"] for s in syms}
fn = lambda n: next(s for s in syms if s.name.startswith(n) and s["st_info"]["type"] == "STT_FUNC")
mu = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
mu.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M7)
for base, size in ((0, 0x40000), (0x20000000, 0x40000), (0x20200000, 0x80000), (0x40000000, 0x10000000),
                   (0xE0000000, 0x100000), (0x80000000, 0x2000000), (0x600C0000, 0x80000)):
    mu.mem_map(base, size)
for seg in elf.iter_segments():
    if seg["p_type"] == "PT_LOAD" and seg["p_filesz"]:
        mu.mem_write(seg["p_paddr"], seg.data())
for sec in elf.iter_sections():
    if sec.name in (".data", ".sdcode"):
        mu.mem_write(sec["sh_addr"], sec.data())
rd = lambda a: struct.unpack("<I", mu.mem_read(a, 4))[0]
wr = lambda a, v: mu.mem_write(a, struct.pack("<I", v & 0xFFFFFFFF))
st = {"gpt": 0, "writes": [], "wfi": 0, "sleep_ticks": 24000, "frozen": False}


def on_read(uc, acc, a, size, v, d):
    if a == GPT + 0x24:
        st["gpt"] += 1
        wr(a, st["gpt"])


def on_write(uc, acc, a, size, v, d):
    if a >= 0x40000000 and not 0x80000000 <= a < 0xE0000000:
        st["writes"].append((a, v & 0xFFFFFFFF))


STOP = 0x3FF00
mu.mem_write(STOP, b"\x00\xbf\x00\xbf")
mu.hook_add(UC_HOOK_CODE, lambda uc, a, s, d: uc.emu_stop(), begin=STOP, end=STOP)
mu.hook_add(UC_HOOK_MEM_READ, on_read, begin=GPT, end=GPT + 0x40)
mu.hook_add(UC_HOOK_MEM_WRITE, on_write)
thumb_it.install(mu, elf, default=False)


def wfi_hook(uc, a, size, d):
    if size == 2 and bytes(uc.mem_read(a, 2)) == b"\x30\xbf":
        st["wfi"] += 1
        st["gpt"] += st["sleep_ticks"]
        uc.reg_write(UC_ARM_REG_PC, (a + 2) | 1)           # (the core's counter doesn't move meanwhile)


f = fn("idle_sleep")
mu.hook_add(UC_HOOK_CODE, wfi_hook, begin=f["st_value"] & ~1, end=(f["st_value"] & ~1) + f["st_size"])


def call(name):
    st["writes"].clear()
    mu.reg_write(UC_ARM_REG_SP, 0x2003F000)
    mu.reg_write(UC_ARM_REG_LR, STOP | 1)
    mu.emu_start(fn(name)["st_value"] | 1, STOP, timeout=20_000_000)
    assert mu.reg_read(UC_ARM_REG_PC) == STOP, name


fails = []


def check(name, cond):
    print(("PASS  " if cond else "FAIL  ") + name)
    if not cond:
        fails.append(name)


wr(CLPCR, 0x79)                                            # (the value after reset: WAIT)
wr(CYC, 1000)
call("idle_off")
check("off: nothing is touched", not st["writes"])
call("idle_sleep")
check("RUN mode set before sleeping (WAIT's other bits kept)", rd(CLPCR) == 0x78)
check("it sleeps once", st["wfi"] == 1)
slept = (rd(CYC) - 1000) & 0xFFFFFFFF
check(f"the cycles slept are added back ({slept})", 24000 * 25 <= slept < 24010 * 25)
check("the wake-up compare is disarmed and not left pending", rd(GPT + 0xC) == 0 and (ICPR3, 1 << 5) in st["writes"])
check("interrupts back on", mu.reg_read(UC_ARM_REG_PRIMASK) == 0)
wr(sym["ble_head"], rd(sym["ble_tail"]) + 1)
call("idle_sleep")
check("Bluetooth bytes unread: no sleep", st["wfi"] == 1)
wr(sym["ble_head"], rd(sym["ble_tail"]))
call("idle_off")
check("switched off: CLPCR as it was, the timer stopped", rd(CLPCR) == 0x79 and rd(GPT) == 0)
sys.exit(1 if fails else 0)
