#!/usr/bin/env python3
"""The firmware's own effects as modules: every OD/FX, Comp, Mod, Delay and Reverb type (dsp/fx_engine.h) built as a module
(dsp/modules/engine.cpp, with the firmware's flags), checked in the emulator like `osfx.py build` checks a module (it
starts and plays touching nothing outside its own memory; its stack measured), and packed for the resource area:

    python3 -I tools/fxmods.py OUT          (from firmware/: make does this; OUT the build directory)

writes OUT/fxmods/<kind>-<type>.osfx, OUT/fxpack.bin and OUT/fxpack.S (which puts the pack in .res, symbol fxpack).
Each module's id is os.<slug> (IDS), its author Open Stomp, version 1; a STEREO engine's module is OSFX_FLAG_STEREO.

The pack (drivers/fxstore.c reads it): u32 magic "FXPK", u32 count, then count entries {u8 kind (fx_engine.h K_*),
u8 type, u16 0, u32 offset, u32 size}, then the module files, each at an offset that is a multiple of 8.
Build 77: the resource area holds it compressed (lz() below: "FXPZ", the pack's size, its CRC-32, the stream's size,
then the stream); the firmware unpacks it once into fxpack_ram (.sdram, reserved here at the pack's size). The
modules share most of their code, so one stream over all of them takes about a third of the room."""
import os, struct, subprocess, sys, zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import osfx  # noqa: E402

FW = osfx.FW
K_OD, K_MOD, K_DLY, K_REV, K_COMP = 1, 5, 6, 7, 11
TYPES = {
    K_OD: ["Drive", None, None, "Yellow Dist", "Boost RC", "Boost AC", "Red Drive", "Cruncher", "Face Fuzz",
           "ST Drive"],
    K_MOD: ["Chorus", "Vibrato", "Flanger", "Phaser", "Uni-Vibe", "Tremolo", "Rotary", "Env Filter", "Detune"],
    K_DLY: ["Digital Delay", "Analog Delay", "Tape Delay", "Mod Delay", "Reverse Delay"],
    K_REV: ["Room", "Hall", "Plate", "Spring", "Shimmer"],
    K_COMP: ["Red Comp", "RS Comp"],                       # (build 177: a block of their own; OD/FX 1, 2 before)
}
IDS = {                                                   # (osfx_abi.h: a preset finds an installed module by its id)
    K_OD: ["os.drive", None, None, "os.yellow-dist", "os.boost-rc", "os.boost-ac", "os.red-drive",
           "os.cruncher", "os.face-fuzz", "os.st-drive"],
    K_MOD: ["os.chorus", "os.vibrato", "os.flanger", "os.phaser", "os.uni-vibe", "os.tremolo", "os.rotary",
            "os.env-filter", "os.detune"],
    K_DLY: ["os.digital-delay", "os.analog-delay", "os.tape-delay", "os.mod-delay", "os.reverse-delay"],
    K_REV: ["os.room", "os.hall", "os.plate", "os.spring", "os.shimmer"],
    K_COMP: ["os.red-comp", "os.rs-comp"],
}
AUTHOR, VERSION = "Open Stomp", 1
KIND = {K_OD: ("Drive", "od"), K_MOD: ("Mod", "mod"), K_DLY: ("Delay", "dly"), K_REV: ("Reverb", "rev"),
        K_COMP: ("Comp", "comp")}
