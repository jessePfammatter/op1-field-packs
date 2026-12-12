# OP-1 Field packs

<p>
  <a href="https://ko-fi.com/notatwork">
    <picture>
      <source media="(prefers-color-scheme: dark)" srcset="pictures/coffee-dark.svg">
      <img src="pictures/coffee-light.svg" alt="Buy me a coffee on Ko-fi" width="264">
    </picture>
  </a>
</p>

Two packs for the [open-field](https://github.com/LaP0573/open-field) loader on the OP-1 Field, OS 1.7.3 (base 58):

| Pack | What it does |
| --- | --- |
| [tape sounds](tape-sounds/) | Tape utilities in one pack, each with its own switch: each tape keeps its own sounds and mixer; quantize a lifted drum part onto the grid (tape + split); and threshold recording, where sound on the input starts the take. |
| [tubes](tubes/) | A '65/'66 Deluxe Reverb amp, cab and spring for the AMP engine, with its own page of glowing tubes. Its model comes from MaestrodiMusica's captures, shared with his permission. |

And for the OP-XY, on [Open-XY](https://github.com/etcetc000/open-xy): [opxy-tubes](opxy-tubes/), the same tubes amp
on the line input, with the same model and its own glowing-tubes page. [opxy-deluxe](opxy-deluxe/) is its earlier
version, whose trained model stays out of the repository (see its README).

`tests/` holds the emulator scripts both packs were tested with ([op1emu](https://github.com/atticusmas/op1emu)).

## Building

Each pack is an open-field example. Link its folder into an open-field checkout and build it with open-field's own tool:

```
ln -s "$PWD/tape-sounds" ../open-field/examples/tapesounds
cd ../open-field
python3 tools/pack_build.py card   --recipe examples/tapesounds/recipe.json --out examples/tapesounds/tapesounds_card.s
python3 tools/pack_build.py build3 --recipe examples/tapesounds/recipe.json --profile profiles/op1f-1.7.3.json --out out/tapesounds.pack
```

`pack_build` refuses to overwrite an existing `out/*.pack`: remove the old one first. Tape sounds also needs
`tape-sounds/quantize/popup_art.h`, made from the unit's own pictures (see
[tape-sounds/quantize/README.md](tape-sounds/quantize/README.md)).

## Installing

Put the `.pack` file in `user/pk/` on the unit (the open-field install page, or the bootloader's drive mode), then
restart the unit.

## Not in this repository

Firmware, unit logs, tape recordings and anything drawn from Teenage Engineering's own files stay off it. `.gitignore`
keeps the quantize popup's rendered art and every built pack out.

`tape-sounds/save_mod.cpp` is save mod by Reverdy-Carrasco (MIT; its notice is at the top of the file), as adopted
by open-field's "tape recall".

## Disclaimer

These are unofficial, hobby packs. They are not made, endorsed or supported by Teenage Engineering, and OP-1 Field
and OP-XY are their trademarks. Loading custom code onto your unit is at your own risk: it may stop working until
reset, lose data or affect your warranty. Back up your tapes and projects first. Everything here is provided as is,
with no warranty of any kind (see LICENSE). Tips on Ko-fi are optional, and buy no support or features.

## License

MIT (see LICENSE). tape-sounds/save_mod.cpp keeps its own MIT notice (Reverdy-Carrasco).
