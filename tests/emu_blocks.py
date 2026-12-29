#!/usr/bin/env python3
"""The AMP and Comp blocks (build 177) and files for the Gate, the EQs and the Wah (178) on the pedal's screen, keys and presets: the firmware's own UI and commands in
Unicorn (tools/guide_screens.py's pedal). An AMP is empty until an amp's file is installed; the comps are out of OD/FX;
a file installed again as another kind of block moves there.

    python3 -I tests/emu_blocks.py firmware/build/v7-ui.elf [DIR for the screens] [an amp's .h to show]"""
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
AMP, AMP2, COMP, COMP2 = 28, 29, 30, 31                    # (instances: os_dsp.h DSP_X0 + 20 ..)
K_AMP, K_COMP = 10, 11
fails = 0


def check(what, ok, info=""):
    global fails
    print(f"{'PASS' if ok else 'FAIL'}  {what}  {info}", flush=True)
    fails += not ok


def val(k):
    return struct.unpack("<f", mu.mem_read(KEYS[k], 4))[0]


def build(text, d, name):
    h, out = os.path.join(d, name + ".h"), os.path.join(d, name + ".osfx")
    open(h, "w").write(text)
    r = subprocess.run([sys.executable, "-I", str(ROOT / "tools/osfx.py"), "build", h, "-o", out], capture_output=True, text=True)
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


def text(fn, *a):
    return bytes(mu.mem_read(p.call(fn, *a) & 0xFFFFFFFF, 40)).split(b"\0")[0].decode()


def types(i):
    """the Type list of view i (fxtypes.h)"""
    p.call("tv_poll")
    k = {1: 0, 10: 4, 11: 5, 4: 6, 0: 7, 8: 8}[mu.mem_read(sym["tv_kind"] + i, 1)[0]]
    n = p.rd(sym["tv_n"] + 4 * k)
    return [text("tv_label", i, j) for j in range(n)]


def number(i):
    h = 2166136261
    for c in i.encode():
        h = ((h ^ c) * 16777619) & 0xFFFFFFFF
    return 0x800000 | h & 0x7FFFFF


def shot(name):
    if len(sys.argv) > 2:
        os.makedirs(sys.argv[2], exist_ok=True)
        open(os.path.join(sys.argv[2], name + ".png"), "wb").write(p.png())


src = open(ROOT / "tests/data/modfx/sixteen.h").read().replace("test.sixteen", "test.amp-one")
with tempfile.TemporaryDirectory() as t:
    as_od = build(src, t, "od")
    as_amp = build(src.replace("Kind::Drive", "Kind::Amp").replace('"Sixteen"', '"Amp One"'), t, "amp")
    small = build((ROOT / "firmware/sdk/effects/red_drive.h").read_text().replace("Kind::Drive", "Kind::Comp")
                  .replace('.id("', '.id("test.').replace("../os/", "os/"), t, "comp")
    src2 = src.replace('"Sixteen"', '"{0}"').replace("test.amp-one", "test.{1}")
    eq16 = build(src2.replace("{0}", "My Eq").replace("{1}", "my-eq").replace("Kind::Drive", "Kind::Eq"), t, "eq")
    gate16 = build(src2.replace("{0}", "My Gate").replace("{1}", "my-gate").replace("Kind::Drive", "Kind::Gate"), t, "gate")
    wah3 = build((ROOT / "firmware/sdk/effects/red_drive.h").read_text().replace("Kind::Drive", "Kind::Wah")
                 .replace('.id("', '.id("test.wah-').replace("../os/", "os/"), t, "wah")
    ares = build(open(sys.argv[3]).read(), t, "ares") if len(sys.argv) > 3 else None
check("a file for the new blocks is a Drive to older firmware and Managers, ABI 2 up to 8 knobs; its block besides",
      struct.unpack_from("<H", as_amp, 6)[0] == 3 and struct.unpack_from("<H", small, 6)[0] == 2 and small[53] <= 8 and
      (as_amp[52], as_amp[55], small[52], small[55], as_od[55]) == (0, 5, 0, 6, 0))

assert p.call("p_create", 40, 1) == 0
b = p.call("chain_add", K_AMP, 0)
p.tick()
check("an AMP with no amp installed: added, its Type says None, no controls", b == AMP and val("ampsim_type") == 0 and
      types(17) == [] and text("tv_label", 17, 0) == "None", f"{b} {types(17)}")
