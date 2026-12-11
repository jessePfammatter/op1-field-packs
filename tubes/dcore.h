// dcore.h: the Deluxe amp in integer arithmetic, one 64-frame block at a time. The same code runs in the pack (Blackfin,
// no float, no divide, no 64-bit multiply) and in the Mac harness (dcore_test.cpp), so the harness hears what the unit plays.
//
// The chain, mono:
//   44,100 a second: Bass and Treble (one-pole shelves: the Fender tone stack's swing around its middle setting)
//   down to 22,050 (half-band FIR)
//   22,050 a second: the amp (a GRU of H units, trained on a real '66 Deluxe Reverb, its Volume an input), the cabinet
//                    (a 192-tap impulse response of the '66 Deluxe cab), the spring (band-pass send, 12 allpasses, two
//                    feedback delays)
//   up to 44,100 (the same half-band FIR)
// Formats: audio inside is Q15 in an int; GRU weights Q12 (int16), its hidden state Q14, pre-activations Q26.
#pragma once
#ifndef DX_SKIP
#define DX_SKIP 0                                  // for profiling: 1 the amp, 2 the cab, 4 the spring, 8 the shelves left out
#endif
#include "dweights.h"     // H, the weights and the tables, written by export.py

typedef unsigned int du32;
typedef short ds16;

// The sum of w[k] * x[k] over 2 * P int16s, both 4-byte aligned. On the Blackfin two multiply-adds an instruction, the
// next two pairs loading beside them, in the 40-bit accumulators (integer mode); on the Mac the same sum in C.
#ifdef __bfin__
// One asm block with its own zero-overhead loop, so the code around it cannot change how it runs.
template <int P> static inline int ddot(const ds16* w, const ds16* x) {
    int r, a, b, n = P - 1;
    __asm__ volatile ("A1 = A0 = 0 || %2 = [%0++] || %3 = [%1++];\n\t"
                      "LSETUP (.Ld%=, .Ld%=) LC0 = %4;\n"
                      ".Ld%=: A1 += %2.H * %3.H, A0 += %2.L * %3.L (IS) || %2 = [%0++] || %3 = [%1++];\n\t"
                      "A1 += %2.H * %3.H, A0 += %2.L * %3.L (IS);\n\t"
                      "%5 = (A0 += A1);\n\t"
                      : "+b"(w), "+b"(x), "=&d"(a), "=&d"(b), "+a"(n), "=d"(r) : : "A0", "A1", "LC0", "LT0", "LB0", "memory");
    return r;
}
#else
template <int P> static inline int ddot(const ds16* w, const ds16* x) {
    int r = 0;
    for (int k = 0; k < 2 * P; ++k) r += w[k] * x[k];
    return r;
}
#endif

enum { DLIM_TOP = 29491, DLIM_MOST = (1 << 19) - 1 };   // the input limiter's top (0.9 of full scale) and the most it takes in
enum { DFRAMES = 64, DHALF = 32, CAB_N = DCAB_TAPS, LINE_A = DSPRING_A, LINE_B = DSPRING_B };

struct DState {
    int lp_bass, lp_treble;                    // the shelves' one-pole low-passes, Q27
    int body_lo, body_hi, top;                 // the body's one-pole low-passes after the cab, Q27
    int dec[DHB_LEN - 2];                      // the last input frames for the down half-band
    int up[2 * DHB_HALF - 1];                  // the last 22,050 frames for the up half-band
    ds16 vec[DH + 6] __attribute__((aligned(4)));   // the amp's vector, Q14: its hidden state h, ONE, 0, X, V, ONE, 0
    ds16 cab[2 * CAB_N + 2] __attribute__((aligned(4)));   // the cab's input, written twice so a read never wraps
    du32 cab_at;
    int bp_x1, bp_x2, bp_y1, bp_y2;            // the spring's band-pass
    int ap[12];                                // the allpasses' last outputs
    int ap_in[12];                             // and inputs
    short line_a[LINE_A], line_b[LINE_B];      // the spring's two delays
    du32 at_a, at_b;
    int loop_a, loop_b;                        // the low-pass in each loop
    int sp_dc;                                 // the return's mean, times 1,024 (12/11)
    int dc_x1, dc_y1;                          // the DC blocker after the amp (its output transformer)
    du32 warm;                                 // frames since a fresh start, to 1024: the amp fades in
    int lim_env, lim_g;                        // the input limiter: its peak envelope (int16 units) and last gain (Q15)
    int out_env, out_g;                        // the output limiter's
    // (12/8, the shifted knobs; all zero = off, so a fresh start or a cleared state plays as before)
    int bright_k;                              // the bright cap: the amount the last block ended at (Q12)
    du32 trem_phase;                           // the vibrato's oscillator, a whole turn 2^32
    int trem_lit;                              // its neon: 1 while it burns
    int trem_light;                            // the light on the LDR, 0..32767, once a block (the page's bulb)
    int trem_att;                              // the cut the last block ended at, Q15 (0: none)
    int sag_env;                               // the rectifier: the amp's mean level a block, followed (int16 units, Q4)
    int sag_att;                               // and the cut into the amp the last block ended at, Q15 (0: none)
};

