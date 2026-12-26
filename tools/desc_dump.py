"""The firmware's "desc" (apps/v7-ui/desc.h) as its items, one a line, read from a build in the emulator: the Managers
keep it as their baseline (only what a pedal's differs from it changes their screens).

    python3 -I tools/desc_dump.py firmware/build/v7-ui.elf > desc.txt
"""
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
src = (ROOT / "tests/emu_flash.py").read_text()
head = src[:src.index("# 3. the guard")]                 # the emulated pedal, up to flash_init
g = {"__file__": str(ROOT / "tests/emu_flash.py"), "__name__": "desc_dump"}
real, sys.stdout = sys.stdout, sys.stderr
exec(compile(head, "emu_flash.py", "exec"), g)
mu, sym, call = g["mu"], g["sym"], g["call"]
out = []


def grab(uc, *_):
    a = uc.reg_read(g["UC_ARM_REG_R0"])
    s = bytearray()
    while True:
        c = uc.mem_read(a, 1)[0]
        if not c:
            break
        s.append(c)
        a += 1
    out.append(s.decode())
    uc.reg_write(g["UC_ARM_REG_PC"], uc.reg_read(g["UC_ARM_REG_LR"]))


addr = sym["usb_write"] & ~1
mu.hook_add(g["UC_HOOK_CODE"], grab, begin=addr, end=addr + 1)


BUF2 = 0x20238000


def reply(cmd):
    out.clear()
    mu.mem_write(BUF2, cmd.encode() + b"\0")
    call("command", BUF2)
    return "".join(out).strip()


head_line = reply("desc")
n = int(head_line.split()[1][2:])
items, i = [], 0
while i < n:
    words = reply(f"desc {i}").split(" ")
    assert words[:2] == ["desc", f"i={i}"], words[:3]
    i = int(words[2][5:])
    items += words[3:]
assert len(items) == n, (len(items), n)
h = 2166136261
for it in items:
    for c in (it + " ").encode():
        h = (h ^ c) * 16777619 & 0xFFFFFFFF
assert int(head_line.split()[2][4:]) == h, "sum"
sys.stdout = real
print("\n".join(items))
print(f"{n} items, {sum(len(x) + 1 for x in items)} bytes, sum {h}", file=sys.stderr)
