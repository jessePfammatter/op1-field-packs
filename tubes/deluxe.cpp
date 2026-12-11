// tubes: an amp's tubes for the OP-1 Field, an effect in the unit's own lists (level 8, shown with level 10's
// op1f_param_heard). Meant for the AMP engine's T3: guitar -> line in -> AMP -> tubes. (Built from the deluxe pack:
// the sound is the same, the page and the name are new.)
//
// What the owner meets:
//   `tubes` in the unit's lists of effects. It stands on the unit's `spring`: a sound saved with it keeps spring's name
//   and four knobs, switched off, so without the pack that sound plays dry.
//   Its four values:
//     volume  the blue knob: the amp's Volume, 0 to 10. From 3.0 (clean) to 10.0 (cranked) how hard the amp is driven,
//             not how loud; under 3.0 the amp is fed less, cleaner and quieter, 4.5 dB a step, silent at 0:
//             the level stays about the same, as on a real amp turned up with a master after it. 4.0 when picked
//     treble  the second knob: 0 to 10, 5 flat. 5.0
//     bass    the third knob: 0 to 10, 5 flat. 5.0
//     reverb  the red knob: the spring, 0 to 10. 3.0
//   Held shift, the knobs turn four more (12/8), kept with the sound (level 7, key tubes_more; with a wagon's own
//   settings on fx train): speed and intensity, the amp's tremolo (Fender's "Vibrato"); bright, the Twin's bright cap
//   across the volume pot (right on, left off); sag, the GZ34 rectifier's droop. Picked: speed 4.0, the rest 0, the
//   sound as before.
//   T3 shows its page (tart.h): the four knobs drawn as the unit draws its amp's, each under a small label (a turn
//   lights it and shows the value large for a moment), four old tubes that glow with the drive against breakup and
//   the circuit they sit in, which runs into the word `tubes` drawn as bent glass, like a neon sign. Switched off, it
//   dims and the unit's FX OFF pop-up stands over it.
//
// The sound (dcore.h): the tone shelves at 44,100, then at 22,050 the amp (a small recurrent network trained on a
// real '66 Deluxe Reverb's Normal channel at volumes 3 to 10), the '66 Deluxe cab (192 taps) and a spring, then back
// up to 44,100. Mono (OP1F_EFFECT_MONO): the base hands it the mean of the two sides and copies it back to both.
// The working memory holds dcore's DState; `reset` clears it on the display thread, `fresh` clears it in place.
// The module links no runtime: no division but by powers of two, no 64-bit multiply, no float.

#include "build_r6e_card.h"
#include "dcore.h"
#include "tart.h"
#include "tubes_wagon.h"   // tubes' own picture on fx train (tubes_wagon_gen.py)

typedef unsigned int u32;
enum { ASK = 0, BLOCK_LEVEL_8 = 44, FRAME_LEVEL_4 = 40, VALUES = 4, SAID_MOST = 16 };
enum { VOLUME = 0, TREBLE = 1, BASS = 2, REVERB = 3 };
enum { SPEED = 0, DEPTH = 1, BRIGHT = 2, SAG = 3 };

