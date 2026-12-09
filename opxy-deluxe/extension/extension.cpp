// deluxe: the OP-1 Field deluxe pack's amp for the OP-XY's line input, as an Open-XY live input processor.
//
// Guitar -> 3.5 mm line in -> Aux 5 -> this (before the dry mix and the FX sends) -> your send effects.
// The sound is dcore_xy.h, written by tools/make_portable.py from the OP-1 pack's dcore.h and dweights.h: the tone
// shelves at 44,100, then at 22,050 the amp (a GRU trained on a '66 Deluxe Reverb, its Volume an input), the '66 cab
// (192 taps) and a spring, then back up to 44,100. Mono, as on the OP-1: the mean of the two sides, copied back to both.
//
// Stock hands the processor its input with nine bits of headroom (docs/abi-1.2.1.md, Live input): far below full-scale
// Q31. dcore wants full scale, so the input goes up nine bits on the way in and the output back down nine on the way out.
// (v1 skipped this and fed the amp a signal a few bits deep: crunchy, quiet, "bad radio".)
//
// Knobs (Aux 5, M1, hold Shift): page one: amp on/off, Volume, Reverb on encoders 2-4; page two (Shift + M1):
// Treble, Bass, Bright on encoders 1-3. The OP-XY's own drive (mid gray, no Shift) is the input gain.
//   amp     on or off. Off passes the guitar dry (a one-block crossfade either way, then a fresh start when back on).
//   volume  0-10: 3 clean to 10 cranked; under 3 the amp is fed less (quieter and cleaner). 4 at start.
//   reverb  the spring, 0-10. 3 at start.     treble, bass  0-10, 5 flat.
//   bright  on or off (on at start): puts back the top a guitar loses plugged straight into the OP-XY's line input,
//           before the amp, for playing direct with no pedals. A take on the OP-XY against a DI of the same guitar
//           recorded for the OP-1: the OP-XY's dry guitar was 4-11 dB down from 500 Hz up, most at 2.5-3 kHz (the pickup's
//           resonance, damped by the input's load). This is about 3/4 of that: +2 dB at 500 Hz, +3.5 at 1 kHz, +5.8 at
//           3 kHz, under +1 below 300 Hz. Off is exactly the OP-1's chain. (v3's "body", a low-mid boost after the
//           amp, went the wrong way: it sounded better off.)
// The amp's output sits 1.8 dB under the OP-1's (13/16): its peaks reached 0 dBFS on the OP-XY's mix at normal levels.
// No allocation, no division, no float: the same integer arithmetic the OP-1 runs.
#include <opxy/extension.hpp>
#include <opxy/live_input.hpp>
#include "dcore_xy.h"

namespace opxy { namespace extensions { namespace deluxe {

enum { HEADROOM = 9 };

namespace {
constexpr const char* steps[] = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10"};
constexpr const char* switches[] = {"off", "on"};

// Bright, at 44,100 on the Q15 the amp reads: x + 0.3 (x - lp500(x)) + 2.9 (lp4000(x) - lp2500(x)), a gentle shelf
// and a broad lift around 3 kHz, from one-pole low-passes. Q27 states, Q15 coefficients (1 - e^(-2 pi f / 44100)),
// Q12 gains; fitted to the take in tools (12/8).
enum { BR_K_SHELF = 2253, BR_K_LO = 9819, BR_K_HI = 14235, BR_G_SHELF = 1229, BR_G_PEAK = 11878 };
enum { TRIM = 13 };      // sixteenths
int bright = 1, br_shelf, br_lo, br_hi;

DState state;
DValues values = {40, 50, 50, 30};
int on = 1, was_on = 1;  // the switch, and what the last block played
int fresh = 1;           // clear the state before the next block
int mono[DFRAMES], dry[DFRAMES];

int sat_shift(int v, int k) {   // v << k held at the 32-bit ends
    if (v > (0x7fffffff >> k)) return 0x7fffffff;
    if (v < ((int)0x80000000 >> k)) return (int)0x80000000;
    return (int)((unsigned)v << k);
}
}

extern constexpr Hooks hooks = Hooks();

extern constexpr live_input::Controls input_controls = {
    {{"amp", switches, 2, 1}, {"volume", steps, 11, 4}, {"reverb", steps, 11, 3},
     {"treble", steps, 11, 5}, {"bass", steps, 11, 5}, {"bright", switches, 2, 1}, {nullptr, nullptr, 0, 0}},
    nullptr, nullptr,
};

void prepare_input(const live_input::Parameters& p) {
    on = p.choices[0] != 0;
    values.volume = (int)p.choices[1] * 10;
    values.reverb = (int)p.choices[2] * 10;
    values.treble = (int)p.choices[3] * 10;
    values.bass = (int)p.choices[4] * 10;
    bright = p.choices[5] != 0;
}

void reset_input() { fresh = 1; br_shelf = br_lo = br_hi = 0; }

void process_input(i32* stereo) {
    if (!on && !was_on) { fresh = 1; return; }          // off: stock's input passes untouched
    for (int i = 0; i < DFRAMES; ++i) {
        dry[i] = (stereo[2 * i] >> 1) + (stereo[2 * i + 1] >> 1);
        mono[i] = sat_shift(dry[i], HEADROOM);         // dblock reads the top 16 bits: dry >> 7, held in range
        if (bright) {
            int x = mono[i] >> 16;
            br_shelf += dmul15((x << 12) - br_shelf, BR_K_SHELF);
            br_lo += dmul15((x << 12) - br_lo, BR_K_LO);
            br_hi += dmul15((x << 12) - br_hi, BR_K_HI);
            mono[i] = dsat31(x + ((BR_G_SHELF * (x - (br_shelf >> 12))) >> 12) + ((BR_G_PEAK * ((br_hi - br_lo) >> 12)) >> 12));
        }
    }
    dblock(&state, mono, &values, fresh);
    fresh = 0;
    for (int i = 0; i < DFRAMES; ++i) {
        int wet = ((mono[i] >> HEADROOM) * TRIM) >> 4, out = wet;
        if (on != was_on) {                              // one block's crossfade between the amp and the dry input
            int t = on ? i + 1 : DFRAMES - 1 - i;        // the amp's share, of 64
            out = dry[i] + (((wet >> 6) - (dry[i] >> 6)) * t);
        }
        stereo[2 * i] = out; stereo[2 * i + 1] = out;
    }
    was_on = on;
}

}}}
