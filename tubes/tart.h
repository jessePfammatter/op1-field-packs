// tart.h: the tubes page, in the unit's own palette on its black page. At the top, the four knobs as the unit draws
// its amp's (a disc in the knob's colour with a nose that points, a pale line on the nose, a black ring), each under a
// small label; turning one lights its label and shows its value large at the top right for a moment. Below, the nine
// tubes of a '65 Deluxe Reverb as they stand seen from the back (V1 on the right: four 12AX7s and two 12AT7s, two 6V6GTs,
// the GZ34 rectifier), the speaker, and under the chassis the circuit its vibrato channel runs through, stage by stage
// as the AB763 schematic has it (each tube one node): input, V2, the tone stack and volume, the reverb driver V3, the
// tank and the reverb pot into the mix, V4, the vibrato's V5 on its light-dependent resistor, the phase inverter V6
// (the normal channel's V1 joins it), the two 6V6s, the output transformer and the speaker; the GZ34 feeds the B+
// rail. The pots light in their knobs' colours while their knob is turned. 12/8: as real tubes do, the heaters glow
// orange and steady, warming up over about four seconds when tubes is switched on; what follows the playing is the
// blue glow of the 6V6s' glass, brighter the louder and harder they work, dying away over about a second. Switched
// off, everything goes dark and dim and the unit's own FX OFF pop-up stands over it.
// Painted from the frame function only, with op1f_paint_box and _mask; no float, no division.
#pragma once
#include "tart_masks.h"

#define TART_RGB(r, g, b) ((((unsigned)(r) & 0xf8u) << 8) | (((unsigned)(g) & 0xfcu) << 3) | (((unsigned)(b) & 0xffu) >> 3))