// The four values under shift, for each place an instance can play at (0-7 the synth's sounds, 8-15 the drum's, 16
// the master, 32-95 a pack's places, fx train's wagons): speed | depth << 8 | bright << 16 | sag << 24, with bit 31
// once known; until then MORE_START. Written by the frame function, read by the audio thread, one word each.
enum { PLACES = 96, MORE_KNOWN = (int)(1u << 31) };
static const unsigned MORE_START = 40u;   // speed 4.0, depth 0, bright off, sag 0: the sound as it was
static volatile unsigned more[PLACES];
static volatile int lamp[PLACES];          // each place's tremolo lamp, 0 to 32767, from the last block it played
// The amp's warm-up (12/11, Jesse: "in a real amp there wouldn't be sound and then the sound ramps up as the tubes warm
// up"). After a fresh start (picked, a sound loaded, a slot switched, boot) or being switched on, a place is silent
// while its heaters warm, then its sound comes in as the cathodes start to pass current: 2,980 blocks of 64 frames
// (4.3 s, the page's WARM_FRAMES at 60 a second), silent for the first three quarters (3.2 s), then in over the last
// (1.1 s), slow at first. The page draws its glow from the same count, so light and sound come up together.
enum { WARM_BLOCKS = 2980, WARM_QUIET = 2235 };
static volatile u32 warm_blocks[PLACES];   // each place's blocks since its warm-up began, to WARM_BLOCKS (audio thread)
static volatile u32 cold_asked[PLACES];    // set by the page while the place shows switched off: start cold again
extern "C" const Op1fCard op1f_card_tubes OP1F_NAMED("op1f_card_tubes");
// The unit's settings, PACKS, TUBES, TUBE WARM UP (12/11): on (from the start) as above; off, a place plays at once and
// its tubes show warm. Below 0 (no such option) is taken as on. A one-byte read, safe on either thread.
static inline bool warm_up_on() { return op1f_option(&op1f_card_tubes, 0u) != 0; }
static inline int warm_gain(u32 b) {       // Q15: 0 while quiet, then (t/745)^2
    if (b <= (u32)WARM_QUIET) return 0;
    int x = (int)(b - (u32)WARM_QUIET) * 44;                       // 745 blocks to about 32,767
    if (x > 32767) x = 32767;
    return (x * x) >> 15;
}
static inline unsigned more_at(unsigned place) {
    unsigned m = place < (unsigned)PLACES ? more[place] : 0u;
    return (m & (unsigned)MORE_KNOWN) ? m : MORE_START;
}
static_assert(sizeof(DState) <= 4608, "DState must fit the working memory recipe.json asks for (state_bytes)");

static const char LOG_FILE[] = "op1f/tubes.cpp";

// ---------------------------------------------------------------- the sound, on the audio thread

#ifdef DX_LEVELS
static volatile u32 level_in, level_out, level_blocks, level_frames;   // the probe build: input and output peaks, int16 units
#endif
static volatile u32 meter, meter_in;   // the output's and the input's peaks since the frame function last read them, int16 units
extern "C" void tubes_process(const Op1fEffectBlock* now) OP1F_NAMED("tubes_process");
extern "C" void tubes_process(const Op1fEffectBlock* now) {
    if (now->bytes < (u32)BLOCK_LEVEL_8 || now->state == 0 || now->frames != (u32)DFRAMES) return;
    const int* v = now->values;
    {   // the input's peak, for the tubes, before dblock works in place
        const int* io = now->left;
        u32 peak = meter_in;
        for (u32 i = 0; i < (u32)DFRAMES; i += 4u) { int a = io[i] >> 16; if (a < 0) a = -a; if ((u32)a > peak) peak = (u32)a; }
        meter_in = peak;
    }
    const unsigned m = more_at(now->place);
    DValues dv = { v[VOLUME], v[TREBLE], v[BASS], v[REVERB],
                   (int)(m & 255u), (int)((m >> 8) & 255u), (int)((m >> 16) & 1u), (int)((m >> 24) & 127u) };
#ifdef DX_LEVELS
    int* io = now->left; u32 pin = 0, pout = 0;
    for (u32 i = 0; i < (u32)DFRAMES; ++i) { int a = io[i] >> 16; if (a < 0) a = -a; if ((u32)a > pin) pin = (u32)a; }
    dblock((DState*)now->state, io, &dv, now->fresh);
    for (u32 i = 0; i < (u32)DFRAMES; ++i) { int a = io[i] >> 16; if (a < 0) a = -a; if ((u32)a > pout) pout = (u32)a; }
    if (pin > level_in) level_in = pin;
    if (pout > level_out) level_out = pout;
    ++level_blocks;
#else
    dblock((DState*)now->state, now->left, &dv, now->fresh);
#endif
    if (now->place < (u32)PLACES) {
        const u32 p = now->place;
        lamp[p] = ((const DState*)now->state)->trem_light;
        u32 b = warm_blocks[p];
        if (now->fresh || cold_asked[p]) { b = 0; cold_asked[p] = 0; }
        if (!warm_up_on()) b = (u32)WARM_BLOCKS;                     // warm-up switched off: warm at once
        if (b < (u32)WARM_BLOCKS) {                                  // warming: the block faded from b's gain to b + 1's
            const int g0 = warm_gain(b), g1 = warm_gain(b + 1u);
            int* io = now->left;
            for (u32 i = 0; i < (u32)DFRAMES; ++i) {
                const int g = g0 + (((g1 - g0) * (int)i) >> 6);
                io[i] = ((io[i] >> 16) * g) << 1;
            }
            ++b;
        }
        warm_blocks[p] = b;
    }
    // The loudness meter: the output's peak over every fourth frame, for the page (read and cleared by the frame function).
    const int* io = now->left;
    u32 peak = meter;
    for (u32 i = 0; i < (u32)DFRAMES; i += 4u) { int a = io[i] >> 16; if (a < 0) a = -a; if ((u32)a > peak) peak = (u32)a; }
    meter = peak;
}

