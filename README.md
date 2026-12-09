# OP-1 Field packs

Two packs for the [open-field](https://github.com/LaP0573/open-field) loader on the OP-1 Field, OS 1.7.3 (base 58):

| Pack | What it does |
| --- | --- |
| [tape sounds](tape-sounds/) | Each tape keeps its own eight synth and eight drum sounds, and (optionally) its own mixer. |
| [quantize](quantize/) | Lift a drum part off the tape, hold tape + split, and its hits are moved onto the song's grid. |

And one for the OP-XY: [opxy-deluxe](opxy-deluxe/), an amp, cab and spring on the line input, for
[Open-XY](https://github.com/etcetc000/open-xy). Its trained model stays out of the repository (see its README).

`tests/` holds the emulator scripts both packs were tested with ([op1emu](https://github.com/atticusmas/op1emu)).

## Building

Each pack is an open-field example. Link its folder into an open-field checkout and build it with open-field's own tool:

```
ln -s "$PWD/quantize" ../open-field/examples/quantize
cd ../open-field
python3 tools/pack_build.py card   --recipe examples/quantize/recipe.json --out examples/quantize/quantize_card.s
python3 tools/pack_build.py build3 --recipe examples/quantize/recipe.json --profile profiles/op1f-1.7.3.json --out out/quantize.pack
```

`pack_build` refuses to overwrite an existing `out/*.pack`: remove the old one first. The quantize pack also needs
`quantize/popup_art.h`, made from the unit's own pictures (see [quantize/README.md](quantize/README.md)).

## Installing

Put the `.pack` file in `user/pk/` on the unit (the open-field install page, or the bootloader's drive mode), then
restart the unit.

## Not in this repository

Firmware, unit logs, tape recordings and anything drawn from Teenage Engineering's own files stay off it. `.gitignore`
keeps the quantize popup's rendered art and every built pack out.

`tape-sounds/save_mod.cpp` is save mod by Reverdy-Carrasco (MIT; its notice is at the top of the file), as adopted
by open-field's "tape recall".

## License

MIT (see LICENSE). tape-sounds/save_mod.cpp keeps its own MIT notice (Reverdy-Carrasco).
