# tubes (version 3)

<p>
  <a href="https://ko-fi.com/notatwork">
    <picture>
      <source media="(prefers-color-scheme: dark)" srcset="../pictures/coffee-dark.svg">
      <img src="../pictures/coffee-light.svg" alt="Buy me a coffee on Ko-fi" width="264">
    </picture>
  </a>
</p>

A '65/'66 Fender Deluxe Reverb for the OP-1 Field, as an effect in the unit's own lists. It's meant for the AMP
engine's T3: guitar into the line in, the AMP sound, then tubes.

![The tubes page](pictures/page.png)

## Knobs

| Knob | What it does |
| --- | --- |
| volume (blue) | The amp's Volume, 0 to 10. From 3 (clean) to 10 (cranked) it sets how hard the amp is driven, not how loud; under 3 it gets cleaner and quieter. Starts at 4. |
| treble | 0 to 10, 5 is flat. |
| bass | 0 to 10, 5 is flat. |
| reverb (red) | The spring, 0 to 10. Starts at 3. |

Hold **shift** and turn the knobs for four more, kept with the sound: **speed** and **intensity** (the amp's tremolo,
Fender's "Vibrato"), **bright** (right on, left off) and **sag** (the rectifier's droop).

The page shows the amp's nine tubes glowing with the drive, the circuit under them, and the speaker moving with the
sound. Switched off, it dims under the FX OFF pop-up.

Like a real amp, it warms up: picked, switched on, or started fresh (a sound loaded, a slot switched, the unit
started), it is silent for about three seconds while the heaters glow, then the sound comes in as the tubes start to
work. To play at once instead, switch off **TUBE WARM UP** in the unit's settings (shift + COM, then T1), under
PACKS, TUBES.

tubes stands in for the unit's `spring` effect: a sound saved with tubes keeps spring's name and knobs, switched off,
so on a unit without the pack it plays dry. Mono. Needs the open-field base.

## How it sounds like a Deluxe

- **The amp** is a small recurrent network trained on guitar played through
  [MaestrodiMusica's 1966 Deluxe Reverb captures](https://www.tone3000.com/maestrodimusica) on TONE3000 (Normal
  channel, Volume 3, 4, 6, 8 and 10), turned into integer arithmetic that runs on the OP-1 (`dcore.h`, `dweights.h`,
  `damp.s`).
- **The speaker** is a 192-tap excerpt of his '66 Deluxe Reverb cabinet impulse response (Jensen C12N).
- Treble and bass are simple shelves, and the spring is its own.

## Versions

- **3**: a faint pulse in silence with the tremolo up is gone (the spring reverb's return settled on a tiny offset,
  which the tremolo turned into a tick); the TUBE WARM UP switch under PACKS, TUBES.
- **2**: the warm-up, with the page's glow and the sound on one count.
- **1**: the first release.

## Credits

The amp model and the cabinet response come from the captures of **Nathaniel of [Dahman Music](https://dahmanmusic.com)**
(MaestrodiMusica on TONE3000). He gave permission on December 9, 2026 to share tubes, free, on GitHub and the
open-field install page. His capture files are not in this repository. If you want to reuse the model or the cabinet
response outside this pack, ask him first.

The page's labels and digits are drawn with [Inter](https://rsms.me/inter/) (SIL Open Font License, `fonts/OFL.txt`).

## Installing

Get it from the open-field install page, or put `tubes.pack` in `user/pk/` on the unit (the install page or the
bootloader's drive mode) and restart.

## Building

The recipe expects the folder at `examples/deluxe` in an open-field checkout:

```
ln -s "$PWD/tubes" ../open-field/examples/deluxe
cd ../open-field
python3 tools/pack_build.py build3 --recipe examples/deluxe/recipe.json --profile profiles/op1f-1.7.3.json --out out/tubes.pack
```

The page's pictures are made by `tubes_gen.py tart_masks.h` and the fx train pedal by `tubes_wagon_gen.py
tubes_wagon.h`, the install page's thumbnail by `thumb_gen.py tubes_gen.py out.png 4` then
`thumb_light.py out.png pictures/thumb.png` (Python 3 with Pillow and NumPy). `dcore_test.cpp` runs the sound on a Mac, and `render.py` runs a WAV
through it. To train a model from your own TONE3000 downloads, see [model-tools](../model-tools/).

## Disclaimer

This is an unofficial, hobby pack. It is not made, endorsed or supported by Teenage Engineering or Fender, and OP-1
Field and Deluxe Reverb are their trademarks. Loading custom code onto your unit is at your own risk: it may stop
working until reset, lose data or affect your warranty. Back up your tapes and projects first. It is provided as is,
with no warranty of any kind (see the repository's LICENSE). Tips on Ko-fi are optional, and buy no support or
features.