#if defined(DX_SELFTEST) && !defined(DX_C_AMP)
// The self-test build: damp.s against dcore.h's dstep on the same frames, every volume, quiet to full scale, logged.
static ds16 test_c[DV_LEN] __attribute__((aligned(4))), test_asm[DV_LEN] __attribute__((aligned(4)));
static int test_x[32], test_y[32];
static u32 tested;
static void self_test() {
    if (tested) return;
    tested = 1;
    for (u32 k = 0; k < (u32)DV_LEN; ++k) { test_c[k] = 0; test_asm[k] = 0; }
    u32 seed = 12345u, differ = 0, first = 0xffffffffu, steps = 0;
    int worst = 0, peak = 0;
    for (u32 block = 0; block < 72u; ++block) {
        int volume = 30 + (int)(block & 7u) * 10;                     // 30, 40 .. 100
        dprep_vec(test_c, volume); dprep_vec(test_asm, volume);
        u32 loud = (block >> 3) & 7u;                                 // 0 full scale .. 7 quiet
        for (u32 m = 0; m < 32u; ++m) {
            seed = seed * 1664525u + 1013904223u;
            int x = ((int)(seed >> 16) - 32768) >> loud;
            if (block >= 64u) x = (m & 4u) ? 32767 : -32768;           // the last blocks: a full-scale square
            test_x[m] = x;
            test_y[m] = dstep(test_c, x);
        }
        deluxe_damp_block(test_asm, test_x);
        for (u32 m = 0; m < 32u; ++m, ++steps) {
            int d = test_x[m] - test_y[m];
            if (d < 0) d = -d;
            int a = test_y[m] < 0 ? -test_y[m] : test_y[m];
            if (a > peak) peak = a;
            if (d) { ++differ; if (first == 0xffffffffu) first = steps; if (d > worst) worst = d; }
        }
        for (u32 k = 0; k < (u32)DH; ++k) if (test_c[k] != test_asm[k]) { ++differ; if (first == 0xffffffffu) first = steps; }
    }
    op1f_log(3, LOG_FILE, 9, "tubes: self-test, %u steps: %u differ (first at %u), largest difference %d, largest output %d",
             steps, differ, first, worst, peak);
}
#endif

extern "C" void tubes_reset(unsigned place, void* state) OP1F_NAMED("tubes_reset");
extern "C" void tubes_reset(unsigned place, void* state) {
    (void)place;
#if defined(DX_SELFTEST) && !defined(DX_C_AMP)
    self_test();
#endif
    int* p = (int*)state;
    for (u32 i = 0; i < (u32)(sizeof(DState) >> 2); ++i) p[i] = 0;
}

// ---------------------------------------------------------------- the page, on the display thread

static volatile u32 shown_where, shown_how;

extern "C" void tubes_shown(unsigned where, unsigned how) OP1F_NAMED("tubes_shown");
extern "C" void tubes_shown(unsigned where, unsigned how) {
    shown_where = where;
    shown_how = how;
}

// ---------------------------------------------------------------- the four values under shift: kept and turned

static const char KEY[] = "tubes_more";   // [speed, depth, bright, sag] as a JSON list
static u32 pending[3];                    // places whose kept values are to be read (display thread only)
static u32 dirty[3];                      // places whose values are to be set where they are kept

static int place_of(unsigned where, unsigned which) {
    if (where == (unsigned)OP1F_KEEP_SYNTH && which < 8u) return (int)which;
    if (where == (unsigned)OP1F_KEEP_DRUM && which < 8u) return 8 + (int)which;
    if (where == (unsigned)OP1F_KEEP_MASTER) return 16;
    if (where == (unsigned)OP1F_KEEP_HOSTED && which < 64u) return 32 + (int)which;
    return -1;
}
static bool kept_where(u32 place, unsigned* where, unsigned* which) {
    if (place < 8u) { *where = OP1F_KEEP_SYNTH; *which = place; return true; }
    if (place < 16u) { *where = OP1F_KEEP_DRUM; *which = place - 8u; return true; }
    if (place == 16u) { *where = OP1F_KEEP_MASTER; *which = 0; return true; }
    if (place >= 32u && place < (u32)PLACES) { *where = OP1F_KEEP_HOSTED; *which = place - 32u; return true; }
    return false;
}