# the knobs as the block gets them (os_dsp.h), with values the check plays them at
KNOBS = {
    K_OD: [("1", 0, 1, 0.5), ("2", 0, 1, 0.5), ("3", 0, 1, 0.5), ("4", 0, 1, 0.5)],
    K_MOD: [("1", 0, 10, 1.0), ("2", 0, 1, 0.5), ("3", 0, 1, 0.5), ("4", 0, 1, 0.5), ("5", 0, 1, 0.5)],
    K_DLY: [("Feedback", 0, 1, 0.4), ("Mix", 0, 1, 0.4), ("3", 0, 1, 0.5), ("4", 0, 1, 0.5), ("Time", 20, 2000, 300)],
    K_REV: [("1", 0, 1, 0.5), ("2", 0, 99, 20), ("3", 0, 1, 0.5), ("4", 0, 1, 0.3)],
    K_COMP: [("1", 0, 1, 0.5), ("2", 0, 1, 0.5)],
}
SRC = [os.path.join(FW, "dsp", f) for f in ("modules/engine.cpp", "fx_engine.h", "fx_types.h", "od_fx.h", "os_fx.h",
                                            "os_math.h", "os4_fir.h", "eq_design.h")] + \
      [os.path.join(FW, "sdk/os/osfx_abi.h"), os.path.join(FW, "sdk/module/module.ld")]


def link(kind, t, d):
    cxxflags, dspflags = osfx.make_var("CXXFLAGS"), osfx.make_var("DSPFLAGS")
    elf = os.path.join(d, f"{KIND[kind][1]}{t}.elf")
    r = subprocess.run(["arm-none-eabi-g++", *cxxflags.split(), f"-DENG_KIND={kind}", f"-DENG_TYPE={t}", "-nostdlib",
                        "-Wl,-q", "-Wl,--gc-sections", "-T", os.path.join(FW, "sdk/module/module.ld"),
                        os.path.join(FW, "dsp/modules/engine.cpp"), *osfx.arm_objs(d, dspflags), "-lgcc", "-o", elf],
                       cwd=FW, capture_output=True, text=True)
    if r.returncode:
        sys.stderr.write(r.stderr)
        osfx.die(f"building {TYPES[kind][t]} failed")
    return elf


def arenas():
    """each engine's arena (floats), object size and whether it is stereo, from a host build of fx_engine.h"""
    import tempfile
    src = '#include "fx_engine.h"\n#include <cstdio>\n' + "int main() {\n" + "".join(
        f'    printf("{k} {t} %u %zu %d\\n", (unsigned)fxe::Pick<{k}, {t}>::E::ARENA, sizeof(fxe::Pick<{k}, {t}>::E), '
        f'(int)fxe::Pick<{k}, {t}>::E::STEREO);\n'
        for k in TYPES for t in range(len(TYPES[k])) if TYPES[k][t]) + "}\n"
    with tempfile.TemporaryDirectory() as tmp:
        c, exe = os.path.join(tmp, "a.cpp"), os.path.join(tmp, "a")
        open(c, "w").write(src)
        tp = os.path.join(FW, "third_party")
        r = subprocess.run([osfx.cxx()[0], "-std=c++17", "-D__GNUC_PYTHON__", "-I" + os.path.join(FW, "dsp"),
                            "-I" + os.path.join(tp, "CMSIS-DSP/Include"), "-I" + os.path.join(tp, "CMSIS-DSP/PrivateInclude"),
                            c, "-o", exe], capture_output=True, text=True)
        if r.returncode:
            sys.stderr.write(r.stderr)
            osfx.die("measuring the engines failed")
        out = subprocess.run([exe], capture_output=True, text=True).stdout
    res = {}
    for line in out.split("\n"):
        if line.strip():
            k, t, a, s, st = map(int, line.split())
            res[(k, t)] = (a, s, bool(st))
    return res