namespace tart {

enum : unsigned {
    BLACK = 0, LIGHTGREY = TART_RGB(0xcd, 0xd0, 0xc2), GREY = TART_RGB(0xa2, 0xa4, 0xa6), DARKGREY1 = TART_RGB(0x5b, 0x66, 0x70),
    DARKGREY2 = TART_RGB(0x37, 0x3d, 0x42), OFFGREY = TART_RGB(0x1e, 0x25, 0x2b),
    BLUE = TART_RGB(0x3c, 0x60, 0x87), DARKBLUE = TART_RGB(0x2b, 0x42, 0x61), BROWN = TART_RGB(0x8a, 0x65, 0x3c),
    DARKUMBER = TART_RGB(0x3f, 0x39, 0x33), UMBER = TART_RGB(0x5e, 0x55, 0x4b), RED = TART_RGB(0xe5, 0x28, 0x17),
    LIGHTRED = TART_RGB(0xff, 0x37, 0x10), DARKRED = TART_RGB(0x9e, 0x17, 0x10),
    PURPLE = TART_RGB(0x52, 0x2c, 0x4a), WHITE_HOT = TART_RGB(0xff, 0xd2, 0xa0),
    ORANGE = TART_RGB(0xff, 0x7a, 0x1e), BLUE_GLOW = TART_RGB(0x5a, 0x6e, 0xff), LIGHTBLUE = TART_RGB(0x4c, 0x7d, 0xa8),
    LIGHTBROWN = TART_RGB(0xad, 0x89, 0x59),
    // The word is neon's light (12/9): one of the OP-1 Field's own pinks; WORD_HALO is left over from the glass
    // version, unused.
    WORD_HALO = TART_RGB(0x33, 0x1c, 0x29), WORD_GAS = TART_RGB(0xff, 0x83, 0x80),
};

static const unsigned KNOB_ON[4] = { BLUE, BROWN, GREY, RED };
static const unsigned KNOB_OFF[4] = { DARKBLUE, DARKUMBER, DARKGREY2, DARKRED };
static const unsigned KNOB_LIT[4] = { LIGHTBLUE, LIGHTBROWN, LIGHTGREY, LIGHTRED };

static inline void lay(void* canvas, const TMask& m, int x, int y, unsigned colour) {
    op1f_paint_mask(canvas, m.x + x, m.y + y, m.w, m.h, m.d, m.w, colour);
}

// A mask laid at `b` of 256 strength.
static inline void lay_some(void* canvas, const TMask& m, int x, int y, int b, unsigned colour) {
    static unsigned char t[TT_SCRATCH];
    const int n = m.w * m.h;
    if (n > TT_SCRATCH) return;
    for (int i = 0; i < n; ++i) { int v = (m.d[i] * b) >> 8; t[i] = (unsigned char)(v > 255 ? 255 : v); }
    op1f_paint_mask(canvas, m.x + x, m.y + y, m.w, m.h, t, m.w, colour);
}

// ---------------------------------------------------------------- the knobs
// Drawn here, not stored: each turn of a knob draws its pointing parts anew (the nose and its line turn about the
// middle), then they are kept until it turns again. In sixteenths of a pixel: the disc's radius 12, the black ring
// round 7.2 and 4 wide, the nose's tip 16.2 out, its sides meeting the disc, the line from 15 to 6.4 out, 2.6 wide.
enum { KN = 2 * TK_BOX + 1, KN2 = KN * KN };
static unsigned char knob_body[4][KN2], knob_ring[KN2], knob_line[4][KN2];
static int knob_drawn[4] = { -2, -2, -2, -2 };

static inline int isqrt(int n) {
    int r = 0, bit = 1 << 18;
    while (bit > n) bit >>= 2;
    while (bit) { if (n >= r + bit) { n -= r + bit; r = (r >> 1) + bit; } else r >>= 1; bit >>= 2; }
    return r;
}
static inline int edge(int d) { d += 8; return d < 0 ? 0 : d > 16 ? 16 : d; }   // a distance in sixteenths to a cover, 0 to 16
static inline unsigned char cover(int c) { return (unsigned char)(c >= 16 ? 255 : c * 16); }
static inline int least(int a, int b) { return a < b ? a : b; }

static void draw_knob(int k, int v) {
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    if (knob_drawn[k] == v) return;
    const int ux = tk_dir[2 * v], uy = tk_dir[2 * v + 1];
    const bool ring = knob_drawn[0] == -2 && k == 0;
    for (int j = 0; j < KN; ++j) for (int i = 0; i < KN; ++i) {
        const int X = (i - TK_BOX) * 16, Y = (j - TK_BOX) * 16;
        const int r = isqrt(X * X + Y * Y);
        const int qx = -((X * ux + Y * uy) >> 12);               // along the pointer, in the nose's frame (it points to -x)
        int qy = (Y * ux - X * uy) >> 12; if (qy < 0) qy = -qy;   // across it
        const int disc = edge(192 - r);
        // The nose: inside its side (through the tip (-16.2, 0) and (-7.8, 8.6)) and on the tip's side of x = -5.
        const int side = (733 * (qx + 259) - 716 * qy) >> 10;    // the side's normal (0.7155, -0.6989), times 1024
        const int nose = least(edge(side), edge(-80 - qx));
        const int body = disc > nose ? disc : nose;
        knob_body[k][j * KN + i] = cover(body);
        if (ring) { int d = r - 115; if (d < 0) d = -d; knob_ring[j * KN + i] = cover(least(edge(32 - d), disc)); }
        knob_line[k][j * KN + i] = cover(least(least(edge(21 - qy), edge(qx + 240)), edge(-102 - qx)));
    }
    knob_drawn[k] = v;
}

static inline void knob(void* canvas, int k, int v, unsigned colour, unsigned line) {
    draw_knob(k, v);
    const int x = tk_x[k] - TK_BOX, y = TK_Y - TK_BOX;
    op1f_paint_mask(canvas, x, y, KN, KN, knob_body[k], KN, colour);
    op1f_paint_mask(canvas, x, y, KN, KN, knob_ring, KN, BLACK);
    op1f_paint_mask(canvas, x, y, KN, KN, knob_line[k], KN, line);
}

// The value large, "n.n", its right edge at TD_RIGHT.
static inline void big_value(void* canvas, int v, unsigned colour) {
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    int d[4], n = 0, tens = 0, ones = 0;
    while (v >= 100) { v -= 100; ++tens; }
    while (v >= 10) { v -= 10; ++ones; }
    if (tens) d[n++] = tens;
    d[n++] = ones; d[n++] = 10; d[n++] = v;
    int x = TD_RIGHT;
    for (int i = n - 1; i >= 0; --i) {
        x -= td_w[d[i]];
        op1f_paint_mask(canvas, x, TD_TOP, td_w[d[i]], TD_H, td_d[d[i]], td_w[d[i]], colour);
    }
}

// ---------------------------------------------------------------- the tubes
// The heaters' light: the warmth `w` (0 cold to 256 warm) times each kind's own brightness (the small tubes' heaters
// glow least, the GZ34's most), as a halo round the glass, the glow round where the heater shows and its bright core.
static unsigned seed = 12345u;   // unused since 12/8 (the heaters do not flicker); the preview tool still sets it
static const int HEATER[3] = { 240, 250, 256 };   // 12AX7/12AT7, 6V6GT, GZ34
static inline void tube_still(void* canvas, int k, bool off) {
    const int kind = tube_kind[k], x = tube_x[k], y = tube_top[kind];
    lay(canvas, *tt_body[kind], x, y, BLACK);
    lay(canvas, *tt_plate[kind], x, y, off ? OFFGREY : DARKGREY2);
    lay(canvas, *tt_wire[kind], x, y, off ? DARKGREY2 : DARKGREY1);
    lay(canvas, *tt_light[kind], x, y, off ? DARKGREY1 : GREY);
    lay(canvas, *tt_base[kind], x, y, off ? OFFGREY : DARKUMBER);
    lay(canvas, *tt_rim[kind], x, y, off ? DARKUMBER : UMBER);
    lay(canvas, *tt_glass[kind], x, y, off ? DARKGREY2 : GREY);
    lay(canvas, *tt_getter[kind], x, y, off ? DARKGREY2 : GREY);
    if (!off) lay(canvas, *tt_high[kind], x, y, LIGHTGREY);
}

// The heaters' own steady light, dim: what every tube shows warm and idle (into the kept picture once warm).
static inline void heaters_lit(void* canvas, int w) {
    if (w <= 0) return;
    for (int k = 0; k < TUBES; ++k) {
        const int kind = tube_kind[k], x = tube_x[k], y = tube_top[kind];
        const int b = (w * HEATER[kind]) >> 8;
        lay_some(canvas, *tg_halo[kind], x, y, (b * 90) >> 8, ORANGE);
        lay_some(canvas, *tg_inner[kind], x, y, (b * 70) >> 8, ORANGE);
        lay_some(canvas, *tg_heat[kind], x, y, (b * 200) >> 8, ORANGE);
        lay_some(canvas, *tg_spot[kind], x, y, (b * 120) >> 8, WHITE_HOT);
    }
}

// lay_some with the scaled mask kept: `slot` names one of GLOW_SLOTS buffers that hold the mask last scaled for it, by a
// brightness rounded to 8 steps of 256, so a frame whose tube glows as it did only paints (12/8: the glow every frame
// for nine tubes cost about 3 ms a frame unkept).
enum { GLOW_SLOTS = 2 * 9 };   // two for each tube
static inline void lay_kept(void* canvas, int slot, const TMask& m, int x, int y, int b, unsigned colour) {
    static unsigned char t[GLOW_SLOTS][TT_SCRATCH];
    static int as[GLOW_SLOTS];
    const int n = m.w * m.h;
    if (n > TT_SCRATCH || slot < 0 || slot >= GLOW_SLOTS) return;
    b = (b + 4) & ~7;
    if (b <= 0) return;
    if (as[slot] != b) {
        as[slot] = b;
        for (int i = 0; i < n; ++i) { int v = (m.d[i] * b) >> 8; t[slot][i] = (unsigned char)(v > 255 ? 255 : v); }
    }
    op1f_paint_mask(canvas, m.x + x, m.y + y, m.w, m.h, t[slot], m.w, colour);
}

// What each tube does, lighting it from inside as it works (12/8, Jesse: "we shouldn't have a fixed glow on all the
// tubes"; the glow "from within them"): `a` 0 to 256 for each tube, over the heaters' steady light.
static inline void tube_glow(void* canvas, int k, int a) {
    if (a <= 4) return;
    const int kind = tube_kind[k], x = tube_x[k], y = tube_top[kind];
    // painting is what costs (about 0.2 ms a layer a tube): the light inside the glass, and the heater's bright core
    // only past half way; the faint spill outside the glass and the heater's own glow stand in the kept picture
    lay_kept(canvas, 2 * k, *tg_inner[kind], x, y, (a * 340) >> 8, ORANGE);
    if (a > 128) lay_kept(canvas, 2 * k + 1, *tg_spot[kind], x, y, ((a - 128) * 440) >> 8, WHITE_HOT);   // hot core: hard at work only
}

// Each tube's work, followed: rising at once, fading over about a second (the reverb's tubes, as the tank rings, two).
// The tubes by their place in tube_x: V1 (the normal channel, not played) to V9 (the GZ34).
enum { V1 = 0, V2, V3, V4, V5, V6, V7, V8, V9 };
static int work[TUBES];
static inline void follow(int k, int target, int fall) {
    target = target < 0 ? 0 : target > 256 ? 256 : target;
    int a = work[k] - fall;
    work[k] = a < target ? target : a < 0 ? 0 : a;
}
// `drive` the input against breakup (0 to 256), `loud` the output (0 to 255), `reverb` 0 to 100, `trem` the tremolo
// lamp (0 to 32767, 0 at depth 0)
static inline void tubes_work(void* canvas, int drive, int loud, int reverb, int trem, int w) {
    const int wet = (drive * (reverb < 0 ? 0 : reverb) * 41) >> 12;   // about drive x reverb / 100
    follow(V1, 0, 4);                                    // the normal channel: nothing plays through it
    follow(V2, drive, 4);                                // the vibrato channel's preamp
    follow(V3, wet, 2);                                  // the reverb driver, into the tank
    follow(V4, (drive + wet) >> 1, 2);                   // the reverb's recovery and the mixer
    follow(V5, trem >> 7, 6);                            // the tremolo's oscillator, pulsing
    follow(V6, loud, 4);                                 // the phase inverter
    follow(V7, loud, 4);                                 // the 6V6s (and their blue)
    follow(V8, loud, 4);
    follow(V9, (loud * 3) >> 2, 2);                      // the GZ34: the current the amp draws, slower
    for (int k = 0; k < TUBES; ++k) tube_glow(canvas, k, (work[k] * w) >> 8);
}

// The 6V6s' blue glow, `blue` 0 to 640 (past 255 its faint edges come up too), with a blue halo round the glass.
static inline void power_blue(void* canvas, int blue) {
    if (blue <= 0) return;
    for (int k = 0; k < TUBES; ++k)
        if (tube_kind[k] == 1) {
            lay_some(canvas, tgp_halo, tube_x[k], tube_top[1], blue >> 2, BLUE_GLOW);
            lay_some(canvas, tgp_blue, tube_x[k], tube_top[1], blue, BLUE_GLOW);
        }
}

// ---------------------------------------------------------------- the page
// Everything under the band that does not move (the circuit, the speaker, the word, the tubes) is drawn once, copied out of the picture and put back whole every frame; then the band (labels, knobs,
// the value), the pots and the blue glow are drawn over it. While the heaters warm up their light is drawn every frame
// over a cold picture; once warm it is drawn into the kept picture once and costs nothing more.
// The band at the top (the labels, the top of the knobs, the big value) is cleared every frame; nothing still stands
// in it (cheaper than putting it back from the kept picture). From y 44 the speaker's top stands beside the knobs (12/8),
// so the kept picture starts there. WARM_FRAMES is about 4.3 s at the page's 60 frames a second.
enum { BAND = 44, KEPT_H = 216 - BAND, WARM_FRAMES = 256 };
static unsigned short kept[480 * KEPT_H];
static int kept_as = -1;   // what `kept` holds: -1 nothing, 0 on and warm, 1 off, 2 on and cold
static int warm = -1;      // frames the heaters have been warming, to WARM_FRAMES; -1 before the first frame

// The word's light: tc_gas (about 70% on its centre line, fading out just past the tube) laid GAS_GAIN/256 as
// strong, capped at full. In still() only, once.
enum { GAS_GAIN = 352 };
static inline void gas(void* canvas) {
    static unsigned char t[6600];
    const TMask& m = tc_gas;
    const int n = m.w * m.h;
    if (n > (int)sizeof t) return;
    for (int i = 0; i < n; ++i) { int v = (m.d[i] * GAS_GAIN) >> 8; t[i] = (unsigned char)(v > 255 ? 255 : v); }
    op1f_paint_mask(canvas, m.x, m.y, m.w, m.h, t, m.w, WORD_GAS);
}

static inline void still(void* canvas, bool off) {
    op1f_paint_box(canvas, 0, 0, 480, 216, BLACK);
    lay(canvas, tc_chassis, 0, 0, off ? OFFGREY : DARKGREY2);
    lay(canvas, tc_wire, 0, 0, off ? DARKGREY2 : DARKGREY1);
    lay(canvas, tc_parts, 0, 0, off ? DARKGREY1 : GREY);
    lay(canvas, tc_dots, 0, 0, off ? DARKGREY2 : GREY);
    lay(canvas, tc_pads, 0, 0, off ? DARKGREY1 : LIGHTGREY);
    lay(canvas, tc_spk_fill, 0, 0, off ? OFFGREY : DARKGREY2);
    lay(canvas, tc_spk, 0, 0, off ? DARKGREY2 : GREY);
    if (!off) lay(canvas, tc_spk_glint, 0, 0, LIGHTGREY);       // the light on the dust cap (the fill carries the ribs,
                                                                // the magnet's ring and the cone's sheen, 12/9)
    if (off) lay(canvas, tc_word, 0, 0, OFFGREY);              // the word: neon's light alone, no glass drawn (12/9),
    else gas(canvas);                                           // unlit when off; hairline walls in a dim grey-blue,
    lay(canvas, tc_rim, 0, 0, off ? DARKGREY2 : DARKGREY1);     // which make the light inside read brighter
    lay(canvas, tc_lamp, 0, 0, off ? DARKGREY1 : GREY);        // the tremolo's neon lamp; the cone is drawn every frame
    for (int k = 0; k < TUBES; ++k) tube_still(canvas, k, off);
}

// The unit's FX OFF pop-up, over everything: drawn every frame while off, since the knobs drawn every frame stand
// under it.
static inline void popup(void* canvas) {
    lay(canvas, tp_frame, 0, 0, LIGHTGREY);
    lay(canvas, tp_square, 0, 0, PURPLE);
    lay(canvas, tp_disc, 0, 0, LIGHTGREY);
    lay(canvas, tp_icon, 0, 0, PURPLE);
    lay(canvas, tp_panel, 0, 0, BLACK);
    lay(canvas, tp_text, 0, 0, LIGHTGREY);
}

// The speaker's cone moves with the sound: quiet, at rest; louder, out and in on turn frames, further the louder (a
// 12AX7's worth of drama, not a measurement), the dust cap lit on the loudest. `level`: the output's peak this frame,
// about 16 x log2 (240 full scale).
static unsigned tick;
static inline void cone(void* canvas, bool off, int level) {
    static const TMask* const RING1[3] = { &tc_spk_cone1_0, &tc_spk_cone1_1, &tc_spk_cone1_2 };
    static const TMask* const RING2[3] = { &tc_spk_cone2_0, &tc_spk_cone2_1, &tc_spk_cone2_2 };
    static const TMask* const CAP[3] = { &tc_spk_cap_0, &tc_spk_cap_1, &tc_spk_cap_2 };
    int a = off ? 0 : (level - 176) >> 4;                       // -24 dBFS nothing, then a step every 6 dB
    if (a < 0) a = 0;
    const bool out = (++tick & 1u) != 0;
    const int ring = a == 0 ? 1 : out ? 2 : a >= 2 ? 0 : 1;
    const int cap = a == 0 ? 1 : out ? 2 : 1;                   // the cap's fill does not shrink: it only pushes out
    const unsigned grey = off ? DARKGREY2 : GREY;
    lay(canvas, *RING1[ring], 0, 0, grey);
    lay(canvas, *RING2[ring], 0, 0, grey);
    lay(canvas, *CAP[cap], 0, 0, !off && out && a >= 3 ? LIGHTGREY : grey);
}

// The tremolo's lamp: `light` 0 to 32767, its neon's orange and the glow round it.
static inline void neon(void* canvas, int light) {
    if (light <= 0) return;
    const int b = light >> 6;                                   // 0 to 511
    lay_some(canvas, tc_lamp_glow, 0, 0, b, ORANGE);
    lay_some(canvas, tc_lamp, 0, 0, b > 255 ? 255 : b, ORANGE);
}

// `values`: the four values in tenths, -1 where not known; `more`: the four under shift (speed, depth, bright 0 or
// 100, sag); `shift`: shift held, the knobs show `more`; `off`: switched off; `loud`: how loud it plays, 0 to 255;
// `heat`: the drive against breakup; `turned`: the knob turned last while the page was up, 0 to 3 or under shift 4 to
// 7, -1 for none (its label lit, a pot of the four in the circuit lit, and its value shown large; bright's none);
// `light`: the tremolo lamp, 0 to 32767; `level`: the output's peak this frame for the cone.
static inline void paint(void* canvas, const int* values, const int* more, bool shift, bool off, int loud, int heat,
                         int turned, int light, int level, int warmth = -1) {
    if (warmth >= 0) warm = off ? 0 : warmth > WARM_FRAMES ? WARM_FRAMES : warmth;   // the sound's own warm-up (12/11)
    else {
        if (warm < 0) warm = off ? 0 : WARM_FRAMES;            // first seen on: already warm; switched on later: warming
        if (off) warm = 0;
        else if (warm < WARM_FRAMES) ++warm;
    }
    const int as = off ? 1 : warm < WARM_FRAMES ? 2 : 0;
    if (kept_as != as) {
        still(canvas, off);
        if (as == 0) heaters_lit(canvas, 256);
        kept_as = op1f_paint_copy(canvas, 0, BAND, 480, KEPT_H, kept, 480) ? as : -1;
    } else {
        op1f_paint_block(canvas, 0, BAND, 480, KEPT_H, kept, 480, -1);
    }
    if (as == 2) heaters_lit(canvas, (warm * warm) >> 8);       // slow at first, as a heater warms
    {   // each tube's work, once its heater is nearly warm (a cold cathode passes no current)
        int drive = ((heat + 160) * 21) >> 4;            // -20 dB from breakup nothing, past it full
        const int w = off ? 0 : warm >= WARM_FRAMES ? 256 : warm > 192 ? (warm - 192) << 2 : 0;
        tubes_work(canvas, off ? 0 : drive, off ? 0 : loud, values[3], off ? 0 : light, w);
    }
    op1f_paint_box(canvas, 0, 0, 480, BAND, BLACK);
    cone(canvas, off, level);
    neon(canvas, light);
    static const TMask* const LABEL[4] = { &tl_0, &tl_1, &tl_2, &tl_3 };
    static const TMask* const SHIFTED[4] = { &ts_0, &ts_1, &ts_2, &ts_3 };
    static const TMask* const POT[4] = { &tc_pot0, &tc_pot1, &tc_pot2, &tc_pot3 };
    const int base = shift ? 4 : 0;
    for (int k = 0; k < 4; ++k) {
        lay(canvas, shift ? *SHIFTED[k] : *LABEL[k], 0, 0, off ? DARKGREY2 : k + base == turned ? LIGHTGREY : DARKGREY1);
        const unsigned colour = off ? KNOB_OFF[k] : KNOB_ON[k];
        const unsigned line = k == 2 ? BLACK : off ? DARKGREY1 : LIGHTGREY;
        const int v = shift ? more[k] : values[k];
        knob(canvas, k, v < 0 ? 0 : v, colour, line);
        lay(canvas, *POT[k], 0, 0, off ? KNOB_OFF[k] : k == turned ? KNOB_LIT[k] : KNOB_ON[k]);
    }
    if (off) popup(canvas);
    if (!off && turned >= 0 && turned < 4 && values[turned] >= 0) big_value(canvas, values[turned], LIGHTGREY);
    if (!off && turned >= 4 && turned != 6) big_value(canvas, more[turned - 4], LIGHTGREY);
    if (!off) {
        // the 6V6s' blue: how loud they play, more as they are driven toward breakup (heat from -20 dB to +4 dB of it
        // doubles it), and only as warm as their heaters
        int h = (heat + 160) >> 1;
        h = h < 0 ? 0 : h > 96 ? 96 : h;
        int blue = (loud * (320 + h)) >> 7;
        blue = blue > 640 ? 640 : blue;
        // none till the heaters are nearly warm (the cathodes pass no current cold), then coming in over the last quarter
        if (warm < WARM_FRAMES) blue = warm > 192 ? (blue * (warm - 192)) >> 6 : 0;
        power_blue(canvas, blue);
    }
}

}   // namespace tart