// Told on the display thread before the frame functions: a sound loaded, the unit started, a wagon's settings handed
// over. Only noted; read in the frame function.
extern "C" void tubes_changed(unsigned where, unsigned which, unsigned how) OP1F_NAMED("tubes_changed");
extern "C" void tubes_changed(unsigned where, unsigned which, unsigned how) {
    if (how == (unsigned)OP1F_KEPT_SAVED) return;
    int p = place_of(where, which);
    if (p >= 0) pending[p >> 5] |= 1u << (p & 31);
}

static int read_int(const char** at) {
    const char* c = *at;
    while (*c && (*c < '0' || *c > '9') && *c != ']') ++c;
    int v = 0;
    while (*c >= '0' && *c <= '9') { v = v * 10 + (*c - '0'); if (v > 1000) v = 1000; ++c; }
    *at = c;
    return v;
}
static unsigned packed(int speed, int depth, int bright, int sag) {
    speed = speed < 0 ? 0 : speed > 100 ? 100 : speed;
    depth = depth < 0 ? 0 : depth > 100 ? 100 : depth;
    sag = sag < 0 ? 0 : sag > 100 ? 100 : sag;
    return (unsigned)speed | (unsigned)depth << 8 | (unsigned)(bright ? 1 : 0) << 16 | (unsigned)sag << 24 | (unsigned)MORE_KNOWN;
}

static void read_kept(u32 place) {
    unsigned where, which;
    if (!kept_where(place, &where, &which)) { pending[place >> 5] &= ~(1u << (place & 31)); return; }
    char text[48];
    int got = op1f_value_get(&op1f_card_tubes, where, which, KEY, text, sizeof text);
    if (got == OP1F_NOT_NOW) return;   // asked again at the next frame
    pending[place >> 5] &= ~(1u << (place & 31));
    dirty[place >> 5] &= ~(1u << (place & 31));
    if (got <= 0) { more[place] = MORE_START | (unsigned)MORE_KNOWN; return; }   // none kept: as picked
    const char* c = text;
    int a = read_int(&c), b = read_int(&c), br = read_int(&c), g = read_int(&c);
    more[place] = packed(a, b, br, g);
}

static void put_int(char** at, int v) {
    char* c = *at;
    if (v >= 100) { *c++ = '1'; *c++ = '0'; *c++ = '0'; }
    else { int t = 0; while (v >= 10) { v -= 10; ++t; } if (t) *c++ = (char)('0' + t); *c++ = (char)('0' + v); }   // no division
    *at = c;
}
static void set_kept(u32 place) {
    unsigned where, which;
    if (!kept_where(place, &where, &which)) { dirty[place >> 5] &= ~(1u << (place & 31)); return; }
    const unsigned m = more_at(place);
    char text[24], *c = text;
    *c++ = '[';
    put_int(&c, (int)(m & 255u)); *c++ = ',';
    put_int(&c, (int)((m >> 8) & 255u)); *c++ = ',';
    put_int(&c, (int)((m >> 16) & 1u)); *c++ = ',';
    put_int(&c, (int)((m >> 24) & 127u)); *c++ = ']'; *c = 0;
    int answer = op1f_value_set(&op1f_card_tubes, where, which, KEY, text);
    if (answer == OP1F_NOT_NOW) return;   // set at the next frame
    dirty[place >> 5] &= ~(1u << (place & 31));
    static u32 told;
    if (answer != 0 && told++ < 4u) op1f_log(2, LOG_FILE, 10, "tubes: the shift values of place %u not kept: %d", place, answer);
}

// Shift + a knob on its own page: the turns counted here (key thread, the only writer), taken in the frame function.
static volatile int turned_in[4];
static int turned_taken[4];
extern "C" int tubes_input(const Op1fInput* e) OP1F_NAMED("tubes_input");
extern "C" int tubes_input(const Op1fInput* e) {
    if (e->what != (unsigned)OP1F_TURN || !e->mine || !e->shift || e->key > 3u) return 0;
    if (!(shown_how & (u32)OP1F_SHOWN_UP)) return 0;
    turned_in[e->key] += e->turn;
    return 1;
}