def build_one(kind, t, arena_floats, stereo, cache):
    name = TYPES[kind][t]
    key = osfx.digest(*(open(f, "rb").read() for f in SRC), osfx.make_var("CXXFLAGS"), kind, t, arena_floats, stereo,
                      open(os.path.abspath(__file__), "rb").read(), open(os.path.join(FW, "../tools/osfx.py"), "rb").read())
    d = os.path.join(cache, f"fxmod-{key}")
    out = os.path.join(d, "module.osfx")
    if os.path.exists(out):
        return open(out, "rb").read(), open(os.path.join(d, "report")).read()
    os.makedirs(d, exist_ok=True)
    elf = link(kind, t, d)
    knobs = [dict(name=n, lo=float(lo), hi=float(hi), **{"def": float(df)}, unit="", log=False, labels=[])
             for n, lo, hi, df in KNOBS[kind]]
    inf = dict(name=name, kind=KIND[kind][0], knobs=knobs, memory=4 * arena_floats, ring_out=kind in (K_DLY, K_REV),
               id=IDS[kind][t], author=AUTHOR, version=VERSION, stereo=stereo)
    defaults = [k["def"] for k in knobs]
    f = osfx.pack(elf, inf, 16 * 1024, 0)
    cost2 = 0
    try:
        cost, used, peak, _, _ = osfx.try_module(f, blocks=48, knobs=defaults)
        if stereo:                                           # (and as a stereo block: its cost, its stack)
            cost2, used2, _, _, _ = osfx.try_module(f, blocks=48, knobs=defaults, chans=2)
            used = max(used, used2)
    except ValueError as ex:
        osfx.die(f"{name}: the module failed its check: {ex}")
    stack = max(1024, (used + 104 + 256 + 255) & ~255)       # (104: an interrupt's frame, stacked there)
    f = osfx.pack(elf, inf, stack, cost)
    try:
        osfx.try_module(f, blocks=8, knobs=defaults)
        if stereo:
            osfx.try_module(f, blocks=8, knobs=defaults, chans=2)
    except ValueError as ex:
        osfx.die(f"{name}: the module failed its check: {ex}")
    _, _, h, lay = osfx.load(f, osfx.MOD_CODE, osfx.MOD_RAM)
    rep = f"{name:16s} {len(f):6,} B  code {h['code_size']:6,}  RAM {lay['end'] - osfx.MOD_RAM:9,}  stack {stack:5,} " \
          f"(used {used:5,})  {cost:7,} instr/block" + (f"  stereo {cost2:7,}" if stereo else "")
    open(os.path.join(d, "report"), "w").write(rep)
    open(out, "wb").write(f)
    return f, rep


def lz(d):
    """LZ4's block format, the smallest there is with matches found by hash chain (priced back from the end): tokens
    (literals << 4 | match - 4, 15: more bytes follow, 255 each), the literals, a u16 offset back (1..65535); the last
    token has literals only (drivers/fxstore.c unlz)."""
    n, out, chains = len(d), bytearray(), {}
    best = [(0, 0)] * (n + 1)                                # the longest match at each place, and its offset
    for i in range(n - 3):
        key, m = d[i:i + 4], 0
        for j in reversed(chains.setdefault(key, [])):
            if i - j > 65535:
                break
            if m and (i + m >= n or d[j + m] != d[i + m]):
                continue
            k = 4
            while i + k < n and d[j + k] == d[i + k]:
                k += 1
            if k > m:
                m, best[i] = k, (k, i - j)
                if k > 600:
                    break
        chains[key].append(i)
        if len(chains[key]) > 512:
            del chains[key][:128]

    def more(v):
        while v >= 255:
            out.append(255)
            v -= 255
        out.append(v)

    def ext(v):                                              # the bytes past a token's 15
        return 0 if v < 15 else 1 + (v - 15) // 255
    # from the end: what the rest costs, starting with a literal or with a match of each length
    cost, step, lrun = [0] * (n + 1), [0] * (n + 1), [0] * (n + 1)
    cost[n] = 1
    for i in range(n - 1, -1, -1):
        r = lrun[i + 1] + 1
        c, s, l = cost[i + 1] + 1 + ext(r) - ext(r - 1), 1, r
        m = best[i][0]
        for k in range(4, m + 1) if m <= 40 else [*range(4, 20), *range(m - 20, m + 1)]:
            v = cost[i + k] + 3 + ext(k - 4)
            if v < c or (v == c and s == 1):
                c, s, l = v, k, 0
        cost[i], step[i], lrun[i] = c, s, l
    i = lit = 0
    while i < n:
        if step[i] == 1:
            i += 1
            continue
        ln, m, off = i - lit, step[i], best[i][1]
        out.append(min(ln, 15) << 4 | min(m - 4, 15))
        if ln >= 15:
            more(ln - 15)
        out.extend(d[lit:i])
        out.extend(struct.pack("<H", off))
        if m - 4 >= 15:
            more(m - 19)
        i += m
        lit = i
    ln = n - lit
    out.append(min(ln, 15) << 4)
    if ln >= 15:
        more(ln - 15)
    out.extend(d[lit:n])
    return bytes(out)


