# tape sounds (version 9.2)

The tape utilities I want on my OP-1 Field, in one pack. All parts are on from the start.

## Settings

Shift + COM, then T1, then **PACKS**: press the ochre knob on **TAPE SOUNDS** to open the pack's own settings page.
It looks like the unit's settings screen, with the settings in groups:

- **Blue knob**: pick a group on the left (PER TAPE, QUANTIZE, THRESHOLD).
- **Ochre knob**: pick a setting on the right.
- **Red knob**: change it. A switch or a list moves one step every four clicks; STRENGTH moves one per click.
- **T1 (BACK)**: back to the PACKS list. A mode key leaves settings as usual.

| Group | Setting | Choices (default in bold) | What it does |
| --- | --- | --- | --- |
| PER TAPE | SOUNDS | **on** / off | Each tape keeps its own eight synth and eight drum sounds |
| PER TAPE | MIXER | **on** / off | Each tape keeps its own mixer |
| QUANTIZE | QUANTIZE | **on** / off | Tape + split moves the hits of a lifted drum part onto the grid |
| QUANTIZE | STRENGTH | 0–100 (**100**) | How far quantize moves each hit toward its grid line |
| QUANTIZE | GRID | 1/8, **1/16**, 1/32, 1/8T, 1/16T | Quantize's grid |
| THRESHOLD | THRESHOLD REC | **on** / off | Sound on the input starts the tape's take |
| THRESHOLD | LEVEL | **TE**, -60, -54, -48, -42, -36, -30, -24 | The level: TE's own THRESHOLD knob, or a fixed dBFS |

The values are kept in `user/pf/.options` under their old names (SOUNDS PER TAPE, MIXER PER TAPE, QUANTIZE, STRENGTH,
GRID, THRESHOLD REC, THRESHOLD), so 9.2 keeps whatever was set in 9 or 9.1. The page is `settings.cpp`; its picture
is made by `settings_svg.py` (all our own shapes; the SVG's frame is read on the unit from its own `tempo.svg`).

## Sounds per tape

When the unit switches tapes, the slots' sounds (and their sampler recordings) are saved as the old tape's set and
the new tape's set is loaded. A tape seen for the first time takes the sounds already on the slots. Slots whose sound
is the same on both tapes are left alone. Loads are paced one slot at a time and wait while notes are being played. A
swap cut short by a power cut is finished at the next start.

## Mixer per tape

The master EQ, effect, compressor, M1, M2 and tape speed, from save mod (`save_mod.cpp`). A tape without a saved mixer
gets the factory mixer.

## Quantize

1. On the tape, lift a part of one track (lift).
2. Hold the tape key and press split. A popup shows **QUANTIZING n%**, then **QUANTIZED n HITS**.
3. Drop it back (drop), where it was or on another track.

Undo the lift to get the original back. To keep both, lift, drop it straight back, quantize (the clipboard still
holds the copy), then drop the quantized one on another track. The grid is the song tempo's, placed from where the
lift began on the tape. With QUANTIZE off, tape + split is the unit's own again. How it works, and how to make its
popup art, is in [quantize/README.md](quantize/README.md).

## Threshold recording

On its own the OP-1 Field starts a take on the first key you play while REC is held. This part makes sound on the
input start it too: a drum machine, a guitar, anything on line in or the mic.

1. Stop the tape, pick a track, and put the input in use: turn it on with the input (mic) key, or play a synth sound
   on the AMP engine (or the vocoder), which takes the input itself.
2. Hold **REC**, or arm the tape with **shift + REC** and let go.
3. The tape screen shows **WAITING: INPUT** and the level (for example `TE -34`) in red at the top right.
4. Play. The first sound over the level starts the take: the pack presses PLAY for you, once per wait.

On an armed tape a key also starts the take, as it does with REC held, and the take starts at once (no count-in). If
shift is still held when the sound comes in, the pack waits for you to let go of shift, because the unit reads
shift + PLAY differently. Let go of REC (or press STOP on an armed tape) before any sound and nothing happens.

With the input not in use (input key off, and a synth engine that takes no input), the pack doesn't listen: REC held
and armed work exactly as the unit's own, and nothing shows on the screen.

The level is TE's own THRESHOLD knob on the input screen unless THRESHOLD picks a fixed level.

**The first few tens of milliseconds are not on the tape.** On the unit the take began 24 to 33 audio blocks (35 to
48 ms) after the sound crossed the level, in the first three takes of 12/11: 6 to 14 ms for the pack to see the
sound and press PLAY, then 20 to 42 ms for the unit to start recording. A slow swell loses nothing you'd hear; a sharp
first hit loses its front. If that matters, start your source a beat before the part you want.

How it works: a listening sound stage reads the input's audio every block and keeps the loudest sample; the frame
function compares it with the level and posts a PLAY press through the firmware's own key entry. The pack changes no
place in the firmware. The idea and the firmware's addresses come from hasis's recstart pack (MIT); none of its code
is here. Don't run recstart beside this pack: both would press PLAY.

## On the unit

The pack keeps its state in `user/pf/tapesounds/`; `trace.txt` there holds the last steps of every swap. The source
files' headers tell what each version changed and why (`tapesounds.cpp`, `threshold.cpp`, `quantize/quantize.cpp`).

Version 9 replaces the separate quantize pack: remove `quantize.pack` from `user/pk` when you install it. STRENGTH and
GRID start at their defaults again, because the settings now belong to tape sounds.

Don't run it beside open-field's "tape recall" pack: they do the same job for the mixer.

## Tests

In op1emu, from `../tests/`:

- `run_tests_v9.py`: the sounds and mixer cases (24) carried over from version 8.
- `threshold_tests.py`: threshold recording (REC held, armed, armed + a key, a sound under the level, switched off,
  switched off with an armed key, a fixed level, shift held, the input key off, the AMP engine) with a tone on the
  line input, and the tape's track read back afterwards; plus QUANTIZE off.
- The settings page, in op1emu by script (`input/ts-settings-open.txt`, `ts-settings-page.txt`,
  `ts-settings-reopen.txt`): opened from PACKS, every group and row, a value of each kind changed and found in
  `.options`, BACK, opened again, and a mode key while it shows.
- `verify_quantize.py`, after a run of `input/quantize-2.txt`: the quantized clipboard against the Mac harness, and
  the tape after the drop.