static struct { u32 said, lines; int reach, heat; u32 knobs_said, since; int turned; int last[VALUES]; } page;

// A peak as about 16 x log2 (a sixteenth of a bit, 0 dBFS 240), from its top bit and the four bits under it.
static int log16(u32 peak) {
    if (!peak) return 0;
    int bits = 0;
    while ((peak >> (bits + 1)) != 0u) ++bits;                               // the top bit, 0 to 14
    return bits * 16 + (int)(((peak << (15 - bits)) >> 11) & 15u);         // the next four bits as the fraction
}

// The drive against breakup for the tubes, in eighths of a dB. The '66 captures reach about 5% distortion at Volume 3.5
// with -12 dBFS into the network and at 5.5 with -21, so a step of Volume is worth 4.5 dB; with DIN_GAIN's +9.5 dB the
// heat is the input's peak in dBFS + 4.5 x Volume + 5.8. Rises at once, falls back 3/8 dB a frame (about 22 dB a second).
static int tube_heat(u32 peak_in, int volume) {
    int lq = log16(peak_in);
    int heat = lq ? 3 * (lq - 240) + ((volume * 29) >> 3) + 46 : -400;
    int h = page.heat - 3;
    if (h < heat) h = heat;
    if (h < -400) h = -400;
    page.heat = h;
    return h;
}

// How loud it plays, for the 6V6s' blue glow (as the grille's reach once was): the peak as about 16 x log2 (a sixteenth of a bit), -54 dBFS nothing, -12 dBFS and up the
// whole grille (200 pixels); attack at once, falling back 3 pixels a frame (about a second from full; 12/8, it was 8),
// 2 with the reverb past half way.
static int grille_reach(u32 peak, int reverb) {
    int lq = log16(peak);
    int target = lq > 100 ? ((lq - 100) * 29) >> 4 : 0;
    if (target > 200) target = 200;
    if (reverb < 0) reverb = 0;
    int fall = reverb > 50 ? 2 : 3;
    int r = page.reach - fall;
    if (r < target) r = target;
    if (r < 0) r = 0;
    page.reach = r;
    return r;
}

static void say_page(u32 how, u32 where) {
    u32 up = how & (u32)OP1F_SHOWN_UP, off = how & (u32)OP1F_SHOWN_OFF;
    u32 said = up ? (up | off | ((where & 63u) << 4)) : 0u;
    if (said == page.said) return;
    page.said = said;
    if (++page.lines > (u32)SAID_MOST) return;
    if (up) op1f_log(3, LOG_FILE, 1, "tubes: its page is on the screen for place %u, switched %s", where, off ? "off" : "on");
    else op1f_log(3, LOG_FILE, 2, "tubes: its page is no longer on the screen");
}

// The turns under shift since the last frame, onto the place's values: speed, intensity and sag two tenths a detent;
// bright on with a turn right, off with a turn left. Answers the knob turned, or -1.
static int take_turns(u32 where) {
    int knob = -1;
    unsigned m = more_at(where);
    int v[4] = { (int)(m & 255u), (int)((m >> 8) & 255u), (int)((m >> 16) & 1u), (int)((m >> 24) & 127u) };
    for (int k = 0; k < 4; ++k) {
        int d = turned_in[k] - turned_taken[k];
        int steps = d >= 0 ? d >> 10 : -((-d) >> 10);
        if (!steps) continue;
        turned_taken[k] += steps * 1024;
        v[k] = k == BRIGHT ? (steps > 0 ? 1 : 0) : v[k] + 2 * steps;
        knob = k;
    }
    if (knob < 0 || where >= (u32)PLACES) return knob;
    more[where] = packed(v[0], v[1], v[2], v[3]);
    dirty[where >> 5] |= 1u << (where & 31);
    return knob;
}