def unlz(z, n):
    """lz()'s inverse (the firmware's, in Python: the build checks the stream)"""
    s, o = 0, bytearray()
    while len(o) < n:
        t = z[s]; s += 1
        ln = t >> 4
        if ln == 15:
            while True:
                b = z[s]; s += 1; ln += b
                if b != 255:
                    break
        o += z[s:s + ln]; s += ln
        if len(o) >= n:
            break
        off = z[s] | z[s + 1] << 8; s += 2
        m = t & 15
        if m == 15:
            while True:
                b = z[s]; s += 1; m += b
                if b != 255:
                    break
        for _ in range(m + 4):
            o.append(o[-off])
    return bytes(o)


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    out = os.path.abspath(sys.argv[1])
    os.makedirs(os.path.join(out, "fxmods"), exist_ok=True)
    cache = os.path.join(out, "fxmods", ".cache")
    sizes = arenas()
    entries, blobs, reports = [], [], []
    for kind in TYPES:
        for t in range(len(TYPES[kind])):
            if not TYPES[kind][t]:
                continue
            f, rep = build_one(kind, t, sizes[(kind, t)][0], sizes[(kind, t)][2], cache)
            open(os.path.join(out, "fxmods", f"{KIND[kind][1]}-{t}.osfx"), "wb").write(f)
            entries.append((kind, t))
            blobs.append(f)
            reports.append(rep)
    off = 8 + 12 * len(entries)
    off = (off + 7) & ~7
    head, body = struct.pack("<II", 0x4B505846, len(entries)), b""
    for (kind, t), f in zip(entries, blobs):
        head += struct.pack("<BBHII", kind, t, 0, off + len(body), len(f))
        body += f + bytes(((len(f) + 7) & ~7) - len(f))
    head += bytes(((len(head) + 7) & ~7) - len(head))
    pack = head + body
    open(os.path.join(out, "fxpack.bin"), "wb").write(pack)
    z = lz(pack)
    if unlz(z, len(pack)) != pack:
        osfx.die("fxmods: the compressed pack doesn't unpack to the pack")
    zf = struct.pack("<IIII", 0x5A505846, len(pack), zlib.crc32(pack), len(z)) + z
    open(os.path.join(out, "fxpack.z"), "wb").write(zf)
    open(os.path.join(out, "fxpack.S"), "w").write(
        '/* tools/fxmods.py: the effect modules, compressed in the resource area; unpacked into fxpack_ram */\n'
        '    .section .res.fxpack,"a"\n    .balign 8\n    .global fxpack_z\n    .type fxpack_z, %object\nfxpack_z:\n'
        f'    .incbin "{os.path.join(out, "fxpack.z")}"\n    .size fxpack_z, . - fxpack_z\n'
        '    .section .sdram.fxpack,"aw",%nobits\n    .balign 8\n    .global fxpack_ram\n    .type fxpack_ram, %object\n'
        f'fxpack_ram:\n    .space {(len(pack) + 7) & ~7}\n    .size fxpack_ram, . - fxpack_ram\n')
    open(os.path.join(out, "fxmods", "report.txt"), "w").write(
        "\n".join(reports) + f"\npack {len(pack):,} bytes, compressed {len(zf):,}\n")
    print("\n".join(reports))
    print(f"fxmods: {len(entries)} modules, pack {len(pack):,} bytes, compressed {len(zf):,}")


if __name__ == "__main__":
    main()
