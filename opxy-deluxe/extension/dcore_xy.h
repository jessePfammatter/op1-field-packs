// dcore_xy.h: written by tools/make_portable.py from the OP-1 deluxe pack's dcore.h; do not edit by hand.
// Only the C branches are kept (Open-XY extensions hold no assembly or #if); the arithmetic is the same.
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
enum { DX_SKIP = 0 };
#include "dweights.h"     // H, the weights and the tables, written by export.py

typedef unsigned int du32;
typedef short ds16;

// The sum of w[k] * x[k] over 2 * P int16s, both 4-byte aligned. On the Blackfin two multiply-adds an instruction, the
// next two pairs loading beside them, in the 40-bit accumulators (integer mode); on the Mac the same sum in C.
template <int P> static inline int ddot(const ds16* w, const ds16* x) {
    int r = 0;
    for (int k = 0; k < 2 * P; ++k) r += w[k] * x[k];
    return r;
}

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
    int dc_x1, dc_y1;                          // the DC blocker after the amp (its output transformer)
    du32 warm;                                 // frames since a fresh start, to 1024: the amp fades in
};

static inline int dsat16(int v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }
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

static inline void damp32(DState* s, int* x) { for (int m = 0; m < 32; ++m) x[m] = dstep(s->vec, x[m]); }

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
    return (a + bb) >> 1;
}

struct DValues { int volume, treble, bass, reverb; };   // volume 0..100 (0 to 10; the network's 3.0 to 10.0 is 30..100), the others 0..100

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
    int x44[DFRAMES], y22[DHALF];
    // the input, its trim, and the shelves
    for (int i = 0; i < DFRAMES; ++i) {
        int x = dsat16(((io[i] >> 16) * DIN_GAIN) >> 12);
        if (vlow < 4096) x = (x * vlow) >> 12;
        if (DX_SKIP & 8) { x44[i] = x; continue; }
        s->lp_bass += dmul15((x << 12) - s->lp_bass, DK_BASS);
        s->lp_treble += dmul15((x << 12) - s->lp_treble, DK_TREBLE);
        int low = s->lp_bass >> 12, high = x - (s->lp_treble >> 12);
        x44[i] = dsat16(x + ((gb * low) >> 12) + ((gt * high) >> 12));
    }
    // down to 22,050, the amp, the cab and the spring. The last DHB_LEN - 2 input frames and this block lie in one
    // run, so output m reads run[2m .. 2m + DHB_LEN - 1] with nothing moved.
    int run[DHB_LEN - 2 + DFRAMES];
    for (int k = 0; k < DHB_LEN - 2; ++k) run[k] = s->dec[k];
    for (int i = 0; i < DFRAMES; ++i) run[DHB_LEN - 2 + i] = x44[i];
    for (int k = 0; k < DHB_LEN - 2; ++k) s->dec[k] = run[DFRAMES + k];
    int x22[DHALF];
    for (int m = 0; m < DHALF; ++m) {
        const int* d = run + 2 * m;                          // d[DHB_LEN - 1] is input frame 2m + 1 of the block
        int acc = DHB_MID * d[DHB_LEN / 2];
        for (int k = 0; k < DHB_HALF; ++k) acc += DHB[k] * (d[DHB_LEN / 2 - 1 - 2 * k] + d[DHB_LEN / 2 + 1 + 2 * k]);
        x22[m] = dsat16(acc >> 15);
    }
    if (!(DX_SKIP & 1)) damp32(s, x22);
    for (int m = 0; m < DHALF; ++m) {
        int a = x22[m];                                      // the amp's sound, its DC taken out (about 17 Hz)
        if (s->warm == 0) s->dc_x1 = a;                      // a fresh start: no step for the blocker to pass
        int dc = a - s->dc_x1 + ((s->dc_y1 * DDC_R) >> 15);
        s->dc_x1 = a; s->dc_y1 = dc;
        if (s->warm < 1024u) { dc = (dc * (int)s->warm) >> 10; ++s->warm; }   // the first 46 ms fade in, under the settling
        int c = (DX_SKIP & 2) ? dc : dcab(s, dsat16(dc));
        // the body: about +2.5 dB from 80 to 300 Hz, the top above 4 kHz down 2 dB
        s->body_lo += dmul15((c << 12) - s->body_lo, DK_BODY_LO);
        s->body_hi += dmul15((c << 12) - s->body_hi, DK_BODY_HI);
        s->top += dmul15((c << 12) - s->top, DK_TOP);
        c = dsat16(c + ((DG_BODY * ((s->body_hi - s->body_lo) >> 12)) >> 12) - ((DG_TOP * (c - (s->top >> 12))) >> 12));
        int w = (DX_SKIP & 4) ? 0 : dspring(s, c);
        y22[m] = dsat16(((c * DOUT_GAIN) >> 12) + ((w * wet) >> 15));
    }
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
