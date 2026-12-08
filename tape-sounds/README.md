# tape sounds (version 8)

The OP-1 Field's synth and drum slots are the same for every tape. With this pack each tape keeps its own:

- **Sounds.** When the unit switches tapes, the slots' sounds (and their sampler recordings) are saved as the old
  tape's set and the new tape's set is loaded. A tape seen for the first time takes the sounds already on the slots.
  Slots whose sound is the same on both tapes are left alone. Loads are paced one slot at a time and wait while
  notes are being played. A swap cut short by a power cut is finished at the next start.
- **Mixer** (master EQ, effect, compressor, M1, M2 and tape speed), from save mod (`save_mod.cpp`). A tape without a
  saved mixer gets the factory mixer.

Two options under PACKS › TAPE SOUNDS turn each part on or off: SOUNDS PER TAPE and MIXER PER TAPE (both on).

The pack keeps its state in `user/pf/tapesounds/` on the unit; `trace.txt` there holds the last steps of every swap.
`tapesounds.cpp`'s header tells what each version changed and why.

Don't run it beside open-field's "tape recall" pack: they do the same job.

Tests: `../tests/run_tests_v7.py` with the `t-*.txt` inputs (22 emulator cases).
