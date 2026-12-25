#!/usr/bin/env python3
"""Modules with up to 16 knobs (build 176) on the pedal's screen, keys and presets: the firmware's own UI and commands
in Unicorn (tools/guide_screens.py's pedal). A module of 16 is installed beside one of 8 (the file older firmware
takes); its block's page shows 9 controls and then the rest; a preset keeps all sixteen.

    python3 -I tests/emu_knobs.py firmware/build/v7-ui.elf [DIR for the screens]"""
import os
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "tests")]
import guide_screens as g  # noqa: E402

nam = os.environ.get("OS_TEST_NAM") or subprocess.run([str(ROOT / "tests/test_nam.sh")], capture_output=True, text=True,
                                                      check=True).stdout.strip()
p = g.Pedal(sys.argv[1], nam)
mu, sym = p.mu, p.sym
custom = "ui_custom_screen_present" in sym
KEYS = {bytes(mu.mem_read(p.rd(sym["keys"] + 20 * k), 16)).split(b"\0")[0].decode(): p.rd(sym["keys"] + 20 * k + 4)
        for k in range(p.size["keys"] // 20)}
fails = 0


def check(what, ok, info=""):
    global fails
    print(f"{'PASS' if ok else 'FAIL'}  {what}  {info}", flush=True)
    fails += not ok


def val(k):
    return struct.unpack("<f", mu.mem_read(KEYS[k], 4))[0]


def build(h, d):
    out = os.path.join(d, Path(h).stem + ".osfx")
    r = subprocess.run([sys.executable, "-I", str(ROOT / "tools/osfx.py"), "build", str(h), "-o", out], capture_output=True, text=True)
    if r.returncode:
        sys.exit(r.stdout + r.stderr)
    return open(out, "rb").read()


def reply(c):
    at = len(p.usb_out)
    p.cmd(c)
    return p.usb_out[at:].decode().strip()


def fxput(f):
    up = sym["up"]                                         # (as tests/emu_flash.py)
    mu.mem_write(sym["rx_buf"], f)
    for o, v in ((4, len(f)), (8, len(f)), (12, zlib.crc32(f)), (28, 1)):
        p.wr(up + o, v)
    e = p.call("accept_fxput", g.BUF) & 0xFFFFFFFF
    return bytes(mu.mem_read(g.BUF, e - g.BUF)).decode()


def shot(name):
    if len(sys.argv) > 2:
        os.makedirs(sys.argv[2], exist_ok=True)
        open(os.path.join(sys.argv[2], name + ".png"), "wb").write(p.png())


with tempfile.TemporaryDirectory() as t:
    f16, f8 = build(ROOT / "tests/data/modfx/sixteen.h", t), build(ROOT / "firmware/sdk/effects/chorus.h", t)
bad = bytearray(f16)
struct.pack_into("<H", bad, 6, 2)                          # (sixteen knobs in a file that says ABI 2)
struct.pack_into("<I", bad, 12, 0)
struct.pack_into("<I", bad, 12, zlib.crc32(bad))
r = [fxput(f8), fxput(f16), fxput(bytes(bad))]
check("both kinds of file install; sixteen knobs in an old one don't", r[0].startswith("ok") and r[1].startswith("ok")
      and r[2] == "err fxput damaged", str(r))
check("fxlist: abi= stays 2 for older Managers, abi_max=3", " abi=2 abi_max=3 " in reply("fxlist"))
num = 0x800000
h = 2166136261
for c in b"test.sixteen":
    h = ((h ^ c) * 16777619) & 0xFFFFFFFF
num |= h & 0x7FFFFF
i = next(i for i in range(p.call("fxreg_count")) if f" num={num} " in reply(f"fxinfo {i}"))
inf = reply(f"fxinfo {i}")
check("fxinfo tells all sixteen", " knobs=16 " in inf and " k15=K16," in inf)

assert p.call("p_create", 40, 1) == 0
for main, pre in (("drive", "od_m"), ("drive2", "drive2_k")):
    p.cmd("chain " + ("drive" if main == "drive" else "drive,drive2"))
    p.cmd(f"{'od' if main == 'drive' else main}_type {num}")
    p.call("x_poll"); p.tick()
    v = [round(val(f"{pre}{j}"), 3) for j in range(16)]
    check(f"{main}: its sixteen knobs start at the module's", v == [round(0.10 + 0.05 * j, 3) for j in range(16)], str(v))
for j in range(16):
    p.cmd(f"od_m{j} {0.9 - 0.05 * j:.2f}")
    p.cmd(f"drive2_k{j} {0.05 + 0.05 * j:.2f}")
p.cmd("preset_save 41 Sixteen")
p.cmd("preset 1")
p.cmd("preset 41")
got = [abs(val(f"od_m{j}") - (0.9 - 0.05 * j)) + abs(val(f"drive2_k{j}") - (0.05 + 0.05 * j)) for j in range(16)]
check("a preset keeps the sixteen of both blocks", max(got) < 1e-5, f"{max(got):.6f}")

# the block's page: 9 controls, then 7 and Remove; the knob walks through all of them
b = 1
p.call("ui_select", b)
p.call("ui_open", b) if "ui_open" in sym else p.ui(press=1)
print("      state", p.state())
seen = []
for n in range(22):
    shot(f"{n:02d}")
    seen.append(p.png())
    p.ui(turn=1)
check("the page follows the knob through every control", len(set(seen)) >= 18, str(len(set(seen))))
print("ALL PASS" if not fails else f"{fails} FAILED")
sys.exit(fails != 0)