p.call("ui_select", AMP); shot("0-amp-home"); p.ui(press=1); shot("1-amp-none"); p.ui(back=1)
check("the comps are out of OD/FX, in a block of their own", types(13) == types(0) and len(types(0)) == 8 and
      not [n for n in types(0) if "Comp" in n] and sorted(types(19)) == ["RS Comp", "Red Comp"], f"{types(0)} {types(19)}")

r = fxput(as_od)
check("an amp's file for OD/FX is listed there", r.startswith("ok") and "Sixteen" in types(0) and types(17) == [], r)
r = fxput(as_amp)
check("the same id installed for AMP: it moves there", r.startswith("ok") and "Sixteen" not in types(0) and types(17) == ["Amp One"], r)
r = fxput(small)
check("a file for Comp is listed after the factory's", r.startswith("ok") and len(types(19)) == 3, f"{r} {types(19)}")
i = next(i for i in range(p.call("fxreg_count")) if f" num={number('test.amp-one')} " in reply(f"fxinfo {i}"))
check("fxinfo: kind=10", " kind=10 " in reply(f"fxinfo {i}"))

p.call("chain_remove", AMP)
b = p.call("chain_add", K_AMP, 0); p.call("x_poll"); p.tick()
check("an AMP added now takes the first amp there is, its sixteen knobs at the amp's", val("ampsim_type") == number("test.amp-one") and
      all(abs(val(f"ampsim_k{j}") - (0.10 + 0.05 * j)) < 1e-6 for j in range(16)), str(val("ampsim_type")))
