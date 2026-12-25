# MIDI, Bluetooth and USB audio

Connected to a computer over USB, the pedal is a MIDI device and a 2-in, 2-out audio interface. Over Bluetooth it is
a MIDI device and plays audio from a phone.

Over USB the computer lists it as **Open Stomp custom firmware**, with three parts: the audio interface, the MIDI port
**Open Stomp MIDI**, and a serial port (**Open Stomp status**) that Open Stomp Manager talks to. All three are
standard USB classes: there is no driver to install. (On Linux the Manager needs USB access to the serial port: see
[USB access on Linux](install.md#usb-access-on-linux).)

## MIDI

The pedal is a MIDI device over USB (the port is **Open Stomp MIDI**; no driver needed) and over Bluetooth. Both
work the same way.

**Settings > MIDI:**

- **Receive On**: **All channels** (default) or **Channel 1** to **Channel 16**.
- **Send On**: **Receive channel** (default: the channel it receives on, channel 1 when it receives on all) or a
  channel of its own, **Channel 1** to **Channel 16**.
- **Incoming**, **Outgoing** and **MIDI Monitor**: pages for what the pedal responds to, what it sends, and the
  messages as they come (below).
- **Actions**: scenes, presets, the tuner, the looper and blocks on your controller's buttons
  ([Buttons for actions](#buttons-for-actions)).
- **Add by Number**: a CC for a control, typed in ([Your own CC map](#your-own-cc-map)).
- **PC Offset**: **PC 0 = Preset 1** (default) or **PC 1 = Preset 1**, for controllers that count program changes
  from 1. It goes for the program changes the pedal sends too.
- **Clock Sets the Tempo** (off by default): MIDI clock sets the tap tempo; each Delay on Sync: Tempo follows it
  by its Tap note. The pedal averages the last four beats; Start, Stop or a gap of a
  quarter of a second start the count over. The clock is ignored while this is off.
- **Send Clock** (off by default): the pedal sends MIDI clock at the tap tempo.
- **Delays at a Load**: **Take the tempo** (default): a Delay on Sync: Tempo takes the tempo as soon as its preset or
  scene loads. **Keep saved time**: it plays the saved time until the next tap or clock change, as before.
- **USB MIDI** and **Bluetooth MIDI** (on by default): off, nothing goes in or out on that port.
- **MIDI Thru** (off by default): messages that come in on one port go out of the other, for example from a
  Bluetooth controller to a computer on USB.

**What the pedal understands** (the fixed jobs; **MIDI > Incoming** lists them too):

| Message | Does |
|---|---|
| Program change 0 to 99 | Loads preset 1 to 100 (an empty slot: nothing). With **PC Offset: PC 1 = Preset 1**: program change 1 to 100. |
| CC 60 / 61 (value 64 or more) | Looper left (rec / play / dub) / right (stop / play). |
| CC 62 / 63 (value 64 or more) | Looper undo / redo (62), clear (63). |
| CC 64 (value 64 or more) | Tap tempo. |
| CC 68 | Tuner: 64 or more on, below 64 off. |
| CC 69, value 0 to 3 | Scene 1 to 4. Sent right after a program change, it waits for the preset. |
| CC 70 (value 64 or more) | HOME: on Home, switches between the Performance Home and the chain view; elsewhere, goes back to Home. |
| CC 71 / 72 (value 64 or more) | Previous / next saved preset. |
| CC 80 to 87 | Gate, OD/FX, Amp, Cab, EQ, Mod, Delay, Reverb (the first of each kind): 64 or more on, below 64 off. A copy (a second OD/FX, Amp or Cab) and the Wah have no fixed CC: map one. |
| Clock, Start, Stop | Tempo, with **Clock Sets the Tempo** on. |

**What the pedal sends**, on the **Send On** channel. **MIDI > Outgoing** has a switch for each:

| Row | Sends | Default |
|---|---|---|
| **Preset Change** | A program change when a preset loads. | On |
| **Scene Change** | CC 69 (0 to 3) when a scene changes. | On |
| **Block On/Off** | CC 80 to 87 when a block goes on (127) or off (0). | On |
| **Tuner On/Off** | CC 68 when the tuner opens or closes. | On |
| **Tap Tempo** | CC 64 when you tap the tempo. | Off |
| **MIDI Clock** | MIDI clock at the tap tempo (the same switch as **Send Clock**). | Off |
| **Mapped Parameters** | The CC of a mapped control ([below](#your-own-cc-map)) when it changes on the pedal. | On |

The **Outgoing** row shows how many are on (**5 of 7 on**). The pedal does not echo back what MIDI itself changed.
(Over USB, `midi_out 0` still switches everything off but the clock, as the old **Send the pedal's changes** switch
did.)

**MIDI Monitor** shows the last 32 messages in and out, newest first, with the port (USB or Bluetooth) and the
channel: a quick way to see whether a controller's messages arrive, and on which channel. Press the knob to pause;
SAVE clears it. It is also **Developer > MIDI and USB Monitor**.

### Assign a knob

1. Open the block's page and press **Assign MIDI**, near its end. It lists the block's controls, each with the
   controller it has.
2. Press one. It says **Move your controller** and shows each message as it comes.
3. Turn the knob you want on your controller. Done: **CC 20 > Mix**.

On the Lite and the full Dual Stomp there is a shorter way: hold the knob on a control of the block's page, then move the
controller. (On the Tiny Stomp a hold goes back.)

A knob barely touched isn't taken: turn it a good way. If the CC does something already, the pedal says what, and you
choose **Replace It**, **Use It for Both** or **Try Another** (for a fixed job, **Use It Anyway**: the job stops while
the CC is assigned). If nothing has come after a few seconds, check the cable and **MIDI > Ports**.

The page then shows the assignment:

- **Works In**: **All presets**, or **This preset** (up to 16; save the preset to keep them).
- **Reverse**, **From** and **To**: the way it turns, and the part of the control's range it covers.
- **Change Controller**, **Add Another**, **Remove** and **Undo**.

A control with a CC has a dot by its name on the block's page. A control of an effect module, or of a second block of a
kind, belongs to the effect you assigned it with: with another effect in that block the CC rests (**paused: another
effect is loaded**, a grey dot) instead of moving some other knob, and works again when the effect is back. To use it
with both, assign it there too.

### Buttons for actions

**Settings > MIDI > Actions** lists what a button can do: **Scene 1** to **4**, previous / next scene, previous / next
preset, **Tuner**, **Tap tempo**, **Footswitch mode**, the looper, and the blocks of the chain on / off (also **On / Off** in a
block's Assign MIDI). Press one, then press the button on your controller: a CC, a note or a program change. A message
that does something already is asked about first, as above.

- **Works In**: **All presets**, or **This preset** (up to 8), where it replaces what that button does elsewhere.
- **Button**: **Each press** (default). For a block, **While held** has it on only while the button is down. For the
  others, **Latching** is for a switch that sends on at one press and off at the next, so that every press counts.

The fixed messages in the table above keep working next to these.

### Your own CC map

A mapping makes a CC drive a control: a block's knob or on/off, the global EQ, the drums (on/off, pattern, tempo,
level, tempo follows tap), the loop level, Looper mode, the preset's volume, the Mixer's **Guitar**, or **volume** (a level after the chain, times the master knob). Not available:
the chain order, the amp model and the IR. One CC can drive several controls. A CC you map no longer does its fixed
job from the table above (**MIDI > Incoming** shows that job dimmed, with **overridden**); CCs you don't map keep
theirs.

There are two maps:

- **Global** (up to 32 entries): saved with the pedal's settings.
- **This preset** (up to 16): saved in the preset when you SAVE it. While that preset is loaded and **Follow Global**
  is off on its Preset page, its entries for a CC replace the global ones for that CC. Assigning in **This preset**
  turns Follow Global off for you.

**Without a controller,** and for the controls that aren't on a block's page: **Add by Number** maps a free CC (from 20
up) to the volume and opens its editor, where you set the CC and the control yourself.

**The mappings.** **MIDI > Incoming** lists every mapping under **Mapped**, by its CC and control (for example
**CC 20**, **Delay mix, Global**). Press one to open its editor:

- **CC Number**: the CC it listens for.
- **Channel**: **Receive channel** (default: the one MIDI listens on) or **Channel 1** to **Channel 16**, for this
  mapping alone. A mapping with its own channel shows it in its row (**CC 20, Ch 3**).
- **Parameter**: the control it drives, from a list of every control a CC can drive.
- **Min** and **Max**: the control's value at CC 0 and at CC 127, in percent of its range (default 0 % and 100 %).
  Set **Min** above **Max** to reverse it.
- **Map**: **Global** or **This preset**, to move it to the other map.
- **Remove**: deletes it.

Switches turn on from value 64. Lists step through their entries. Frequencies, rates and times follow a log scale.
A preset's entries are saved when you SAVE the preset; until then the preset shows as edited. A preset entry with no
control (set from Open Stomp Manager) silences the global entries for that CC while the preset is loaded. Expression
pedals, and pedals or footswitches that send MIDI, are set up on the Expression Pedal card, not here
([Expression pedals](controls.md#expression-pedals)). A CC, note or program change that a pedal there uses goes to
that pedal only, not to the map or the fixed jobs.

## Bluetooth

The pedal has Bluetooth for MIDI and for audio from a phone. It appears as **Open Stomp**.

**Settings > USB and Bluetooth** (the **Bluetooth** section):

- **Bluetooth** (on by default): off powers the Bluetooth module down.
- **Bluetooth Audio** (on by default): plays audio streamed to the pedal (for example from a phone) through the
  outputs, mixed with your sound.

Bluetooth MIDI works like USB MIDI, in and out. The status bar shows a Bluetooth logo while a device is connected over
Bluetooth (a MIDI device or Open Stomp Manager). Open Stomp Manager can also edit the pedal over Bluetooth.

Bluetooth audio follows **Playback Level** and **Playback Follows Knob** (USB and Bluetooth). The pedal only receives Bluetooth
audio; it cannot send its sound to a phone. Bluetooth audio is not in USB recording or the looper. With **Bluetooth**
off, Bluetooth MIDI, Bluetooth audio and the Manager over Bluetooth are all off.

## USB audio interface

Connected to a computer, the pedal is a USB audio interface: 2 inputs and 2 outputs, 24-bit, 48 kHz only. What the
computer plays comes out of the pedal's outputs, mixed with your sound, after the chain (it doesn't go through the
effects).

**Settings > USB and Bluetooth** (the **USB Audio** and **USB** sections):

| Row | Options |
|---|---|
| **Record** | **Processed** (default: your sound; left and right with **Settings > Sound > Output: Stereo**, else the same on both channels), **Dry (DI)** (your dry input), **Both (L/R)** (processed left, its two sides added together, dry right, for re-amping later) |
| **Record Level** | -12 to +12 dB |
| **Playback Level** | 0 to 100 %: the computer's audio in the pedal's outputs |
| **Playback Follows Knob** | On: the master knob also sets the playback volume |
| **Screen Sharing** | Off (default). On: the Open Stomp Manager's **Screen** page shows the pedal's screen live, with its controls and screenshots |

The recording is taken before the master volume and the global EQ, so the master knob only sets what you hear. The
drums are not in the recording; neither is the looper when its **Position** is **After the effects**.

To monitor only through the computer, turn off **Settings > Sound > Pedal Sound to Outputs**.
