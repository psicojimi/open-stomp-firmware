#!/usr/bin/env python3
"""fxskin (build 206): what CUSTOM draws an effect with, as the Managers read it, from the firmware's own commands in
Unicorn: an installed effect with a skin and colour art, one without, the factory art, and "same" for a kept one.

    python3 -I tests/emu_fxskin.py firmware/build/v7-ui.elf"""
import os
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
fails = 0


def check(what, ok, info=""):
    global fails
    print(f"{'PASS' if ok else 'FAIL'}  {what}  {info}", flush=True)
    fails += not ok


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


if "ui_custom_factory_art" not in sym:
    sys.exit("SKIP  no CUSTOM interface in this build")
with tempfile.TemporaryDirectory() as t:
    art, plain = build(ROOT / "firmware/sdk/effects/art_pedal.h", t), build(ROOT / "firmware/sdk/effects/chorus.h", t)
r = [fxput(art), fxput(plain)]
check("both install", all(x.startswith("ok") for x in r), str(r))


def module(ident):
    return next(i for i in range(p.call("fxreg_count")) if f" id={ident} " in reply(f"fxinfo {i}"))


def fields(line):
    return dict(t.split("=", 1) for t in line.split() if "=" in t)


ids = []
for f in (art, plain):
    num = next(i for i in range(p.call("fxreg_count") - 1, -1, -1) if " where=installed " in reply(f"fxinfo {i}")
               and i not in ids)
    ids.append(num)
got = [(i, reply(f"fxskin {i}")) for i in ids]
lens = {len(fields(x).get("art", "")) for _, x in got}
check("an installed effect with art sends its skin (76 bytes) and art (2240)", 4480 in lens,
      str([(x[:40], len(x)) for _, x in got]))
i, x = next((i, x) for i, x in got if len(fields(x).get("art", "")) == 4480)
k = fields(x)
check("the skin is a struct osfx_skin", len(k["skin"]) == 152 and k["skin"].startswith("534b4e31"), k["skin"][:16])
check("the art is the file's", bytes.fromhex(k["art"]) in art)
check("the same sum answers same", reply(f"fxskin {i} {k['sum']}") == f"fxskin {i} sum={k['sum']} same")
check("another sum answers all of it", reply(f"fxskin {i} 1") == x)
check("a factory module: nothing of its own", reply("fxskin 0").endswith(" skin=- art=-"), reply("fxskin 0")[:60])
f0 = reply("fxskin f0")
check("the factory art", f0.startswith("fxskin f0 sum=") and " skin=- art=" in f0 and len(fields(f0)["art"]) == 4480)
from unicorn.arm_const import UC_ARM_REG_SP  # noqa: E402

mu.mem_write(mu.reg_read(UC_ARM_REG_SP) - 12000, b"A" * 11900)          # (the reply goes out in pieces)
check("a long reply over a used stack has nothing else in it", reply("fxskin f0") == f0)
check("past the last one", reply("fxskin f12") == "err fxskin" and reply("fxskin 999") == "err fxskin")
di = reply("fxskin f11")                                  # build 212: the DI's art
check("the DI's art (f11)", di.startswith("fxskin f11 sum=") and " skin=- art=" in di and len(di.split("art=")[1]) == 4480)
check("no number", reply("fxskin").startswith("err fxskin"))
sys.exit(1 if fails else 0)
