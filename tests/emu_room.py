#!/usr/bin/env python3
"""Blocks whose effect finds no room in the module pools go off, and the screen says which (main.c fx_room_poll,
build 175): the firmware's own DSP interrupt code, module loader and main-loop steps in Unicorn. The modules' code
itself doesn't run here (their calls are answered for: tests/fxdsp_check.py runs it).

    python3 -I tests/emu_room.py firmware/build/v7-ui.elf"""
import os
import struct
import subprocess
import sys
from pathlib import Path

from elftools.elf.elffile import ELFFile
from unicorn import UC_HOOK_CODE
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_S0

ROOT = Path(__file__).resolve().parent.parent
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "tests")]
import guide_screens as g  # noqa: E402

nam = os.environ.get("OS_TEST_NAM") or subprocess.run([str(ROOT / "tests/test_nam.sh")], capture_output=True, text=True,
                                                      check=True).stdout.strip()
p = g.Pedal(sys.argv[1], nam)
mu, sym = p.mu, p.sym
mu.mem_map(0x80300000, 0x100000)                           # (the module RAM's first MB)
for name, val in (("modfx_start", 0), ("modfx_process", 1)):
    def answer(uc, a, s, d, val=val):
        uc.reg_write(UC_ARM_REG_R0, val)
        uc.reg_write(UC_ARM_REG_PC, uc.reg_read(UC_ARM_REG_LR))
    at = sym[name] & ~1
    mu.hook_add(UC_HOOK_CODE, answer, begin=at, end=at)
# build 182: the pool is large enough for these chains now: here it ends 56 KB on (as in build 175), so that some have no
# room. (Its end is a word in the code of each function of fxmods.c that asks for its size.)
lo, hi, ends = sym["fxmods_code_size"] - 0x800, sym["fxmods_code_size"] + 0x800, 0
for a in range(lo & ~3, hi, 4):
    if p.rd(a) == sym["__modcode_end"]:
        mu.mem_write(a, struct.pack("<I", sym["__modcode_start"] + 0xE000)); ends += 1
size = p.call("fxmods_code_size")
if ends < 3 or size != 0xE000:
    sys.exit(f"FAIL  the pool made smaller for this test: {ends} places, {size} bytes")
mu.reg_write(UC_ARM_REG_S0, struct.unpack("<I", struct.pack("<f", 48000.0))[0])
p.call("dsp_init")
p.setf("s_ovl_guard", 0.0)                                 # (the DSP load's guard: not what is tested)
PROC = next(s["st_value"] for s in ELFFile(open(sys.argv[1], "rb")).get_section_by_name(".symtab").iter_symbols()
            if s.name == "proc" and s["st_info"]["type"] == "STT_FUNC")   # (audio.c has a variable of that name)
