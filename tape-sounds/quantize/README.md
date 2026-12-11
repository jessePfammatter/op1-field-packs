# quantize (part of tape sounds 9)

Moves the hits of a lifted drum part onto the song's grid, on the unit. Until version 2 it was a pack of its
own; since tape sounds 9 it is a part of that pack, switched by its QUANTIZE setting.

1. On the tape, lift a part of one track (lift).
2. Hold the tape key and press split. A popup shows **QUANTIZING n%**, then **QUANTIZED n HITS**.
3. Drop it back (drop), where it was or on another track.

Undo the lift to get the original back. To keep both, lift, drop it straight back, quantize (the clipboard still
holds the copy), then drop the quantized one on another track.

Settings under PACKS › TAPE SOUNDS: **STRENGTH** 0–100 % (default 100: all the way to the grid) and **GRID** 1/8, 1/16,
1/32, 1/8T, 1/16T (default 1/16). The grid is the song tempo's, placed from where the lift began on the tape.

## How it works

- `qcore.h` is the whole job in integers (the pack links no runtime: no division, 64-bit multiply or float): read the
  clipboard, find the hits (a 6 dB jump in level, then the attack's foot in a 1 ms envelope), place the grid, move
  each hit toward its nearest line by the strength, and write the clip back as slices with 4 ms crossfades. A hit
  whose line lies outside the clip (before its start or in its last 45 ms) stays where it is.
- `quantize.cpp` is the part: the keys, the clipboard partition, the work spread over frames (12 ms a frame by the
  cycle counter), the log lines and the popup.
- The popup is drawn as the OP-1's own: Teenage Engineering's delete-popup box with the undo popup's tape icon, and
  their font. `popup_art.py` renders those from the unit's own pictures (`content/display/delete_popup.svg`,
  `undo_popup.svg`, `op_font_34.svg` and `content/kerntable.json`) into `popup_art.h`, which is not in this
  repository:

  ```
  python3 popup_art.py UNIT/content/display UNIT/content/kerntable.json popup_art.h
  ```

  It needs `cairosvg` (with Homebrew's cairo: `DYLD_FALLBACK_LIBRARY_PATH=/opt/homebrew/lib`) and `numpy`. With
  `--check SHOT.raw` it compares its drawing of the undo popup with an emulator shot of the real one.

## Checking on a Mac

- `mac/quantize.py` is the floating-point prototype the sound was approved from; `mac/detect_b.py` the float version
  of the pack's hit finder.
- `qcore_test.cpp` runs `qcore.h` on a WAV (`c++ -O2 -std=c++17 -o qcore_test qcore_test.cpp`); `compare.py` checks it
  against the prototype: the hits, the moves and the sound.
- `../../tests/verify_quantize.py` checks an emulator run: the clipboard after the pack against `qcore_test`, and the
  tape after the drop.