nm = lambda b_: bytes(mu.mem_read(p.rd(sym["ublk"] + (p.size["ublk"] // 32) * b_), 12)).split(b"\0")[0].decode()
amp = "AMP" if custom else "Amp Sim"
n1 = nm(AMP)
b2, c1, c2 = p.call("chain_add", K_AMP, 0), p.call("chain_add", K_COMP, 1), p.call("chain_add", K_COMP, 0)
p.call("x_poll"); p.tick()
check("two of each at most, numbered", (b2, c1, c2) == (AMP2, COMP, COMP2) and n1 == amp and
      [nm(x) for x in (AMP, AMP2, COMP, COMP2)] == [amp + " 1", amp + " 2", "Comp 1", "Comp 2"] and
      p.call("chain_add", K_AMP, 0) & 0xFFFFFFFF == 0xFFFFFFFF and p.call("chain_add", K_COMP, 0) & 0xFFFFFFFF == 0xFFFFFFFF,
      str([nm(x) for x in (AMP, AMP2, COMP, COMP2)]))
check("chain: by their names", reply("chain") == "chain free comp,ampsim,ampsim2,comp2", reply("chain"))
p.cmd("comp2_type 1"); p.call("x_poll")
for j in range(16):
    p.cmd(f"ampsim2_k{j} {0.9 - 0.05 * j:.2f}")
p.cmd("comp_k0 0.33")
p.cmd("preset_save 41 Blocks"); p.cmd("preset 1"); p.cmd("preset 41")
check("a preset keeps them", reply("chain") == "chain free comp,ampsim,ampsim2,comp2" and val("comp2_type") == 1 and
      abs(val("comp_k0") - 0.33) < 1e-6 and max(abs(val(f"ampsim2_k{j}") - (0.9 - 0.05 * j)) for j in range(16)) < 1e-5 and
      val("ampsim2_type") == number("test.amp-one"))
pp = 29                                                    # (main.c FS_PP: the jobs after it: OD/FX 4..10, these four)
check("footswitch jobs for them", [text("lab_fs", pp + 8 + k) for k in range(4)] ==
      [amp + " on/off", amp + " 2 on/off", "Comp on/off", "Comp 2 on/off"] and
      [p.call("fs_target", pp + 8 + k) for k in range(4)] == [COMP - 2, COMP - 1, COMP, COMP2],
      str([p.call("fs_target", pp + 8 + k) for k in range(4)]))
p.call("ui_select", COMP); p.tick(); shot("2-home")
p.ui(press=1); shot("3-comp"); p.ui(back=1)
if ares:
    r = fxput(ares)
    check("the amp given installs", r.startswith("ok"), r)
    p.cmd(f"ampsim_type {number('psicojimi.ares-amp')}"); p.call("x_poll"); p.tick()
p.call("ui_select", AMP); p.tick(); shot("4-home-amp")
p.ui(press=1); shot("5-amp-page"); p.ui(back=1)
r = reply(f"fxdel {number('test.amp-one')}")
p.tick()
check("an amp deleted: its block says Missing", text("tv_label", 18, p.rd(sym["tv_n"] + 16)) == "Missing", r)

# build 178: the Gate, the EQs and the Wah take files; the factory EQs and Wahs are modules
f0 = [text("tv_label", 5, 0), types(4), types(23)]
check("factory types: Noise Gate; the three EQs; the five Wahs", f0[0] == "Noise Gate" and
      sorted(f0[1]) == ["Graphic 10", "Graphic 6", "Parametric"] and sorted(f0[2]) == ["Bass", "Classic", "Vintage", "Vocal", "Wide"], str(f0))
NP = g.BUF + 0x700


def rows(fn):
    r = p.call(fn, NP) & 0xFFFFFFFF
    return [bytes(mu.mem_read(p.rd(r + 28 * j), 16)).split(b"\0")[0].decode() for j in range(mu.mem_read(NP, 1)[0])]


check("no gate installed: the Gate's page as it was", rows("gate_variant") == ["Threshold"], str(rows("gate_variant")))
# build 212: what the pedal answers
p.cmd("chain empty")
r = reply("chain align")
check("align without a DI is an error", r == "err di: not in the chain", r)
p.cmd("chain di"); p.call("x_poll"); p.tick()
r = reply("chain align")
check("align with the DI in the chain answers ok", r == "ok align: play now", r)
p.cmd("chain fixed")
r = [reply("chain clear"), reply("chain empty")]
check("a fixed chain says it can't be emptied", r == ["err chain: make it free first"] * 2, str(r))
p.cmd("chain free")
p.cmd("chain empty")
bs = [p.call("chain_add", k, 0) for k in (0, 8, 4, 4, 4)]; p.tick()
check("Gate, Wah and three EQs in a chain", bs == [0, 17, 4, 10, 11], str(bs))
p.call("ui_select", 4); p.tick(); p.ui(press=1); shot("6-eq"); p.ui(back=1)
r = [fxput(x) for x in (eq16, gate16, wah3)]
check("files for them install", all(x.startswith("ok") for x in r) and "My Eq" in types(21) and "My Gate" in types(5) and len(types(23)) == 6, str(r))
check("... and the Gate has a Type row now", rows("gate_variant") == ["Type", "Threshold"], str(rows("gate_variant")))
p.cmd("wah_pos 0.7"); p.cmd("wah_mix 0.4")
p.cmd("wah_type 3"); p.call("x_poll")
check("another factory Wah: the same settings", abs(val("wah_mix") - 0.4) < 1e-6 and abs(val("wah_pos") - 0.7) < 1e-6)
wn = next(int(x.split("=")[1]) for x in r[2].split() if x.startswith("num="))
for k, n in (("eq_type", number("test.my-eq")), ("eq3_type", number("test.my-eq")), ("gate_type", number("test.my-gate")), ("wah_type", wn)):
    p.cmd(f"{k} {n}")
p.call("x_poll"); p.tick()
check("the modules' own knobs, at their defaults; the Wah's position stays where the pedal has it",
      max(abs(val(f"{b}{j}") - (0.10 + 0.05 * j)) for b in ("eq_m", "gate_m", "eq3_k") for j in range(16)) < 1e-6 and
      abs(val("wah_pos") - 0.7) < 1e-6, str([val("eq_m3"), val("gate_m3"), val("eq3_k3"), val("wah_pos"), val("wah_mix")]))
check("an installed EQ has no curve, a factory one does", p.rd(sym["eq_curve"]) == 0 and p.rd(sym["xeq_curve"]) != 0 and p.rd(sym["xeq_curve"] + 8) == 0)
p.cmd("gate_m9 0.42"); p.cmd("eq_m15 0.24"); p.cmd("wah_level 0.9")
p.cmd("preset_save 42 Files"); p.cmd("preset 1"); p.cmd("preset 42")
check("a preset keeps them", val("gate_type") == number("test.my-gate") and abs(val("gate_m9") - 0.42) < 1e-6 and
      abs(val("eq_m15") - 0.24) < 1e-6 and val("wah_type") == wn and abs(val("wah_level") - 0.9) < 1e-6 and
      val("eq2_type") == (2 if custom else 0), str([val("gate_type"), val("gate_m9"), val("eq_m15"), val("wah_level")]))
p.call("ui_select", 0); p.tick(); p.ui(press=1); shot("7-gate-file"); p.ui(back=1)
p.call("ui_select", 4); p.tick(); p.ui(press=1); shot("8-eq-file"); p.ui(back=1)
p.call("ui_select", 17); p.tick(); p.ui(press=1); shot("9-wah-file"); p.ui(back=1)
print("ALL PASS" if not fails else f"{fails} FAILED")
sys.exit(fails != 0)
