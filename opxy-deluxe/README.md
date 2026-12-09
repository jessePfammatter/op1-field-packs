# deluxe for the OP-XY

<p>
  <a href="https://ko-fi.com/notatwork">
    <picture>
      <source media="(prefers-color-scheme: dark)" srcset="../pictures/coffee-dark.svg">
      <img src="../pictures/coffee-light.svg" alt="Buy me a coffee on Ko-fi" width="264">
    </picture>
  </a>
</p>

A '66 Deluxe Reverb amp, cab and spring on the OP-XY's line input, as an [Open-XY](https://github.com/etcetc000/open-xy)
live input processor. It is the OP-1 Field deluxe pack's sound, ported unchanged: the same integer arithmetic, sample
for sample, checked by `tools/equiv.cpp`.

Guitar → 3.5 mm line in → Aux 5 → deluxe (before the dry mix and the FX sends) → the send effects.

## Knobs

On Aux 5, page M1, hold **Shift**:

| | dark gray | mid gray | light gray | white |
| --- | --- | --- | --- | --- |
| **page one** | stock: input channel (both / L / R) | amp on/off | Volume 0–10 | Reverb 0–10 |
| **page two** (Shift + M1) | Treble 0–10 | Bass 0–10 | bright on/off | |

- The OP-XY's own **drive** (mid gray, no Shift) is the input gain: about 5–6 for a guitar played direct.
- With a mono cable, set the input channel to **L**: on "both" the silent right side halves the level into the amp, and
  **R** is silence.
- **bright** puts back the top a guitar loses plugged straight into the line input (+2 dB at 500 Hz, +3.5 at 1 kHz,
  +5.7 at 3–4 kHz). Off is exactly the OP-1's chain.
- Amp off passes the guitar dry, with a one-block crossfade.
- Stock hands the processor its input with nine bits of headroom; the wrapper scales up nine bits going in and down
  nine coming out.

## Building

`extension/dcore_xy.h` is written by `tools/make_portable.py` from the OP-1 pack's `dcore.h` (Open-XY extensions may
not hold `#if` or assembly, so it keeps the C branches). The model and cab response, `extension/dweights.h`, are
**not in this repository**: they are trained on and taken from TONE3000 captures licensed for personal use. Without
that file the extension does not build.

```
python3 tools/make_portable.py <deluxe pack source> extension
cd ../open-xy
python3 sdk.py test  --extension ../opxy-deluxe/extension
python3 sdk.py build --out <dir> --stock-os <OP-XY 1.2.1 os.ldr> --extension ../opxy-deluxe/extension [--machine ...]
```

Then copy `<dir>/candidate` to the unit in file-transfer mode (`sdk.py device push`) and write it from the bootloader.

`tools/equiv.cpp` compares the wrapper (bright off) with the OP-1's `dcore.h` on a mono s16le file:

```
clang++ -std=c++11 -O2 -I ../open-xy/sdk/include -DREF_CORE='"<deluxe pack source>/dcore.h"' tools/equiv.cpp -o equiv
./equiv di.raw
```

## Disclaimer

This is an unofficial, hobby pack. It is not made, endorsed or supported by Teenage Engineering, and OP-XY is their
trademark. Installing it means writing a custom OS build to your unit with Open-XY, at your own risk: the unit may
stop working until restored, lose data or lose warranty cover. Back up your projects and samples first. It is
provided as is, with no warranty of any kind (see the repository's LICENSE). Tips on Ko-fi are optional, and buy no
support or features.
