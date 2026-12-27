#!/usr/bin/env python3
"""v74: no code an interrupt can reach reads the resource area (flash 0x600C0000, app.ld .res); build 104: nor runs
from it (UI_COLD code lives there: a reachable function there, or a veneer's literal pointing there, fails).

The app's read-only data (menu text, labels, tables) lives there since v74, read in place (XIP). While a flash command
runs (saving a preset or a model), the flash can't be read: an interrupt that read it then would get garbage. So:

  * roots: every handler in the vector table, plus the callbacks the app hands to interrupt code (audio_set_*);
  * reachable: what those call directly (bl / b to another function), transitively;
  * reads: each reachable function's literal-pool constants and movw/movt pairs that point into the resource area.

Allowed: the crash screen (it draws with the fonts, which are there anyway; it runs once, after a fault or hang).
Indirect calls (blx rN) are listed: their targets are the DSP's own (libdsp, all in ITCM) or the roots below.

  python3 tests/res_check.py firmware/build/v7-ui.elf        -> "PASS ..." or what reads it, exit 1
Also used by tests/emu_flash.py (reachable()), which checks the reads the emulator sees at run time.
"""
import bisect
import re
import subprocess
import sys

RES_LO, RES_HI = 0x600C0000, 0x60140000
# build 182: the screens' code (183: all the main loop's own) runs from the SDRAM (app.ld .sdcode): main loop only, and not even the crash screen's
SD_LO, SD_HI = 0x801C0000, 0x80200000
# what main.c hands to interrupt code (audio.c's processor, tick and watch)
CALLBACKS = ["proc", "input_tick", "hang_watch"]
# allowed to read the resource area from interrupt context: the crash screen (fonts are there already)
ALLOWED = {"crash_draw", "crash_fill", "crash_save", "app_fault_report", "hang_watch", "fault_c", "HardFault_Handler",
           "MemManage_Handler", "BusFault_Handler", "UsageFault_Handler"}

FN = re.compile(r"^([0-9a-f]+) <([^>]+)>:$")
INS = re.compile(r"^\s+([0-9a-f]+):\s+(?:[0-9a-f]{4}(?: [0-9a-f]{4})?\s+)?(\S+)\s*(.*)$")


def objdump(elf, *args):
    return subprocess.run(["arm-none-eabi-objdump", *args, elf], capture_output=True, text=True, check=True).stdout


def image(elf):
    """ITCM contents (address -> bytes), from the ELF's sections below 0x40000."""
    out = subprocess.run(["arm-none-eabi-objcopy", "-O", "binary", "-R", ".res", elf, "/dev/stdout"],
                         capture_output=True, check=True).stdout
    return out


def parse(elf):
    funcs, cur = {}, None
    for line in objdump(elf, "-d").split("\n"):
        m = FN.match(line)
        if m:
            cur = m.group(2)
            if cur in funcs:                              # (static functions and veneers of the same name: all of them)
                cur += "@" + m.group(1)
            funcs[cur] = {"addr": int(m.group(1), 16), "ins": []}
            continue
        m = INS.match(line)
        if m and cur:
            funcs[cur]["ins"].append((int(m.group(1), 16), m.group(2), m.group(3)))
    return funcs


def vector_roots(elf, funcs):
    img = image(elf)
    by_addr = {f["addr"]: n for n, f in funcs.items()}
    roots = []
    for k in range(2, 16 + 160):                      # (word 0: the stack top; 1: reset, the main program)
        if 4 * k + 4 > len(img):
            break
        v = int.from_bytes(img[4 * k:4 * k + 4], "little")
        if k in (7, 8, 9, 10, 13):                    # (the app's own words: CRC, build, ...; startup.c)
            continue
        n = by_addr.get(v & ~1)
        if n and n not in roots and v & 1:
            roots.append(n)
    return roots


def analyse(elf):
    funcs = parse(elf)
    img = image(elf)
    word = lambda a: int.from_bytes(img[a:a + 4], "little") if a + 4 <= len(img) else None
    roots = vector_roots(elf, funcs) + [c for c in CALLBACKS if c in funcs]
    seen, todo, edges = set(), list(roots), {}
    starts = sorted((f["addr"], n) for n, f in funcs.items())
    holder = lambda v: starts[max(bisect.bisect_right(starts, (v, "\x7f")) - 1, 0)][1]   # the function an address is in
    reads, indirect = {}, {}
    while todo:
        f = todo.pop()
        if f in seen or f not in funcs:
            continue
        seen.add(f)
        regs = {}
        for addr, op, rest in funcs[f]["ins"]:
            m = re.match(r"([0-9a-f]+) <([^>+]+)(\+0x[0-9a-f]+)?>", rest.split("\t")[-1] if "\t" in rest else rest)
            if op.startswith(("bl", "b")) and not op.startswith(("blx", "bx", "bic")) and m:
                t = holder(int(m.group(1), 16))
                if t != f:
                    edges.setdefault(f, set()).add(t)
                    todo.append(t)
            if op in ("blx",) or (op == "bx" and "lr" not in rest):
                indirect.setdefault(f, []).append(addr)
            lit = re.search(r"\[pc(?:, #-?\d+)?\]\s*@ \(?(?:0x)?([0-9a-f]+)", rest)   # (a veneer: "[pc] @ addr")
            if op.startswith("ldr") and lit:
                v = word(int(lit.group(1), 16))
                if v is not None and (RES_LO <= v < RES_HI or SD_LO <= v < SD_HI):
                    reads.setdefault(f, set()).add(v)
            mw = re.match(r"(r\d+|ip|lr), #(\d+)", rest)
            if op.startswith("movw") and mw:
                regs[mw.group(1)] = int(mw.group(2))
            if op.startswith("movt") and mw and mw.group(1) in regs:
                v = regs.pop(mw.group(1)) | int(mw.group(2)) << 16
                if RES_LO <= v < RES_HI or SD_LO <= v < SD_HI:
                    reads.setdefault(f, set()).add(v)
    return {"roots": roots, "reachable": seen, "reads": reads, "indirect": indirect, "funcs": funcs}