static void paint(void* canvas, u32 where, u32 how, bool shift) {
    int values[VALUES];
    for (u32 i = 0; i < (u32)VALUES; ++i) {
        int value = 0;
        values[i] = op1f_param_heard(&op1f_card_tubes, ASK, where, i, &value) == 0 ? (value < 0 ? 0 : value) : -1;
    }
    const bool off = (how & (u32)OP1F_SHOWN_OFF) != 0;
    u32 peak = meter, peak_in = meter_in;
    meter = 0;
    meter_in = 0;
#ifdef DX_ARTLOG
    static u32 frames, most, reached;
    if (peak > most) most = peak;
    if (page.reach > (int)reached) reached = (u32)page.reach;
    if (++frames >= 30u) { op1f_log(3, LOG_FILE, 7, "tubes: page, 30 frames: peak %u, reach %u", most, reached); frames = 0; most = 0; reached = 0; }
#endif
    int reach = grille_reach(off ? 0u : peak, values[REVERB]);
    int loud = (reach * 41) >> 5;
    if (loud > 255) loud = 255;
    int heat = tube_heat(off ? 0u : peak_in, values[VOLUME] < 0 ? 40 : values[VOLUME]);
    // The knob turned last: its label lit and its value large for about a second and a half (90 frames). A page that
    // has just come up (or another place's) shows none.
    const u32 said = page.said;
    if (said != page.knobs_said) { page.knobs_said = said; page.turned = -1; page.since = 0; for (u32 i = 0; i < (u32)VALUES; ++i) page.last[i] = values[i]; }
    for (u32 i = 0; i < (u32)VALUES; ++i)
        if (values[i] != page.last[i]) { if (page.last[i] >= 0 && values[i] >= 0) { page.turned = (int)i; page.since = 0; } page.last[i] = values[i]; }
    if (page.turned >= 0 && ++page.since > 90u) page.turned = -1;
    // under shift: its knob turned last lit as the others are (4 to 7)
    const int shifted = take_turns(where);
    if (shifted >= 0) { page.turned = 4 + shifted; page.since = 0; }
    const unsigned m = more_at(where);
    int more_values[4] = { (int)(m & 255u), (int)((m >> 8) & 255u), (int)((m >> 16) & 1u) * 100, (int)((m >> 24) & 127u) };
    const int depth = more_values[1];
    const int light = where < (u32)PLACES && depth > 0 ? lamp[where] : 0;
    // the heaters' warmth from the sound's own count (a place past PLACES keeps the page's own)
    int warmth = -1;
    if (where < (u32)PLACES) {
        if (off) { cold_asked[where] = 1u; warm_blocks[where] = 0u; warmth = 0; }
        else if (!warm_up_on()) warmth = 256;
        else { const u32 b = warm_blocks[where]; warmth = b >= (u32)WARM_BLOCKS ? 256 : (int)((b * 22u) >> 8); }
    }
    tart::paint(canvas, values, more_values, shift && where < 32u, off, loud, heat, off ? -1 : page.turned,
                off ? 0 : (light * depth * 41) >> 12, off ? 0 : log16(peak), warmth);
}

extern "C" void tubes_frame(const Op1fFrame* now) OP1F_NAMED("tubes_frame");
extern "C" void tubes_frame(const Op1fFrame* now) {
    if (now->bytes < (u32)FRAME_LEVEL_4) return;
    u32 how = shown_how, where = shown_where;
#ifdef DX_LEVELS
    if (++level_frames >= 60u) {
        op1f_log(3, LOG_FILE, 8, "tubes: levels over %u blocks: in peak %u, out peak %u", level_blocks, level_in, level_out);
        level_frames = 0; level_in = 0; level_out = 0; level_blocks = 0;
    }
#endif
    say_page(how, where);
    // the shift values: those of a page come up not known yet are asked for now; those turned, set where they are kept
    if ((how & (u32)OP1F_SHOWN_UP) && where < (u32)PLACES && !(more[where] & (unsigned)MORE_KNOWN)) pending[where >> 5] |= 1u << (where & 31);
    for (u32 w = 0; w < 3u; ++w) {
        for (u32 b = 0; pending[w] && b < 32u; ++b) if (pending[w] & (1u << b)) read_kept(w * 32u + b);
        for (u32 b = 0; dirty[w] && b < 32u; ++b) if (dirty[w] & (1u << b)) set_kept(w * 32u + b);
    }
    if (now->page == &op1f_card_tubes && now->canvas != 0 && (how & (u32)OP1F_SHOWN_UP)) paint(now->canvas, where, how, now->shift != 0);
}