IN, OL, OR = 0x80140000, 0x80140400, 0x80140800
fails = 0
NAMES = ["drive"] + [f"drive{i}" for i in range(2, 11)]
KEYS = {bytes(mu.mem_read(p.rd(sym["keys"] + 20 * k), 16)).split(b"\0")[0].decode(): p.rd(sym["keys"] + 20 * k + 4)
        for k in range(p.size["keys"] // 20)}


def check(what, ok, info=""):
    global fails
    print(f"{'PASS' if ok else 'FAIL'}  {what}  {info}", flush=True)
    fails += not ok


def val(k):
    return struct.unpack("<f", mu.mem_read(KEYS[k], 4))[0]


ON = lambda n: "drive_on" if n == "drive" else n           # noqa: E731  ("drive" is the first one's Gain)


def on(names=NAMES):
    return [n for n in names if val(ON(n)) > 0.5 and val("pos_" + n) > -0.5]


def note():
    return p.rd(sym["note_n"]), bytes(mu.mem_read(sym["note_t"], 80)).split(b"\0")[0].decode()


def one(dsp=True):
    """One pass of the main loop, and (dsp) a few blocks of the DSP interrupt before it."""
    if dsp:
        for _ in range(8):
            p.call_addr(PROC, IN, OL, OR, 32)
    p.call("fx_room_poll")
    if p.rd(sym["fxmods_fails"]) != p.rd(sym["fx_fails_seen"]):
        p.call("fx_fail_said")
    p.call("chain_normalize")
    p.call("chain_poll")
    if p.rd(sym["preset_settle"]):
        p.call("preset_settled")


def settle(n=70, dsp=True):
    """n passes (8 blocks each); every set of blocks that was on, in order"""
    seen = [on()]
    for _ in range(n):
        one(dsp)
        if on() != seen[-1]:
            seen.append(on())
    return seen


# presets: 31: ten heavy OD/FX, all on; 32: three, one of them (OD/FX 9) a block that finds no room in 31
def make(slot, chain, types):
    assert p.call("p_create", slot - 1, 1) == 0
    p.cmd("chain " + ",".join(chain))
    for n, t in zip(chain, types):
        p.cmd(f"{'od' if n == 'drive' else n}_type {t}")
        p.cmd(f"{ON(n)} 1")
    p.cmd(f"preset_save {slot} Room")


make(31, NAMES, [9] * 10)
make(32, ["drive", "drive2", "drive9"], [9] * 3)
p.cmd("preset 31")
n0 = note()[0]
s = settle(3, dsp=False)
check("nothing goes off before the DSP has asked", s == [NAMES], str(len(s[-1])))
s = settle()
kept, off = on(), [n for n in NAMES if n not in on()]
check("ten OD/FX: those without room go off, all at once", len(s) == 2 and kept == NAMES[:len(kept)] and len(kept) >= 5 and s[0] == NAMES, f"on {len(kept)}")
check("... and the screen says which, once", note()[0] == n0 + 1 and note()[1].endswith("OD/FX_" + ",_".join(str(i) for i in range(len(kept) + 1, 11))), str(note()))
settle(60)
check("... and not again by itself", note()[0] == n0 + 1 and on() == kept)
p.cmd("drive8 1")
s = settle()
check("one switched on again, still no room: off again, said again", s == [kept + ["drive8"], kept] and
      note()[0] == n0 + 2 and note()[1].endswith("OD/FX_8"), f"{[len(x) for x in s]} {note()}")
p.cmd("drive8 1")
s = settle(60, dsp=False)
check("while the DSP rests (the tuner) nothing goes off", s == [kept + ["drive8"]])
settle()
p.cmd("preset 32")
n1 = note()[0]
s = settle()
check("another preset with a block that had no room before: it stays on", s == [["drive", "drive2", "drive9"]] and note()[0] == n1,
      str([len(x) for x in s]))
p.cmd("preset 31")
settle()
check("back: as saved, then those without room off again", len(on()) == len(kept) and note()[0] > n1, note()[1])
kept = on()
p.cmd("preset_save 31 Room")
n2 = note()[0]
one()
check("saving says they are saved off", note()[0] == n2 + 1 and note()[1].startswith("Saved_off") and "OD/FX_" in note()[1], note()[1])
p.cmd("preset 31")
n3 = note()[0]
s = settle()
check("saved off: off after a load, nothing to say", s == [kept] and note()[0] == n3)
make(34, NAMES, [9] * 10)                                  # what fits, on, comes back so whatever was loaded before
for n in NAMES[5:]:
    p.cmd(f"{n} 0")
p.cmd("preset_save 34 Room")
for before in (32, 31):
    p.cmd(f"preset {before}"); settle()
    p.cmd("preset 34")
    n3 = note()[0]
    s = settle()
    check(f"five on, five off, after preset {before}: all five play, nothing to say", s == [NAMES[:5]] and note()[0] == n3 and
          all(p.call("fxh_state", x) == 2 for x in (0, 1, 2, 11, 12)), str([p.call("fxh_state", x) for x in (0, 1, 2, 11, 12)]))
p.cmd("drive_on 0"); p.cmd("drive2 0"); settle(5)
p.cmd("drive10 1"); p.cmd("drive9 1")
s = settle()
check("two off, two others on: they take the room", {"drive9", "drive10"} <= set(on()) and len(s) == 1 and
      p.call("fxh_state", 16) == 2 and p.call("fxh_state", 17) == 2,
      f"{s} {[p.call('fxh_state', x) for x in (0, 1, 2, *range(11, 18))]} {note()}")
p.cmd("preset 31"); settle()
p.cmd("chain " + ",".join(NAMES[1:]))                      # OD/FX 1 leaves: room for one more
settle()
m = next(n for n in NAMES[1:] if n not in on())
p.cmd(f"{m} 1")
n4 = note()[0]
s = settle()
check("a block leaves the chain: another has room and stays on", m in on() and len(s) == 1 and note()[0] == n4, str(len(on())))
# room only in pieces: some heavy ones turn light, then another: every slot is packed again
FIT = len(kept)
H = NAMES[:FIT]                                            # (as many as fit in this build)
make(33, H, [9] * FIT)
p.cmd("preset 33"); settle()
for n in H[1:]:                                            # (light until the room for one more heavy one is there, in pieces)
    p.cmd(f"{n}_type 0"); settle(5)
    if p.call("fxmods_code_free") >= 8704:
        break
settle()
free = p.call("fxmods_code_free")
loads = lambda: sum(int(x.split()[0].split(",")[0]) for x in out.split("loads=")[1:])
p.usb_out.clear(); p.cmd("mods"); out = p.usb_out.decode(errors="replace"); l0 = loads()
p.cmd("chain " + ",".join(NAMES[:FIT + 1])); p.cmd(f"{NAMES[FIT]}_type 9"); p.cmd(f"{NAMES[FIT]} 1")
n5 = note()[0]
s = settle()
p.usb_out.clear(); p.cmd("mods"); out = p.usb_out.decode(errors="replace")
check("room only in pieces: packed again, none goes off", all(set(H) <= set(x) for x in s) and on() == NAMES[:FIT + 1] and
      note()[0] == n5 and loads() > l0 + 1, f"free {free}, loads {l0} -> {loads()}, on {len(on())}")
print("PASS" if not fails else f"{fails} FAILED")
sys.exit(1 if fails else 0)