static inline int dsat16(int v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }
// The block's held-at-full-scale points, counted in the Mac test build (DX_CLIPS) and plain dsat16 on the unit.
#ifdef DX_CLIPS
static unsigned dclips[6];
static inline int dsatc(int k, int v) { if (v > 32767 || v < -32768) ++dclips[k]; return dsat16(v); }
#else
#define dsatc(k, v) dsat16(v)
#endif
// The held-at-DLIM_MOST points before each limiter (only far past full scale), counted in the test build as place 5.
static inline int dmost(int v) {
#ifdef DX_CLIPS
    if (v > DLIM_MOST || v < -DLIM_MOST) ++dclips[5];
#endif
    return v > DLIM_MOST ? DLIM_MOST : v < -DLIM_MOST ? -DLIM_MOST : v;
}
static inline int dsat31(int v16) {            // Q15 -> Q1.31, held at full scale
    return v16 > 32767 ? 0x7fffffff : v16 < -32768 ? (int)0x80000000u : (int)((du32)v16 << 16);
}
// a * b / 2^15 for a 32-bit a and a Q15 b (|b| <= 32768), with no 64-bit product.
// A 16 x 16 product: Blackfin does it in one instruction, where a plain int product is a slow 32 x 32 one.
static inline int dm16(int a, int b) { return (int)(short)a * (int)(short)b; }
// a * b / 32768 for b Q15 and |a| < 2^30, as two 16 x 16 products.
static inline int dmul15(int a, int b) { return dm16(a >> 15, b) + (dm16(a & 0x7fff, b) >> 15); }

// The amp, a GRU of DH units at 22,050. Its vector (DState::vec, Q14) is [h (DH), ONE, 0, X, V, ONE, 0]: ONE = 1.0,
// X this frame's input, V the volume (0..1). Each gate's sum is one dot product of Q12 weights (DAW) with it, Q26: the
// biases ride on ONE, the input and the volume on X and V. On the Blackfin damp.s does the same arithmetic (export.py
// writes both from one model; the self-test build compares them).
enum { DV_ONE = DH, DV_X = DH + 2, DV_V = DH + 3, DV_ONE2 = DH + 4, DV_LEN = DH + 6 };

static inline int dshl_sat(int a, int k) {           // a << k, held at the 32-bit ends (the Blackfin's (S) shift)
    if (a > (0x7fffffff >> k)) return 0x7fffffff;
    if (a < ((int)0x80000000 >> k)) return (int)0x80000000;
    return (int)((du32)a << k);
}
// A table read between the two nearest entries: s's top 11 bits pick the entry (from the middle), its next 15 the fraction.
static inline int dact(const ds16* mid, int s) {
    int i = s >> 21, f = (int)(((du32)s << 11) >> 17);
    int t0 = mid[i];
    return t0 + (dm16(mid[i + 1] - t0, f) >> 15);
}
static inline int dsum(const ds16* w, const ds16* v, int n) {
    int r = 0;
    for (int k = 0; k < n; ++k) r += w[k] * v[k];
    return r;
}

