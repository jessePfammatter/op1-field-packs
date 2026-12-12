// tubes for the OP-XY: the OP-1 Field tubes pack's amp ('65/'66 Deluxe Reverb: tone stack, GRU amp, '66 cab, spring,
// AB763 vibrato, bright cap, GZ34 sag, limiters) on the guitar input, as an Open-XY live input processor.
//
// Guitar -> 3.5 mm line in -> Aux 5 -> this (before the dry mix and the FX sends) -> your send effects.
// The sound is dcore_xy.h, written by tools/make_portable.py from the OP-1 pack's dcore.h and dweights.h (the C
// branches only); mono, as on the OP-1: the mean of the two sides, copied back to both.
//
// Two control surfaces, because Aux 5's Shift overlay holds 7 rows and 18 bits, and tubes has eight full-range knobs:
//   * The eight knobs are the extension's master-processor page: pick "tubes" in the master filter chooser (Shift+M2
//     on mix page 2). Volume, Treble, Bass, Reverb on the four encoders; pressing an encoder flips it to Speed, Depth,
//     Bright, Sag, as Shift does on the OP-1. Saved with the project. The processor itself passes the master through
//     untouched: it exists to carry the knobs. While another master processor (or stock EQ) is picked, the amp keeps
//     the last values it was given (the defaults below until then).
//   * Aux 5, M1, hold Shift: amp on/off and input (flat or bright), on encoders 2-3. Encoder 1 stays stock's
//     input channel (both / L / R: use L with a mono cable).
//
// Stock hands the processor its input with nine bits of headroom (docs/abi-1.2.1.md, Live input): the input goes up
// nine bits on the way in and down nine on the way out. The OP-XY's own drive (mid gray, no Shift) is the input gain.
//   input   bright (at start): puts back the top a guitar loses plugged straight into the line input, before the amp:
//           x + 0.3 (x - lp500(x)) + 2.9 (lp4000(x) - lp2500(x)), +2 dB at 500 Hz, +3.5 at 1 kHz, +5.7 at 3-4 kHz,
//           fitted to a direct take against a DI of the same guitar (12/8). Flat is exactly the OP-1's chain.
// No warm-up here: the OP-1 pack shows its tubes warming, and this page cannot see the audio to do the same.
// The amp's output sits 1.8 dB under the OP-1's (13/16): its peaks reached 0 dBFS on the OP-XY's mix.
// No allocation, no division, no float: the same integer arithmetic the OP-1 runs.
#include <opxy/extension.hpp>
#include <opxy/live_input.hpp>
#include <opxy/master_processor.hpp>
#include "dcore_xy.h"

namespace opxy { namespace extensions { namespace tubes {

enum { HEADROOM = 9, TRIM = 13 };                  // TRIM in sixteenths
enum { VOLUME, TREBLE, BASS, REVERB, SPEED, DEPTH, BRIGHT, SAG, KNOBS };

namespace {
constexpr const char* switches[] = {"off", "on"};
constexpr const char* inputs[] = {"flat", "bright"};

// The page's eight knobs as dcore reads them (0..100; bright 0 or 1), written by the master processor's prepare and
// read by process_input, both on the audio role. Until the page is first prepared: tubes' starting sound.
int knob[KNOBS] = {40, 50, 50, 30, 40, 0, 0, 0};

// Input bright: one-pole low-passes at 44,100 on the Q15 the amp reads; Q27 states, Q15 coefficients
// (1 - e^(-2 pi f / 44100)), Q12 gains.
enum { BR_K_SHELF = 2253, BR_K_LO = 9819, BR_K_HI = 14235, BR_G_SHELF = 1229, BR_G_PEAK = 11878 };
int br_shelf, br_lo, br_hi;

DState state;
int on = 1, was_on = 1;      // the switch, and what the last block played
int bright_in = 1;
int fresh = 1;
int mono[DFRAMES], dry[DFRAMES];

int sat_shift(int v, int k) {                        // v << k, held at full scale
    if (v > (0x7fffffff >> k)) return 0x7fffffff;
    if (v < ((int)0x80000000 >> k)) return (int)0x80000000;
    return (int)((unsigned)v << k);
}
int percent(i32 q31) {                               // a 0..1 control as 0..100, rounded
    const unsigned v = (unsigned)(q31 < 0 ? 0 : q31) >> 15;
    const int p = (int)((v * 100u + 32768u) >> 16);
    return p > 100 ? 100 : p;
}

// The master processor: the knobs' carrier. The master passes through untouched.
void master_reset() {}
void master_prepare(Parameters p) {
    for (int i = 0; i < KNOBS; ++i) knob[i] = i == BRIGHT ? (p[i] >= (1 << 30) ? 1 : 0) : percent(p[i]);
}
void master_process(i32*, i32*) {}
}

extern constexpr Hooks hooks = Hooks();
extern const master::Processor processor = {"tubes", master_reset, master_prepare, master_process};

extern constexpr live_input::Controls input_controls = {
    {{"amp", switches, 2, 1}, {"input", inputs, 2, 1}, {nullptr, nullptr, 0, 0},
     {nullptr, nullptr, 0, 0}, {nullptr, nullptr, 0, 0}, {nullptr, nullptr, 0, 0}, {nullptr, nullptr, 0, 0}},
    nullptr, nullptr,
};

void prepare_input(const live_input::Parameters& p) {
    on = p.choices[0] != 0;
    bright_in = p.choices[1] != 0;
}

void reset_input() { fresh = 1; br_shelf = br_lo = br_hi = 0; }

void process_input(i32* stereo) {
    if (!on && !was_on) { fresh = 1; return; }          // off: stock's input passes untouched
    for (int i = 0; i < DFRAMES; ++i) {
        dry[i] = (stereo[2 * i] >> 1) + (stereo[2 * i + 1] >> 1);
        mono[i] = sat_shift(dry[i], HEADROOM);           // dblock reads the top 16 bits: dry >> 7, held in range
        if (bright_in) {
            int x = mono[i] >> 16;
            br_shelf += dmul15((x << 12) - br_shelf, BR_K_SHELF);
            br_lo += dmul15((x << 12) - br_lo, BR_K_LO);
            br_hi += dmul15((x << 12) - br_hi, BR_K_HI);
            mono[i] = dsat31(x + ((BR_G_SHELF * (x - (br_shelf >> 12))) >> 12) + ((BR_G_PEAK * ((br_hi - br_lo) >> 12)) >> 12));
        }
    }
    const DValues values = {knob[VOLUME], knob[TREBLE], knob[BASS], knob[REVERB],
                            knob[SPEED], knob[DEPTH], knob[BRIGHT], knob[SAG]};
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
