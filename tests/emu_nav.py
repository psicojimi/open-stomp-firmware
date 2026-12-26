#!/usr/bin/env python3
"""Build 187's shortcuts on a Tiny Stomp (custom UI), in Unicorn (tools/guide_screens.py's pedal): the menu on Save
preset, the footswitches in lists and Settings pages, Settings where it was left, the knob held on a block.

    python3 -I tests/emu_nav.py firmware/build-custom/v7-ui.elf"""
import os
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "tests")]
import guide_screens as g  # noqa: E402

nam = os.environ.get("OS_TEST_NAM") or subprocess.run([str(ROOT / "tests/test_nam.sh")], capture_output=True, text=True,
                                                      check=True).stdout.strip()
p = g.Pedal(sys.argv[1], nam, tiny=True)
mu, sym = p.mu, p.sym
fails = 0


def check(what, ok, info=""):
    global fails
    print(f"{'PASS' if ok else 'FAIL'}  {what}  {info}", flush=True)
    fails += not ok


def u8(a):
    return mu.mem_read(a, 1)[0]


def i32(n):
    return struct.unpack("<i", mu.mem_read(sym[n], 4))[0]


EDIT = 2
ms = 10000


def knob(turn=0, down=None, after=10):
    """One main-loop pass of knob_input, `after` ms later; down: the knob's button goes down / up."""
    global ms
    ms += after
    d = p.rd(sym["bt_down"])
    if down is True:
        mu.mem_write(sym["bt_presses"] + EDIT, bytes([(u8(sym["bt_presses"] + EDIT) + 1) & 255]))
        p.wr(sym["bt_press_cyc"] + 4 * EDIT, p.st["cyc"])
        p.wr(sym["bt_down"], d | 1 << EDIT)
    elif down is False:
        p.wr(sym["bt_down"], d & ~(1 << EDIT))
    p.wr(sym["enc_steps"], turn)
    p.call("knob_input", ms)
    p.tick()


def foot(side):
    r = p.call("fs_menus", side)
    p.tick()
    return r


p.wr(sym["bt_down"], 0)
presets = g.presets(p)
p.perf()
keys = {}
for k in range(p.size["keys"] // 20):
    n = bytes(mu.mem_read(p.rd(sym["keys"] + 20 * k), 16)).split(b"\0")[0].decode()
    keys[n] = p.rd(sym["keys"] + 20 * k + 4)


def values():
    return {n: bytes(mu.mem_read(a, 4)) for n, a in keys.items()}


def changed(a):
    return sorted(n for n, v in values().items() if v != a[n])


# -- the knob on a block (the chain view) --
def chain():
    p.call("ui_go_home")
    p.call("ui_home_view_sync", 1)
    p.ui(turn=1, n=8)                                      # (onto a tile)
    check("on the chain", p.state().startswith("home"), p.state())


chain()
s0, v = p.state(), values()
knob(down=True)
knob(after=100)
knob(down=False)
check("short press: opens the block", p.state() != s0 and not changed(v), p.state())

chain()
s0, v = p.state(), values()
knob(down=True)
knob(after=700)
check("held, not let go: nothing yet", not changed(v) and p.state() == s0)
knob(down=False)
c = changed(v)
check("held and let go: on / off", len(c) == 1 and p.state() == s0, f"{c} {p.state()}")

v = values()
knob(down=True)
knob(turn=1, after=100)
knob(after=700)
knob(down=False)
check("one stray step while held: nothing", not changed(v) and p.state() == s0, f"{changed(v)} {p.state()}")

v = values()
knob(down=True)
knob(turn=-1, after=100)
knob(turn=-1)
s1 = p.state()
knob(turn=-1)
knob(after=900)
knob(down=False)
c = changed(v)
on_keys = [n for n in c if n in ("gate", "drive", "amp_on", "cab", "eq", "mod", "delay", "rev")]
check("2 steps while held: drag", s1.startswith("move"), s1)
check("let go: dropped, moved, not switched", p.state().startswith("home") and c and not on_keys, f"{c} {p.state()}")

# -- the menu --
p.call("ui_go_home")
p.cmd("preset 1")
p.tick()
p.perf()
p.call("ui_hold")
check("menu, nothing to save: on Settings", i32("ssel") == 0, str(i32("ssel")))
p.call("ui_go_home")
mu.mem_write(keys["rev_mix"], struct.pack("<f", 0.91))
p.tick()
p.call("ui_hold")
check("menu with changes: on Save preset", i32("ssel") == 5, str(i32("ssel")))
p.call("ui_go_home")

# -- Settings --
p.call("ui_sys_button")
p.ui(press=1)                                              # Playing
p.ui(press=1)                                              # Footswitches
p.ui(turn=1, n=2)
here = (i32("sgrp"), i32("ssel"))
p.call("ui_go_home")
p.call("ui_sys_button")
check("Settings opens where it was left", (i32("sgrp"), i32("ssel")) == here, f"{(i32('sgrp'), i32('ssel'))} {here}")
r = foot(1)
nxt = i32("sgrp")
check("right footswitch: the next page of the group", r == 1 and nxt != here[0], f"{here[0]} -> {nxt}")
foot(0)
check("left footswitch: back", i32("sgrp") == here[0])
p.ui(back=1)
p.ui(back=1)
check("on a top page the footswitches keep their job", foot(1) == 0)
p.ui(back=1)
p.call("ui_go_home")

# -- a long list --
p.call("ui_sys_button")
p.call("ui_go_home")
p.ui(press=1)                                              # the knob shows, on the name
p.ui(press=1)
check("preset list", p.state().startswith("presets"), p.state())
a = i32("lsel")
r = foot(1)
b = i32("lsel")
check("right footswitch in the list: +10", r == 1 and b == a + 10, f"{a} {b}")
foot(0)
foot(0)
check("left: -10, not past the first", i32("lsel") == 0, str(i32("lsel")))
p.call("ui_go_home")

# -- build 189: a preset saved with "_" in its name --
p.mu.mem_write(g.BUF, b"Heaven_s_Psychedelic_Od\0")
check("save", p.call("p_save_named", 20, g.BUF) == 0)
names = sym["preset_names"] + 24 * 20
got = bytes(mu.mem_read(names, 24)).split(b"\0")[0]
check("its name reads with spaces", got == b"Heaven s Psychedelic Od", str(got))
check("the flash keeps what was saved", b"Heaven_s_Psychedelic_Od" in bytes(p.flash))
if len(sys.argv) > 2:
    for st in (0, 1, 3):
        p.setf("s_ui_style", st)
        p.cmd("preset 21")
        p.tick()
        p.perf()
        Path(sys.argv[2], f"name{st}.png").write_bytes(p.png())

sys.exit(1 if fails else 0)