def bounds(elf):
    """where .sdcode starts and ends"""
    out = subprocess.run(["arm-none-eabi-nm", elf], capture_output=True, text=True, check=True).stdout
    return {int(x.split()[0], 16) for x in out.split("\n") if x.endswith(("__sdcode_start", "__sdcode_end"))}


def pointers(elf, funcs):
    """the words of the ITCM image and .data that point into the screens' code, but for the veneers' (whose callers are
    direct, so followed): interrupt code could call one of those indirectly"""
    img, out = image(elf), []
    v_at = {f["addr"] + 4 * k for n, f in funcs.items() if "_veneer" in n for k in range(4)}
    b = bounds(elf)
    end = int(next(x.split()[0] for x in subprocess.run(["arm-none-eabi-nm", elf], capture_output=True, text=True,
                                                         check=True).stdout.split("\n") if x.endswith(" __sdcode_load")), 16)
    # (a word made of two instructions' halves is not a pointer: a literal disassembles as .word)
    code = {at for f in funcs.values() for at, op, _ in f["ins"] if not op.startswith(".")}
    for a in range(0, min(end, len(img)) - 3, 4):
        v = int.from_bytes(img[a:a + 4], "little")
        if SD_LO <= v < SD_HI and v & 1 and v < max(b) and a not in v_at and a not in code and a + 2 not in code:
            out.append((a, v))
    return out


def tables(elf, ptr, a):
    """build 183: the pointers that are in a table (.data) no interrupt code names: the main loop's own (the EQ's curves).
    The others are returned: interrupt code could call them."""
    nm = lambda *o: subprocess.run(["arm-none-eabi-nm", *o, elf], capture_output=True, text=True, check=True).stdout.split("\n")
    sym = {x.split()[2]: int(x.split()[0], 16) for x in nm() if len(x.split()) == 3}
    objs = sorted((int(x.split()[0], 16), int(x.split()[1], 16), x.split()[3]) for x in nm("-S")
                  if len(x.split()) == 4 and x.split()[2] in "dD")
    img, named, bad, ok = image(elf), set(), [], set()
    for f in a["reachable"]:                              # every data address interrupt code has in its literals
        for addr, op, rest in a["funcs"].get(f, {"ins": []})["ins"]:
            lit = re.search(r"\[pc(?:, #-?\d+)?\]\s*@ \(?(?:0x)?([0-9a-f]+)", rest)
            if op.startswith("ldr") and lit and int(lit.group(1), 16) + 4 <= len(img):
                named.add(int.from_bytes(img[int(lit.group(1), 16):int(lit.group(1), 16) + 4], "little"))
    for at, v in ptr:
        d = at - sym["__data_load"] + sym["__data_start"]
        o = next((o for o in objs if o[0] <= d < o[0] + o[1]), None) if at >= sym["__data_load"] else None
        if o is None or any(o[0] <= n < o[0] + o[1] for n in named):
            bad.append((at, v))
        else:
            ok.add(o[2])
    return bad, ok


def reachable(elf):
    return analyse(elf)["reachable"]


def main():
    elf = sys.argv[1]
    a = analyse(elf)
    bad = {f: v for f, v in a["reads"].items() if f not in ALLOWED}
    # build 104: code runs from the resource area too (UI_COLD): none of it may be reachable from an interrupt
    for f in sorted(a["reachable"]):
        if f in a["funcs"] and RES_LO <= a["funcs"][f]["addr"] < RES_HI and f not in ALLOWED:
            bad.setdefault(f, set()).add(a["funcs"][f]["addr"])
    # build 182: nor the screens' code, the crash screen included (a crash may be the SDRAM's)
    for f in sorted(a["reachable"]):
        at = {a["funcs"][f]["addr"]} if f in a["funcs"] else set()
        sd = {v for v in at | a["reads"].get(f, set()) if SD_LO <= v < SD_HI}
        if f == "crash_fill":                              # (it reads that code, to compare it with the flash's; runs none)
            sd -= bounds(elf)
        if sd:
            bad.setdefault(f, set()).update(sd)
    ptr, own = tables(elf, pointers(elf, a["funcs"]), a)
    for at, v in ptr:
        print(f"FAIL  the word at {at:#x} (ITCM) points to the SDRAM's code at {v:#x}: interrupt code could call it")
    if ptr:
        sys.exit(1)
    if bad:
        for f, v in sorted(bad.items()):
            print(f"FAIL  {f} (reachable from an interrupt) reads or runs from the resource area or the SDRAM: {', '.join(hex(x) for x in sorted(v))}")
        sys.exit(1)
    print(f"PASS  {len(a['roots'])} interrupt roots, {len(a['reachable'])} functions reachable, none reads the resource area or reaches the SDRAM's code "
          f"(crash screen allowed: {', '.join(sorted(f for f in a['reads'] if f in ALLOWED)) or 'none'}); "
          f"{sum(len(v) for v in a['indirect'].values())} indirect calls in {', '.join(sorted(a['indirect']))}"
          f"; the main loop's own tables: {', '.join(sorted(own)) or 'none'}")


if __name__ == "__main__":
    main()