// One step: x Q15 in, the amp's sound Q15 out (the model's output plus the dry sound, its skip).
static inline int dstep(ds16* v, int x) {
    v[DV_X] = (ds16)(x >> 1);
    const ds16* w = DAW;
    ds16 hn[DH];
    for (int j = 0; j < DH; ++j) {
        int ar = dsum(w, v, DV_LEN); w += DV_LEN;
        int az = dsum(w, v, DV_LEN); w += DV_LEN;
        int ah = dsum(w, v, DH + 2); w += DH + 2;
        int ai = dsum(w, v + DV_X, 4); w += 4;
        int r = dact(DSIG + 1024, dshl_sat(ar, 1));                 // sigmoid on [-16, 16], Q15
        int z = dact(DSIG + 1024, dshl_sat(az, 1));
        int pre = ai + dm16(ah >> 15, r) + (dm16(ah & 0x7fff, r) >> 15);
        int n = dact(DTANH + 1024, dshl_sat(pre, 2)) >> 1;          // tanh on [-8, 8], Q14
        hn[j] = (ds16)(n + (dm16(z, v[j] - n) >> 15));
    }
    int y = dsum(w, hn, DH);
    for (int j = 0; j < DH; ++j) v[j] = hn[j];
    return (y >> 11) + x + DBO;
}

// What a block's values put in the vector: ONE twice and the volume, 3.0..10.0 (30..100) -> 0..1 in Q14.
static inline void dprep_vec(ds16* vec, int volume) {
    int v = ((volume - 30) * 14980) >> 6;      // 70 * 14980 / 64 = 16384.4
    vec[DV_ONE] = 16384; vec[DV_ONE + 1] = 0;
    vec[DV_V] = (ds16)(v < 0 ? 0 : v > 16384 ? 16384 : v);
    vec[DV_ONE2] = 16384; vec[DV_ONE2 + 1] = 0;
}
static inline void dprep(DState* s, int volume) { dprep_vec(s->vec, volume); }

#if defined(__bfin__) && !defined(DX_C_AMP)
extern "C" void deluxe_damp_block(ds16* vec, int* io) __asm__("deluxe_damp_block");
static inline void damp32(DState* s, int* x) { deluxe_damp_block(s->vec, x); }
#else
static inline void damp32(DState* s, int* x) { for (int m = 0; m < 32; ++m) x[m] = dstep(s->vec, x[m]); }
#endif

// The cab: 192 taps at 22,050 (Q14), x Q15 in and out. The input is written twice, so the last 192 frames always lie
// in one run, oldest first. A 32-bit load must be 4-byte aligned: when the run starts on an odd frame it is read from
// the frame before, with the taps that begin with a zero (DCAB_ODD).
static inline int dcab(DState* s, int x) {
    du32 at = s->cab_at;
    s->cab[at] = (ds16)x; s->cab[at + CAB_N] = (ds16)x;
    du32 first = at + 1;                                     // the oldest of the last 192 frames
    int acc = (first & 1u) ? ddot<CAB_N / 2 + 1>(DCAB_ODD, s->cab + first - 1)
                           : ddot<CAB_N / 2>(DCAB, s->cab + first);
    s->cab_at = at + 1 == (du32)CAB_N ? 0 : at + 1;
    return acc >> 14;
}

// The spring, at 22,050: x Q15 in, its wet sound Q15 out.
static inline int dspring(DState* s, int x) {
    // band-pass send (Q14 coefficients, direct form I)
    int y = (DBP_B0 * x + DBP_B1 * s->bp_x1 + DBP_B2 * s->bp_x2 - DBP_A1 * s->bp_y1 - DBP_A2 * s->bp_y2) >> 14;
    s->bp_x2 = s->bp_x1; s->bp_x1 = x; s->bp_y2 = s->bp_y1; s->bp_y1 = y = dsat16(y);
    // the chirp: 12 first-order allpasses, y = -g x + x1 + g y1, g = DAP_G (Q15)
    int v = y;
    for (int i = 0; i < 12; ++i) {
        int o = ((DAP_G * (s->ap[i] - v)) >> 15) + s->ap_in[i];
        s->ap_in[i] = v; s->ap[i] = o; v = o;
    }
    // two feedback delays, each with a darkening low-pass in its loop
    int a = s->line_a[s->at_a], bb = s->line_b[s->at_b];
    s->loop_a += ((a - s->loop_a) * DLOOP_K) >> 15;
    s->loop_b += ((bb - s->loop_b) * DLOOP_K) >> 15;
    s->line_a[s->at_a] = (short)dsat16(v + ((s->loop_a * DFB_A) >> 15));
    s->line_b[s->at_b] = (short)dsat16(v + ((s->loop_b * DFB_B) >> 15));
    s->at_a = s->at_a + 1 == (du32)LINE_A ? 0 : s->at_a + 1;
    s->at_b = s->at_b + 1 == (du32)LINE_B ? 0 : s->at_b + 1;
    // (12/11) the return's DC taken out: the loops' and allpasses' rounding down settles on a small constant even in
    // silence, which the vibrato turned into a faint pulse. sp_dc follows the return's mean over about 1,024 frames
    // (a 3.4 Hz high-pass): adding the whole difference each frame, its mean is the return's own, so none is left.
    const int r = (a + bb) >> 1;
    const int m = s->sp_dc >> 10;
    s->sp_dc += r - m;
    return r - m;
}

