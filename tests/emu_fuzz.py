#!/usr/bin/env python3
"""Every screen of the pedal, opened and used at random, on the firmware in Unicorn (tools/guide_screens.py's pedal).

The memory the start doesn't clear holds random bytes, as at power-on, and so do .sdram and .tuner, which startup.c
clears (build 181): a table read before it is filled points nowhere, and stops the test (build 179: Assign MIDI >
Actions). While the flash is written, the resource area can't be read (build 180: marking a crash as seen).

Unicorn can skip instructions after an IT block (tests/thumb_it.py; its full workaround is too slow for so many
screens): a step that fails is done again from where it began with that worked around, and only counts if it fails too.

    python3 -I tests/emu_fuzz.py firmware/build/v7-ui.elf [first seed [seeds [steps]]]"""
import copy
import os
import random
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "tests")]
import guide_screens as g  # noqa: E402
import thumb_it  # noqa: E402
from elftools.elf.elffile import ELFFile  # noqa: E402

RAM = ((0x20000000, 0x40000), (0x20200000, 0x80000), (0x402A8000, 0x400), (0x80000000, 0x300000))

elf = sys.argv[1]
first, seeds, steps = [int(a) for a in sys.argv[2:5]] + [1, 1, 100][len(sys.argv) - 2:]
nam = os.environ.get("OS_TEST_NAM") or subprocess.run([str(ROOT / "tests/test_nam.sh")], capture_output=True, text=True,
                                                      check=True).stdout.strip()
BLOCKS = ("gate wah comp comp2 drive drive2 drive3 drive4 drive5 ampsim ampsim2 amp amp2 cab cab2 eq eq2 eq3 mod mod2 "
          "mod3 mod4 mod5 delay delay2 delay3 rev rev2 split").split()
CMDS = ["scene 2", "scene 1", "preset 1", "preset 2", "preset 41", "preset_save 41 Fuzz", "preset_save 7", "preset_delete 7",
        "preset_new 8 free", "preset_new 9 fixed", "chain free", "chain fixed", "chain clear", "tuner on", "tuner off",
        "settings", "presets", "slots", "slots ir", "themes", "fxlist", "fxinfo 0", "fxinfo 40", "perf", "help", "crashlog",
        "ma", "ma actions", "ma listen", "ma listen off", "ma state", "ma clear p", "cc", "cc list ch pd pin", "cc targets",
        "cc clear p", "cc learn on", "cc learn off", "loop wave", "tap"]


