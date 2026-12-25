#!/usr/bin/env python3
"""Assign MIDI and the MIDI actions (build 179, apps/v7-ui/midiassign.h) in Unicorn, on the firmware's own screen, MIDI
input and storage (tools/guide_screens.py's pedal).

    python3 -I tests/emu_midi.py firmware/build/v7-ui.elf [DIR for the screens]"""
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
p = g.Pedal(sys.argv[1], nam)
mu, sym = p.mu, p.sym
KEYS = {bytes(mu.mem_read(p.rd(sym["keys"] + 20 * k), 16)).split(b"\0")[0].decode(): p.rd(sym["keys"] + 20 * k + 4)
        for k in range(p.size["keys"] // 20)}
fails, now = 0, 100000


def check(what, ok, info=""):
    global fails
    print(f"{'PASS' if ok else 'FAIL'}  {what}  {info if not ok else ''}", flush=True)
    fails += not ok


def val(k):
    return struct.unpack("<f", mu.mem_read(KEYS[k], 4))[0]


def reply(c):
    at = len(p.usb_out)
    p.cmd(c)
    return p.usb_out[at:].decode().strip()


def run(ms=20):
    """The main loop for so long: the time, the listening, the screen."""
    global now
    now += ms
    p.wr(sym["main_ms"], now)
    p.call("ml_poll")
    p.tick()


def midi(*pk, gap=5):
    for st, *d in pk:
        d += [0, 0]
        mu.mem_write(g.BUF + 0x800, bytes([st >> 4, st, d[0], d[1]]))
        p.call("midi_in", g.BUF + 0x800, now * 1000)
        run(gap)


def pot(cc, ch=0, a=10, b=100, step=10):
    midi(*[(0xB0 | ch, cc, v) for v in range(a, b + 1, step)])


def button(cc, ch=0):
    midi((0xB0 | ch, cc, 127), (0xB0 | ch, cc, 0))
    run(400)


def ui(turn=0, press=0, back=0):
    p.call("ui_input", turn, press, back)
    run()


def rows():
    """The open page's rows: (name, value) as shown."""
    r = p.call("ui_settings_rows") & 0xFFFFFFFF
    if not r:
        return []
    n = {sym["ml_rows"]: "ml", sym["mb_rows"]: "mb", sym["ma_rows"]: "ma"}.get(r)
    cnt = p.rd(sym["mb_page"] + (8 if n == "mb" else 44)) & 255 if n != "ma" else next(p.rd(a + 8) & 255 for a in range(sym["groups"], sym["groups"] + p.size["groups"], 36)
                                                                                    if p.rd(a + 4) == r)
    out = []
    for i in range(64):
        name = p.rd(r + 28 * i)
        if i >= cnt or not name or name < 0x1000:
            break
        nm = bytes(mu.mem_read(name, 32)).split(b"\0")[0].decode("latin1")
        fmt, fn = mu.mem_read(r + 28 * i + 20, 1)[0], p.rd(r + 28 * i + 24)
        v = ""
        if fn and fmt == 7:
            p.wr(sym["ui_label_p"], r + 28 * i)
            a = p.call_addr(fn, 0) & 0xFFFFFFFF
            v = bytes(mu.mem_read(a, 40)).split(b"\0")[0].decode("latin1") if a else ""
        out.append((nm, v))
    return out


def goto(name):
    """The knob to a row of the open page, pressed."""
    ui(turn=-60)
    for _ in range(60):
        s = p.rd(sym["ssel"])
        r = p.call("ui_settings_rows") & 0xFFFFFFFF
        a = p.rd(r + 28 * s)
        if bytes(mu.mem_read(a, 32)).split(b"\0")[0].decode("latin1") == name:
            ui(press=1)
            return
        ui(turn=1)
    raise SystemExit(f"no row {name!r} in {rows()}")


def shot(name):
    if len(sys.argv) > 2:
        os.makedirs(sys.argv[2], exist_ok=True)
        p.tick()
        open(os.path.join(sys.argv[2], name + ".png"), "wb").write(p.png())


def home():
    for _ in range(8):
        ui(back=1)


def names():
    return [r[0] for r in rows()]


run()
assert p.call("p_create", 40, 1) == 0
p.cmd("chain drive,delay,rev")
run()
p.cmd("preset_save 41 Midi")
run()
# ---- a block's page: Assign MIDI, its controls, one pressed, the controller moved
p.call("ui_select", 6)
p.call("ui_block_button", 6, 0)
run()
shot("01-block")
for _ in range(30):
    ui(turn=1)
    p.wr(sym["ui_label_p"], 0)
st = p.state()
ui(turn=-1)                                                # (the last is Remove; before it Assign MIDI)
shot("02-block-assign")
ui(press=1)
shot("03-controls")
lst = rows()
check("a block's page ends with Assign MIDI: its controls, On / Off first", lst[0] == ("On / Off", "") and "Mix" in names(), str(lst))
goto("Mix")
shot("04-listen")
check("a control pressed listens", rows()[1] == ("Move your controller", "Waiting"), str(rows()))
midi((0xB0, 11, 64), (0xB0, 11, 65), (0xB0, 11, 64))
run(500)
check("a pot barely touched isn't taken; what came is shown", rows()[1] == ("Move your controller", "CC 11 = 64"), str(rows()))
shot("05-live")
pot(20)
check("a pot moved is assigned to it, for all presets", "Controller" in names() and dict(rows())["Controller"] == "CC 20"
      and " g,20,delay_mix,0,100" in reply("cc list"), str(rows()) + reply("cc list"))
shot("06-assigned")
midi((0xB0, 20, 127)); hi = val("delay_mix"); midi((0xB0, 20, 0))
check("and moves it", hi == 1.0 and val("delay_mix") == 0.0, f"{hi} {val('delay_mix')}")
goto("Reverse")
run()
check("Reverse", " g,20,delay_mix,100,0" in reply("cc list"), reply("cc list"))
goto("Undo")
check("Undo: as before it was assigned; back on the list", " n=0/0" in reply("cc list") and names()[0] == "On / Off", reply("cc list") + str(rows()))
goto("Mix"); pot(20); goto("Works In"); ui(turn=1); ui(press=1); run()
r = reply("cc list")
check("Works In: this preset: into its map", " n=0/1" in r and " p,20,delay_mix,0,100" in r and p.call("p_edited"), r)
goto("Works In"); ui(turn=-1); ui(press=1); run()
check("and back to all of them", " g,20,delay_mix,0,100" in reply("cc list"), reply("cc list"))
goto("Add Another"); pot(21)
r = reply("cc list")
check("Add Another: a second one", " g,20,delay_mix" in r and " g,21,delay_mix" in r and dict(rows())["Controller"] == "CC 21 (2 of 2)", r + str(rows()))
goto("Change Controller"); pot(22)
r = reply("cc list")
check("Change Controller: instead of it", " g,20,delay_mix" in r and " g,21," not in r and " g,22,delay_mix" in r, r)
goto("Remove")
r = reply("cc list")
check("Remove", " g,22," not in r and " g,20," in r and "Controller" in names(), r)
ui(back=1)
check("HOME: the list, with its CC", dict(rows()).get("Mix") == "CC 20", str(rows()))
shot("07-controls-assigned")
# ---- the knob held on a control of the block's page (not on the Tiny Stomp): straight to its page
home(); p.call("ui_block_button", 6, 0); run()
shot("13-mark")
want, r0 = KEYS["delay_mix"], None
for _ in range(12):
    p.call("ui_selected", g.BUF + 0x900, g.BUF + 0x910)
    if p.rd(g.BUF + 0x900) == want:
        break
    ui(turn=1)
wants = p.call("ui_wants_hold")
p.call("ui_hold"); run()
check("the knob held on Mix: its page; HOME: the list, then the block", wants == 1 and dict(rows()).get("Controller") == "CC 20", str(rows()))
ui(back=1); l1 = names(); ui(back=1)
check("and back", l1[0] == "On / Off" and not rows() and p.call("ui_selected", g.BUF + 0x900, g.BUF + 0x910) == 1
      and p.rd(g.BUF + 0x900) == want, f"{l1} {p.state()}")
p.call("ui_hold"); run(); ui(back=1)
# ---- a taken CC
goto("Feedback"); pot(20)
check("a CC that moves another knob: it asks", names()[1:] == ["Already used for", "Replace It", "Use It for Both", "Try Another", "Cancel"]
      and rows()[1][1] == "Delay mix", str(rows()))
shot("08-busy")
goto("Use It for Both")
r = reply("cc list")
check("Use It for Both", " g,20,delay_mix" in r and " g,20,delay_fb" in r, r)
goto("Change Controller"); pot(64)
check("a CC nobody uses: taken without asking (build 181: none has a job of its own)", ("Controller", "CC 64") in rows(), str(rows()))
goto("Change Controller"); midi((0x90, 60, 100))
check("a note isn't for a knob", rows()[1][0] == "Move your controller", str(rows()))
goto("Cancel"); goto("Remove")
check("the last one removed: back on the list", names()[0] == "On / Off", str(rows()))
home()
# ---- a block's On / Off by a button
p.call("ui_block_button", 6, 0); run()
for _ in range(30):
    ui(turn=1)
ui(turn=-1); ui(press=1)
goto("On / Off")
button(90)
r = reply("ma list")
check("On / Off: a button (0 / 127): an action", " g,8,cc,90,1,0" in r and dict(rows()).get("Controller") == "CC 90", r + str(rows()))
shot("09-button")
on0 = val("delay"); midi((0xB0, 90, 127), (0xB0, 90, 0)); on1 = val("delay"); midi((0xB0, 90, 127), (0xB0, 90, 0)); on2 = val("delay")
check("each press switches the block", on1 != on0 and on2 == on0, f"{on0} {on1} {on2}")
goto("Button"); ui(turn=1); ui(press=1); run()
midi((0xB0, 90, 127)); on1 = val("delay"); midi((0xB0, 90, 0)); on2 = val("delay")
check("While held", (on1, on2) == (1.0, 0.0) and " g,8,cc,90,1,1" in reply("ma list"), f"{on1} {on2} " + reply("ma list"))
p.cmd("delay 1")
home()
# ---- the actions' page
p.cmd("ma clear g")
p.call("ui_settings_at", sym["ma_rows"], 0, -1)
run()
shot("10-actions")
nm = names()
check("Actions: scenes, presets, tools, the looper, the chain's blocks",
      nm[:3] == ["Scenes", "Scene 1", "Scene 2"] and "Tuner" in nm and "Delay on/off" in nm and "Mod on/off" not in nm, str(nm))
goto("Scene 3")
shot("11-action-listen")
midi((0x91, 40, 100), (0x81, 40, 0))
check("a note on another channel assigned to Scene 3", " g,15,note,40,2,0" in reply("ma list"), reply("ma list") + str(rows()))
shot("12-action-assigned")
midi((0x91, 40, 100), (0x81, 40, 0))
check("and it selects it", p.rd(sym["scene_cur"]) == 2, p.rd(sym["scene_cur"]))
ui(back=1); goto("Scene 1"); midi((0xC0, 5))
check("a program change that loads a preset: it asks", rows()[1] == ("Already used for", "Preset 6"), str(rows()))
goto("Use It Anyway"); midi((0xC0, 5))
check("Use It Anyway: the scene, not the preset", p.rd(sym["scene_cur"]) == 0 and p.rd(sym["preset_cur"]) == 40, f"{p.rd(sym['scene_cur'])} {p.rd(sym['preset_cur'])}")
ui(back=1); goto("Tuner"); button(68)
check("CC 68: no job of its own, taken without asking", " g,100,cc,68,1,0" in reply("ma list"), reply("ma list") + str(rows()))
midi((0xB0, 68, 127), (0xB0, 68, 0)); t1 = p.rd(sym["tun_on"]); midi((0xB0, 68, 127), (0xB0, 68, 0)); t2 = p.rd(sym["tun_on"])
check("the tuner: each press", (t1, t2) == (1, 0), f"{t1} {t2}")
run()
goto("Works In"); ui(turn=1); ui(press=1); run()
r = reply("ma list")
check("an action for this preset only", " p,100,cc,68,1,0" in r and " g,100," not in r, r)
home()
# ---- kept: in the settings and the preset
before = (reply("ma list"), reply("cc list ch pd pin"))
assert p.call("settings_save") == 0
p.cmd("preset_save 41 Midi"); run()
p.cmd("ma clear g"); p.cmd("cc clear g"); p.call("settings_load"); p.call("p_create", 10, 1); run()
gone = reply("ma list")
p.cmd("preset 41"); run()
after = (reply("ma list"), reply("cc list ch pd pin"))
check("saved: the actions and the knobs, the preset's with the preset", before == after and " p," not in gone, f"{before} {gone} {after}")
# ---- another effect in the block: its knob's CC pauses
p.cmd("ma clear p"); p.cmd("ma clear g"); p.cmd("cc clear g")
p.cmd("chain drive,drive2"); p.cmd("drive2_type 1"); p.call("x_poll"); run()
p.cmd("cc set g 30 drive2_k0 0 100 0 pin")
midi((0xB0, 30, 127)); a = val("drive2_k0")
p.cmd("drive2_type 2"); p.call("x_poll"); run(); b = val("drive2_k0")
midi((0xB0, 30, 127)); c = val("drive2_k0"); midi((0xB0, 30, 10)); d = val("drive2_k0")
r = reply("cc list ch pd pin")
p.cmd("drive2_type 1"); p.call("x_poll"); run(); midi((0xB0, 30, 0)); e = val("drive2_k0")
check("a copy's knob: paused with another effect, back with its own", a == 1.0 and c == b and d == b and e == 0.0 and r.endswith(",0"), f"{a} {b} {c} {d} {e} {r}")
# ---- the Manager's listening
reply("ma listen"); midi((0xB2, 45, 5)); s1 = reply("ma state"); pot(45, ch=2); s2 = reply("ma state")
check("the Manager listens: ma listen, ma state", s1 == "ma state on last=cc,45,3,5" and s2.startswith("ma state off last=cc,45,3,") and s2.endswith(" got=cc,45,3"), f"{s1} | {s2}")
check("ma actions", "13=Scene 1;" in reply("ma actions") and "100=Tuner;" in reply("ma actions"))
# ---- build 180: only the entry in use goes with "live"; a paused one can be put back with its effect's number
p.cmd("cc clear g"); p.cmd("drive2_type 1"); p.call("x_poll"); run(); p.cmd("cc set g 30 drive2_k0 0 100 0 pin")
p.cmd("drive2_type 2"); p.call("x_poll"); run(); p.cmd("cc set g 30 drive2_k0 0 50 0 pin")
p.cmd("cc del g 30 drive2_k0 live"); r = reply("cc list ch pd pin")
p.cmd("cc clear g"); p.cmd("cc set g 30 drive2_k0 10 90 3 2"); r2 = reply("cc list ch pd pin")
check("cc del live, cc set with an effect's number", r == "cc n=1/0 g,30,drive2_k0,0,100,0,2,0" and r2 == "cc n=1/0 g,30,drive2_k0,10,90,3,2,0", r + " | " + r2)
was = val("gate"); midi((0xB0, 80, 0)); off = val("gate"); midi((0xB0, 80, 127))
check("no CC has a job of its own (CC 80)", off == was == val("gate"))
p.cmd("ma set g 104 cc 70 1"); check("Home view is an action", "104=Home view;" in reply("ma actions") and " g,104,cc,70,1,0" in reply("ma list"))
p.cmd("ma clear g")
p.cmd("chain eq,drive"); p.call("ui_block_button", 4, 0); run()
for i in range(30):
    ui(turn=1)
ui(turn=-1); shot("14-eq"); ui(press=1); ln = names()
check("the EQ's page too", ln[0] == "On / Off" and len(ln) > 8, str(ln))
print("ALL PASS" if not fails else f"{fails} FAILED")
sys.exit(fails != 0)