// A limiter, a block of n = 1 << shift frames at a time: its envelope rises at once to the block's peak and falls back
// about 1/64 a block (a time constant near 93 ms), and where it stands over DLIM_TOP (-0.9 dBFS) the block is brought
// down to it. The gain falls at once, the whole block at the new gain, so no frame passes the top; it rises back
// across the block. Under the top the gain is 1 and every frame is as it was. Then each frame held at full scale (k:
// the place counted in the test build). One division a block, by shifts (dudiv). (12/8: tubes clipped hard where a hot input or a
// boosted, clean amp went past full scale: a crackle.)
// n / d with no runtime (no pack offers the compiler's division routines: a division by a variable leaves the pack out)
static inline du32 dudiv(du32 n, du32 d) {
    du32 q = 0, r = 0;
    for (int i = 31; i >= 0; --i) {
        r = (r << 1) | ((n >> i) & 1u);
        if (r >= d) { r -= d; q |= 1u << i; }
    }
    return q;
}
static inline void dlimit(int* x, int shift, int peak, int* env_at, int* g_at, int k) {
    const int n = 1 << shift;
    int env = *env_at - (*env_at >> 6);
    if (peak > env) env = peak;
    *env_at = env;
    int g = env > DLIM_TOP ? (int)dudiv((du32)DLIM_TOP << 15, (du32)env) : 32768;
    int g0 = *g_at == 0 || g < *g_at ? g : *g_at;
    *g_at = g;
    if (g0 < 32768 || g < 32768) {
        for (int i = 0; i < n; ++i) {
            int gi = g0 + (((g - g0) * (i + 1)) >> shift);
            x[i] = dmul15(x[i], gi > 32767 ? 32767 : gi);
        }
    }
    for (int i = 0; i < n; ++i) x[i] = dsatc(k, x[i]);
}

// A frame of the input, its trim and the shelves: r Q1.31 in. With the bright cap (B), the treble shelf's high part
// (the input above about 1.8 kHz, one pole) added again, kb (Q12, <= 7447) of it. |x| < 1.04M out (3 x 32768 through
// the shelves' most and the bright cap's: |high| <= 2 x 98,304, kb high < 1.47e9).
template <bool B> static inline int din(DState* s, int r, int vlow, int gb, int gt, int kb) {
    int x = ((r >> 16) * DIN_GAIN) >> 12;                          // at most 3 x 32768
    if (vlow < 4096) x = (x * vlow) >> 12;
    if (!(DX_SKIP & 8)) {
        s->lp_bass += dmul15((x << 12) - s->lp_bass, DK_BASS);
        s->lp_treble += dmul15((x << 12) - s->lp_treble, DK_TREBLE);
        int low = s->lp_bass >> 12, high = x - (s->lp_treble >> 12);
        x += ((gb * low) >> 12) + ((gt * high) >> 12);
        if (B) x += (kb * high) >> 12;
    }
    return x;
}

struct DValues {
    int volume, treble, bass, reverb;   // volume 0..100 (0 to 10; the network's 3.0 to 10.0 is 30..100), the others 0..100
    int speed, depth, bright, sag;      // under shift: the vibrato's speed and intensity 0..100, bright 0 or 1, sag 0..100
};

