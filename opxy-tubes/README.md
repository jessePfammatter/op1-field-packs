# tubes for the OP-XY

The OP-1 Field [tubes](../tubes/) pack's amp on the OP-XY's line input, as an
[Open-XY](https://github.com/etcetc000/open-xy) extension: a '65/'66 Deluxe Reverb's tone stack, amp, '66 cab,
spring, AB763 vibrato, bright cap and GZ34 sag. The same integer arithmetic as the OP-1, sample for sample
(`tools/equiv.cpp`).

Guitar → 3.5 mm line in → Aux 5 → tubes (before the dry mix and the FX sends) → the send effects.

## Knobs

Open-XY's Aux 5 Shift overlay holds 7 rows and 18 bits, and tubes has eight full-range knobs. So the knobs live on
tubes' own page in the **master filter chooser** (Shift + M2 on mix page 2, pick **tubes**). They are saved with the
project.

| encoder | 1 | 2 | 3 | 4 |
| --- | --- | --- | --- | --- |
| turn | Volume | Treble | Bass | Reverb |
| press, then turn | Speed | Depth | Bright | Sag |

The page passes the master through untouched; it only carries the knobs. While stock EQ or another master processor is
picked, the amp keeps the last values it got. Speed and Depth are the vibrato (depth 0 is off), Bright is the
volume-dependent bright cap, and Sag is the rectifier's droop.

On Aux 5, M1, hold **Shift**:

| encoder | 1 (dark gray) | 2 (mid gray) | 3 (light gray) | 4 (white) |
| --- | --- | --- | --- | --- |
| | stock: input channel (both / L / R) | amp on/off | input: flat / bright | |

- The OP-XY's own **drive** (mid gray, no Shift) is the input gain: about 5–6 for a guitar played direct.
- With a mono cable, set the input channel to **L**.
- **input bright** puts back the top a guitar loses plugged straight into the line input. Flat is exactly the
  OP-1's chain.
- Aux 5 Shift settings last until power-off; the page's knobs are saved with the project.

## Installing

Pick **tubes** under Extensions in the [Open-XY builder](https://open-xy.com), with whatever machines you like, and
install the build it makes. Or build it yourself (below).

Without a fix in Open-XY's live input code, the OP-XY can drop the amp to the dry guitar after the sequencer is
started and stopped, until the amp is switched off and on again. The fix has been offered to Open-XY; until it is in an
Open-XY release, apply `sdk-patches/live-input-republish.patch` to your SDK checkout for your own builds.

## Credits

The amp model and the cabinet response come from the captures of **Nathaniel of [Dahman Music](https://dahmanmusic.com)**
(MaestrodiMusica on TONE3000), shared with his permission, as in the OP-1 [tubes](../tubes/) pack. His capture files
are not in this repository. If you want to reuse the model or the cabinet response outside tubes, ask him first.

## Building

`extension/dcore_xy.h` and `extension/dweights.h` are written by `tools/make_portable.py` from the OP-1 pack's
source (Open-XY extensions hold no `#if` or assembly, so it keeps the C branches):

```
python3 tools/make_portable.py ../tubes extension
python3 tools/tubes_artwork.py
cd ../../open-xy
python3 sdk.py test  --extension <this folder>/extension
python3 sdk.py build --out <dir> --stock-os <OP-XY 1.2.1 os.ldr> --extension <this folder>/extension [--machine ...]
```

Copy `<dir>/candidate` to the unit in file-transfer mode (`sdk.py device push`) and write it from the bootloader.

`tools/equiv.cpp` compares the wrapper (input flat) with the OP-1's `dcore.h`:

```
clang++ -std=c++11 -O2 -I <open-xy>/sdk/include -DREF_CORE='"../tubes/dcore.h"' tools/equiv.cpp -o equiv
./equiv di.raw     # mono s16le
```