def walk(seed):
    os.environ["OS_TEST_SEED"] = str(seed)
    r = random.Random(seed)
    trail, again = [], []
    p = g.Pedal(elf, nam, tiny=seed % 4 == 0, guard=True)
    sym, now = p.sym, 100000
    polls = [n for n in ("cced_poll", "pp_map_poll", "ml_poll", "x_poll", "pd_poll") if n in sym]
    timed = [n for n in ("cc_poll", "fsm_poll", "pins_poll", "meters_poll") if n in sym]
    ngroup = p.size["groups"] // 36
    seen, pages = set(), 0

    def run(ms=20):
        nonlocal now
        now += ms
        p.wr(sym["main_ms"], now)
        for n in timed:
            p.call(n, now)
        for n in polls:
            p.call(n)
        p.tick()

    def act(what, a):
        if what == "cmd":
            p.cmd(a[0])
        elif what == "midi":
            p.mu.mem_write(g.BUF + 0x800, bytes([a[0] >> 4, *a]))
            p.call("midi_in", g.BUF + 0x800, now * 1000)
        elif what == "settings":                              # that Settings page
            rows = p.rd(sym["groups"] + 36 * a[0] + 4)
            p.call("ui_settings_at", rows or p.rd(sym["groups"] + 4), 0, -1)
            if not rows:                                      # (a page of lines, or a block's page)
                p.call("ui_settings_go", a[0])
        else:
            p.call(what, *a)
        p.call("ui_refresh")                                  # (drawn at once, before the main loop fills its rows)

    def do(what, *a, ms=20):
        nonlocal now
        trail.append((what, *a))
        kept = [bytes(p.mu.mem_read(*m)) for m in RAM], bytes(p.flash), copy.deepcopy(p.st), now
        try:
            act(what, a)
            run(ms)
        except SystemExit as e:                               # (guide_screens' fault)
            for (at, _), b in zip(RAM, kept[0]):
                p.mu.mem_write(at, b)
            p.flash[:], p.st, now = kept[1], kept[2], kept[3]
            hooks = []
            with open(elf, "rb") as f:
                thumb_it.install(p.mu, ELFFile(f), hooks=hooks)
            p.mu.ctl_flush_tb()
            act(what, a)
            run(ms)
            for h in hooks:
                p.mu.hook_del(h)
            p.mu.ctl_flush_tb()
            again.append(str(e))

    try:
        assert p.call("crash_show_saved") is not None         # (no record: nothing to show)
        for k in range(ngroup):                               # every Settings page, as it opens and one step on
            do("settings", k)
            if p.call("ui_settings_group", -1) == k or p.rd(sym["groups"] + 36 * k + 12):
                pages += 1
            for turn, press in ((3, 0), (0, 1), (1, 0), (0, 1)):
                do("ui_input", turn, press, 0)
            do("ui_home_button")
        for _ in range(steps):
            k, ms = r.random(), r.choice((5, 20, 400))
            if k < 0.40:
                do("ui_input", r.choice((-30, -3, -2, -1, 1, 1, 2, 3, 30)), 0, 0, ms=ms)
            elif k < 0.62:
                do("ui_input", 0, 1, 0, ms=ms)
            elif k < 0.68:
                do("ui_input", 0, 0, 1, ms=ms)
            elif k < 0.71:
                do("ui_hold", ms=ms)
            elif k < 0.76:
                do(r.choice([b for b in ("ui_home_button", "ui_sys_button", "ui_save_button", "ui_preset_page_button") if b in sym]), ms=ms)
            elif k < 0.80:
                do("settings", r.randrange(ngroup), ms=ms)
            elif k < 0.83:
                do("cmd", "chain " + ",".join(r.sample(BLOCKS, r.randint(1, 12))), ms=ms)
            elif k < 0.86:
                do("cmd", f"{r.choice(('drive2', 'mod', 'delay', 'rev2', 'eq2', 'ampsim', 'comp', 'gate', 'wah'))}_type {r.randrange(6)}", ms=ms)
            elif k < 0.89:
                do("cmd", f"ma set {r.choice('gp')} {r.randrange(105)} {r.choice(('cc', 'note', 'pc'))} {r.randrange(128)} {r.randint(1, 16)}", ms=ms)
            elif k < 0.91:
                do("cmd", f"cc set {r.choice('gp')} {r.randrange(128)} {r.choice(('drive2_k0', 'delay_mix', 'volume', 'amp_on', 'comp_k3'))} 0 100 0 pin", ms=ms)
            elif k < 0.92 and "ui_custom_force_style" in sym:   # (the custom UI: any style, any colours)
                do("cmd", f"{r.choice(('ui_style', 'ui_style', 'scheme'))} {r.randrange(22)}", ms=ms)
            elif k < 0.95:
                do("cmd", r.choice(CMDS), ms=ms)
            else:
                do("midi", r.choice((0x90, 0xB0, 0xB0, 0xC0)), r.randrange(128), r.randrange(128), ms=ms)
            seen.add(p.state())
    except (SystemExit, Exception) as e:                      # (an exit: guide_screens' fault)
        print(f"FAIL  seed {seed}, step {len(trail)}: {type(e).__name__} {e}\n      after {trail[-8:]} on {p.state()!r}")
        return 1
    print(f"PASS  seed {seed}: {pages} of {ngroup} settings pages and {steps} random steps, {len(seen)} screens" + (f", {len(again)} emulator slips" if again else ""), flush=True)
    return 0


bad = sum(walk(s) for s in range(first, first + seeds))
print("ALL PASS" if not bad else f"{bad} FAILED")
sys.exit(bad != 0)