// The vibrato (AB763: V5's phase-shift oscillator lights a neon in an LDR that shunts the signal after the reverb mix,
// before the phase inverter). Control rate, once a block (32 frames at 22,050: 689 a second).
// The oscillator's step a block for speed 0..100: 9^(speed / 100) Hz, 1.0 Hz at 0, 3.0 at 50, 9.0 at 100 (fast toward
// the top, like the audio-taper pot), times 2^32 / 689.0625.
static const du32 DTREM_INC[101] = {
    6233059u, 6371529u, 6513075u, 6657766u, 6805671u, 6956862u, 7111411u, 7269394u,
    7430887u, 7595967u, 7764715u, 7937211u, 8113539u, 8293785u, 8478035u, 8666378u,
    8858905u, 9055709u, 9256886u, 9462531u, 9672745u, 9887629u, 10107287u, 10331825u,
    10561350u, 10795975u, 11035812u, 11280977u, 11531589u, 11787768u, 12049638u, 12317326u,
    12590960u, 12870674u, 13156601u, 13448880u, 13747653u, 14053062u, 14365257u, 14684387u,
    15010607u, 15344074u, 15684949u, 16033396u, 16389585u, 16753686u, 17125876u, 17506335u,
    17895245u, 18292795u, 18699177u, 19114587u, 19539226u, 19973298u, 20417013u, 20870585u,
    21334234u, 21808183u, 22292660u, 22787901u, 23294144u, 23811633u, 24340618u, 24881355u,
    25434105u, 25999134u, 26576715u, 27167128u, 27770657u, 28387593u, 29018236u, 29662888u,
    30321861u, 30995474u, 31684051u, 32387925u, 33107436u, 33842932u, 34594766u, 35363303u,
    36148914u, 36951977u, 37772880u, 38612021u, 39469803u, 40346641u, 41242958u, 42159187u,
    43095771u, 44053161u, 45031820u, 46032221u, 47054846u, 48100189u, 49168754u, 50261058u,
    51377629u, 52519004u, 53685735u, 54878386u, 56097532u };
// The neon strikes when the oscillator passes 0.45 of its peak and goes out under 0.2 (it holds on at less than it
// takes to strike), its light (sine - 0.2) / 0.8: it comes on with a step and fades out. The LDR follows the light
// in about 4 ms (time constant) and lets go in about 35 ms. Intensity 100 cuts 97% (-30 dB) at full light.
enum { DNEON_ON = 14746, DNEON_OFF = 6554, DNEON_K = 40960, DLDR_UP = 9970, DLDR_DOWN = 1331, DTREM_DEPTH = 318 };
// The bright cap (the Twin's 120 pF across the volume pot's top): the input's high part above about 1.8 kHz (one
// pole: the treble shelf's own) added back, at most 1.818 times (DBRIGHT_MOST, Q12: +9 dB at the top) at volume 3.0
// and under, falling to none at 10.
enum { DBRIGHT_MOST = 7447 };
// Sag (the GZ34): the amp's output, its mean level a block followed with about 15 ms up and 200 ms back, cuts what
// goes into the amp in proportion, up to half (-6 dB) at sag 100 where the level reaches DSAG_FULL (int16 units).
enum { DSAG_UP = 3022, DSAG_DOWN = 237, DSAG_FULL = 3200, DSAG_K = (16384 * 4096 + 8 * DSAG_FULL) / (16 * DSAG_FULL) };

