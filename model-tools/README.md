# model-tools: bring your own amp model

The deluxe amp (`opxy-deluxe/` here, and the OP-1 Field deluxe pack) runs a tiny neural network distilled from
[NAM](https://www.neuralampmodeler.com/) amp captures, plus a 192-tap cab impulse response, both in one file,
`dweights.h`. That file is not in this repository: it's made from TONE3000 downloads that aren't ours to share. These
scripts let you make your own from captures you download yourself.

The steps:

1. Play guitar material through your NAM captures, using NeuralAmpModelerCore's `render`.
2. Train a small network (a GRU with 10 units) to imitate them, with the Volume knob as its second input.
3. Write it and your cab IR out as `dweights.h`.

These are the same scripts that made the shipped model. Given the same captures and DI, `make_data.py` gives the same
training data bit for bit, and `export.py` gives the same `dweights.h` byte for byte.

## What to download from TONE3000

Get these by hand from each tone's page on [tone3000.com](https://www.tone3000.com):

- **An amp, as NAM captures** (`.nam`) of the amp alone: amp-only or "no cab" captures, not full-rig ones, because
  the cab comes from your IR. Either:
  - **several captures of one amp and channel at different Volume settings** (best). Some creators publish a set like
    this, with the Volume in each capture's name. Two is the minimum; the shipped model used five (Volume 3, 4, 6, 8,
    10), or
  - **one capture**. The other Volumes are then made by driving it harder or softer (`--db-per-step`, 3 dB a step).
    A real amp's Volume knob also changes its tone, so this is only an approximation.

  All the captures must share one sample rate (most are 48 kHz).
- **A cab impulse response** (`.wav`): one mic, or two to blend (the shipped model blends an SM57 at the cap's edge and
  an R121 on the cone). Any rate. Only the first 192 taps at 22,050 Hz (about 9 ms from the peak) are kept, so the
  room tail of a long IR is dropped.
- **Your own dry guitar (optional, recommended)**: a DI recording, a minute or two, any rate (16/24/32-bit or float
  WAV). Synthetic Tele phrases, tones and sweeps are always added; without a DI they're all the model learns from. The
  shipped model had a real DI as well.

**The Volume numbers.** The pack's Volume knob covers 3 to 10 with the network. Below 3 it only turns the input down.
Give each capture the Volume that matches the amp setting it was made at (Volume 3 = clean, 10 = cranked, on an amp
whose knob runs 1–10). The pack's input level is set for the shipped captures. A capture made with a hotter input will
break up earlier on the knob, and `thd.py` shows by how much (see below).

## What you need

- `git`, a C++20 compiler (`clang++`, or set `CXX`), and Python 3 with `venv`. Tested on macOS (Apple
  Silicon, Apple clang, Python 3.12).
- Under 10 minutes to set up, about a minute to render, and 40 minutes to train on a laptop CPU.

## Making `dweights.h`

From this folder:

```bash
python3 -m venv .venv
```

```bash
.venv/bin/pip install -r requirements.txt
```

```bash
./build_render.sh
```

`build_render.sh` clones [NeuralAmpModelerCore](https://github.com/sdatkinson/NeuralAmpModelerCore) (MIT) at the
commit the shipped model used and builds `./render`. Next, put your downloads in `downloads/` (git ignores that
folder) and make the training data, giving each capture its Volume:

```bash
.venv/bin/python make_data.py --amp 3=downloads/clean.nam --amp 6=downloads/edge.nam --amp 10=downloads/cranked.nam --di downloads/my-guitar.wav --out work/pairs.npz
```

With one capture, leave out the Volume (`--at 5` sets which Volume it stands for):

```bash
.venv/bin/python make_data.py --amp downloads/my-amp.nam --out work/pairs.npz
```

Train (10 units, 40 minutes). The best model so far is saved every 300 steps, so stopping early keeps it:

```bash
.venv/bin/python train.py work/pairs.npz 10 40 work/amp.pt
```

Check its distortion against the captures':

```bash
.venv/bin/python thd.py work/pairs.npz work/amp.pt
```

Write `dweights.h` with your cab (give `--ir` twice to blend two mics):

```bash
.venv/bin/python export.py work/amp.pt work/dweights.h --ir downloads/cab-sm57.wav --ir downloads/cab-r121.wav
```

## Using it

- **OP-XY** (`../opxy-deluxe`): copy `work/dweights.h` to `opxy-deluxe/extension/dweights.h` and build as that README
  says, starting with `python3 sdk.py test --extension <path>/opxy-deluxe/extension` in your Open-XY checkout.
- **OP-1 Field deluxe pack**: add `--asm work/damp.s` to `export.py`. The pack builds its amp from the Blackfin assembly
  in `damp.s`, and it needs both files.

## Is it any good?

- `train.py` prints the error on the held-out last 10% of the material at each Volume. The shipped model ended near
  0.045 (lower is better), and the clean Volumes come down first.
- `thd.py` compares each model's distortion of a 196 Hz tone with the captures', at two input levels and every Volume.
  A model that distorts far more than its captures at low Volume will sound fuzzy on clean settings. The shipped
  model's mean log error is 0.35.
- Runs differ, because each starts from a new random point. Rerunning the shipped recipe from a clean folder gave the
  same held-out error (0.045) but a looser fit: 5% THD at Volume 3, where the capture has 0.8%, and a mean log error
  of 0.64. Ten more minutes with `--from work/amp.pt --lr 2.5e-3` brought it to 0.58. If clean settings sound fuzzy,
  train another model and keep the one `thd.py` scores lowest.
- 10 hidden units is what the OP-1 has CPU for (8 is cheaper). The count must be even.

## Your downloads and TONE3000's terms

The captures and IRs stay their creators' property: TONE3000's terms say so, and its API terms add: "Each tone
carries a license chosen by its creator (e.g. T3K, CC BY, CC BY-NC)". Read the license on each tone's page before you
use it.

- TONE3000's [Terms of Service](https://www.tone3000.com/terms) (effective 2025-03-12) forbid redistributing tones
  from the site and selling content from it without written permission. They also forbid systematic, automated or
  bulk downloading. These scripts download nothing from TONE3000: you fetch each file yourself.
- The terms don't address training a model on downloaded tones. A `dweights.h` made here imitates the captures, and it
  holds your cab IR's first 192 taps, so treat it as one of your downloads: **for your own use, under TONE3000's terms
  and each creator's license.** Don't publish it, or a firmware or pack built with it, unless the licenses allow that.
- This repository's `.gitignore` keeps `downloads/`, `work/`, and every `.nam`, `.pt`, `.npz` and `dweights.h` out of
  git, so they can't be committed by accident.

The scripts here are MIT, like the rest of this repository. NeuralAmpModelerCore, fetched by `build_render.sh`, is MIT
too, by Steven Atkinson.