// One block: io holds 64 frames of Q1.31 audio, changed in place.
static void dblock(DState* s, int* io, const DValues* v, int fresh) {
    if (fresh) {                               // started anew: everything it remembers cleared, a word at a time
        int* p = (int*)s; for (du32 i = 0; i < (du32)(sizeof(DState) >> 2); ++i) p[i] = 0;
    }
    dprep(s, v->volume);
    const int vlow = v->volume >= 30 ? 4096 : DVOL_LOW[v->volume < 0 ? 0 : v->volume];   // under 3: the input comes down
    int gb = DSHELF_BASS[v->bass < 0 ? 0 : v->bass > 100 ? 100 : v->bass];      // Q12 gains
    int gt = DSHELF_TREBLE[v->treble < 0 ? 0 : v->treble > 100 ? 100 : v->treble];
    int rv = v->reverb < 0 ? 0 : v->reverb > 100 ? 100 : v->reverb;
    int wet = (rv * DREVERB_MOST) >> 7;                       // Q15, reverb 100 -> DREVERB_MOST * 100 / 128
    // the vibrato, a step a block: the oscillator (a sine in two products), the neon, the LDR, and this block's cut
    int ta0 = s->trem_att, ta1;
    {
        int sp = v->speed < 0 ? 0 : v->speed > 100 ? 100 : v->speed;
        int dp = v->depth < 0 ? 0 : v->depth > 100 ? 100 : v->depth;
        s->trem_phase += DTREM_INC[sp];
        int ph = (int)s->trem_phase >> 16;                       // -32768..32767: -pi..pi
        int ax = ph < 0 ? -ph : ph;
        int sn = (ph * (32768 - ax)) >> 13;                      // 4 x (1 - |x|), |sn| <= 32768
        sn += (7373 * (((sn * (sn < 0 ? -sn : sn)) >> 15) - sn)) >> 15;   // + 0.225 (y|y| - y): sin to 0.1%
        if (sn > DNEON_ON) s->trem_lit = 1; else if (sn < DNEON_OFF) s->trem_lit = 0;
        int lit = s->trem_lit ? ((sn - DNEON_OFF) * DNEON_K) >> 15 : 0;   // 0..32767
        int d = lit - s->trem_light;
        s->trem_light += (d * (d > 0 ? DLDR_UP : DLDR_DOWN)) >> 15;     // stays in 0..32767
        ta1 = (s->trem_light * (dp * DTREM_DEPTH)) >> 15;              // 0..31799
        s->trem_att = ta1;
    }
    const int tad = ta1 - ta0;
    // the bright cap's amount this block: t = (100 - volume) / 70 from volume 30, the boost (t (0.49 + 0.51 t)) about
    // even in dB; it moves across the block from where the last one ended
    int bk0 = s->bright_k, bk1 = 0;
    if (v->bright) {
        int t = (100 - (v->volume < 30 ? 30 : v->volume > 100 ? 100 : v->volume)) * 468;   // Q15, <= 32760
        int f = (t * (16056 + ((16712 * t) >> 15))) >> 15;
        bk1 = (f * DBRIGHT_MOST) >> 15;                          // Q12, <= 7447
    }
    s->bright_k = bk1;
    const int bkd = bk1 - bk0;
    // sag: this block's cut from the level followed so far, moving across the block from where the last one ended
    int sa0 = s->sag_att, sa1 = 0;
    {
        int sg = v->sag < 0 ? 0 : v->sag > 100 ? 100 : v->sag;
        int e = s->sag_env;                                      // Q4, >= 0
        int red = e >= 16 * DSAG_FULL ? 16384 : (e * DSAG_K) >> 12;   // half the input at DSAG_FULL
        sa1 = (red * (sg * 327)) >> 15;                          // <= 16334
    }
    s->sag_att = sa1;
    const int sad = sa1 - sa0;
    int x44[DFRAMES], y22[DHALF];
    // the input, its trim, and the shelves (din), nothing held yet: the trim's +9.5 dB and the shelves' boosts can take
    // a hot input past full scale, where holding it there clipped it hard (a crackle; 12/8). Then the input limiter.
    int peak = 0;
    if (!(bk0 | bk1)) {
        for (int i = 0; i < DFRAMES; ++i) {
            int x = dmost(din<false>(s, io[i], vlow, gb, gt, 0));
            x44[i] = x;
            int a = x < 0 ? -x : x;
            if (a > peak) peak = a;
        }
    } else {           // with the bright cap, its amount moving across the block
        for (int i = 0, bacc = 0; i < DFRAMES; ++i) {
            bacc += bkd;                                     // bkd (i + 1), |bacc| < 2^19
            int x = dmost(din<true>(s, io[i], vlow, gb, gt, bk0 + (bacc >> 6)));
            x44[i] = x;
            int a = x < 0 ? -x : x;
            if (a > peak) peak = a;
        }
    }
    dlimit(x44, 6, peak, &s->lim_env, &s->lim_g, 0);         // the input limiter (DLIM_TOP is inside what the network was trained on)
    // down to 22,050, the amp, the cab and the spring. The last DHB_LEN - 2 input frames and this block lie in one
    // run, so output m reads run[2m .. 2m + DHB_LEN - 1] with nothing moved.
    int run[DHB_LEN - 2 + DFRAMES];
    for (int k = 0; k < DHB_LEN - 2; ++k) run[k] = s->dec[k];
    for (int i = 0; i < DFRAMES; ++i) run[DHB_LEN - 2 + i] = x44[i];
    for (int k = 0; k < DHB_LEN - 2; ++k) s->dec[k] = run[DFRAMES + k];
    int x22[DHALF], opeak = 0, asum = 0;
    for (int m = 0; m < DHALF; ++m) {
        const int* d = run + 2 * m;                          // d[DHB_LEN - 1] is input frame 2m + 1 of the block
        int acc = DHB_MID * d[DHB_LEN / 2];
        for (int k = 0; k < DHB_HALF; ++k) acc += DHB[k] * (d[DHB_LEN / 2 - 1 - 2 * k] + d[DHB_LEN / 2 + 1 + 2 * k]);
        x22[m] = dsatc(1, acc >> 15);
    }
    if (sa0 | sa1)                                           // sag: the drive into the amp down by up to half
        for (int m = 0, acc = 0; m < DHALF; ++m) { acc += sad; x22[m] = dm16(x22[m], 32767 - sa0 - (acc >> 5)) >> 15; }
    if (!(DX_SKIP & 1)) damp32(s, x22);
    for (int m = 0; m < DHALF; ++m) {
        int a = x22[m];                                      // the amp's sound, its DC taken out (about 17 Hz)
        if (s->warm == 0) s->dc_x1 = a;                      // a fresh start: no step for the blocker to pass
        int dc = a - s->dc_x1 + ((s->dc_y1 * DDC_R) >> 15);
        s->dc_x1 = a; s->dc_y1 = dc;
        if (s->warm < 1024u) { dc = (dc * (int)s->warm) >> 10; ++s->warm; }   // the first 46 ms fade in, under the settling
        asum += dc < 0 ? -dc : dc;                           // for sag (|dc| < 2^18: asum < 2^23)
        int c = (DX_SKIP & 2) ? dc : dcab(s, dsatc(4, dc));
        // the body: about +2.5 dB from 80 to 300 Hz, the top above 4 kHz down 2 dB
        s->body_lo += dmul15((c << 12) - s->body_lo, DK_BODY_LO);
        s->body_hi += dmul15((c << 12) - s->body_hi, DK_BODY_HI);
        s->top += dmul15((c << 12) - s->top, DK_TOP);
        // (12/8: no longer held at full scale here, where a clean, loud amp's low notes clipped with the body's boost;
        // the output's own gain leaves room for them, and only the spring's send is held)
        c = c + ((DG_BODY * ((s->body_hi - s->body_lo) >> 12)) >> 12) - ((DG_TOP * (c - (s->top >> 12))) >> 12);
        c = c > 131071 ? 131071 : c < -131072 ? -131072 : c;
        int w = (DX_SKIP & 4) ? 0 : dspring(s, dsatc(2, c >> 1));   // the spring at half level, 6 dB of room, its return doubled
        int y = ((c * DOUT_GAIN) >> 12) + ((w * wet) >> 14);    // |y| < 81,920 + 52,429
        y22[m] = dmost(y);
        int ya = y < 0 ? -y : y;
        if (ya > opeak) opeak = ya;
    }
    if (ta0 | ta1) {   // the vibrato's LDR on the reverb's mix (a gain under 1: nothing grows past the hold), the peak anew
        opeak = 0;
        for (int m = 0, acc = 0; m < DHALF; ++m) {
            acc += tad;                                      // tad (m + 1), |acc| < 2^20
            int y = dmul15(y22[m], 32767 - ta0 - (acc >> 5));
            y22[m] = y;
            int ya = y < 0 ? -y : y;
            if (ya > opeak) opeak = ya;
        }
    }
    {   // sag follows the amp's mean level this block (Q4: asum / 32 * 16)
        int d = (asum >> 1) - s->sag_env;
        s->sag_env += dmul15(d, d > 0 ? DSAG_UP : DSAG_DOWN);
    }
    dlimit(y22, 5, opeak, &s->out_env, &s->out_g, 3);         // the output limiter
    // up to 44,100: zeros between the frames, then the half-band (twice its gain). The last 2K - 1 frames at 22,050
    // and this block's 32 lie in one run; with u = the run from frame m, the frame between two of them is the taps'
    // pairs around u[K - 1] and u[K], and the frame on one is u[K].
    int urun[2 * DHB_HALF - 1 + DHALF];
    for (int k = 0; k < 2 * DHB_HALF - 1; ++k) urun[k] = s->up[k];
    for (int m = 0; m < DHALF; ++m) urun[2 * DHB_HALF - 1 + m] = y22[m];
    for (int k = 0; k < 2 * DHB_HALF - 1; ++k) s->up[k] = urun[DHALF + k];
    for (int m = 0; m < DHALF; ++m) {
        const int* u = urun + m;
        int acc = 0;
        for (int k = 0; k < DHB_HALF; ++k) acc += DHB[k] * (u[DHB_HALF + k] + u[DHB_HALF - 1 - k]);
        io[2 * m] = dsat31(acc >> 14);
        io[2 * m + 1] = dsat31(u[DHB_HALF]);
    }
}
