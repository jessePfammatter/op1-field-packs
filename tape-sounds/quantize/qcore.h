// qcore.h: the quantize pack's sound work, in whole numbers only (no float, no division operator, no 64-bit
// multiply), so that the same code runs in the pack on the OP-1 (Blackfin, no runtime linked) and in the Mac test
// harness (qcore_test.cpp), which checks it against the Mac prototype (quantize/quantize.py, detect_b.py).
//
// A job quantizes one lifted track in place, in the clipboard's raw partition: frames of two 32-bit words (Q31, left
// then right), frame i at byte 8 x i. It goes through phases, each step doing at most `budget` reads or writes of a
// piece (512 frames, 4 KiB) and a bounded amount of sums, so that the pack spreads it over its frame calls:
//   ENERGY  read the clip once; for every hop of 64 frames, how much louder the 12 ms after it are than the 12 ms
//           before it (2 ms apart), as a base-2 log in 1/1024ths (detect_b.py's level jump)
//   PEAKS   the candidates: hops of at least 6 dB jump, the best within 45 ms (detect_b.py)
//   REFINE  each candidate's attack: read the frames around it, the 1 ms level's foot (20 % of its rise), kept when
//           the 12 ms after are still 6 dB over the 12 ms before and 45 ms after the last hit kept (quantize.py)
//   GRID    the grid's place: the phase (within a step) that puts the hits nearest their grid lines in all; then
//           each hit's move toward its line by the strength, kept in order and never more than CAP frames
//   RENDER  the clip rewritten slice by slice (quantize.py's quantize()): a slice from just before a hit (4 ms) to
//           just before the next, put at its hit's new place, faded in over those 4 ms and crossing the next slice's
//           fade. The original frames are kept in a ring of RING frames, read ahead of where the output is written,
//           so the clip can be written over in place
#pragma once

typedef unsigned int u32;
typedef int i32;
typedef unsigned long long u64;
typedef short i16;
typedef unsigned short u16;

namespace qc {

enum {
    HOP = 64,                 // frames a hop of the level-jump search
    W12 = 529,                // 12 ms: the windows before and after a hit
    G2 = 88,                  // 2 ms: the gap between them
    ENV_W = 44,               // 1 ms: the level for the attack search
    LO_SPAN = 1323,           // 30 ms: the attack is searched this far before a candidate
    HI_SPAN = 661,            // 15 ms: and this far after it
    GAP = 1985,               // a hit is kept when it is at least this far after the last one (45 ms)
    PEAK_GAP_HOPS = 31,       // 45 ms in hops
    PRE = 176,                // 4 ms: each slice starts this long before its hit; slices cross over this long
    RISE_Q10 = 2041,          // 6 dB as a base-2 log in 1/1024ths (10^0.6 = 3.98)
    FLOOR_Q10 = 6908,         // -70 dBFS mean square (1e-7) in the units of a 16-bit mono's square, log2 x 1024
    PIECE_FRAMES = 512,       // a read or a write: 4 KiB
    PIECE_BYTES = 4096,
    CUM = 2048,               // the running sums kept for the level-jump search (a power of two)
    RING = 131072,            // frames of the original kept around the place being written (a power of two)
    CAP = 32768,              // the most a hit moves (frames): the ring holds CAP + PRE behind and ahead
    REFINE_FRAMES = 4096,     // the frames read around a candidate
    REFINE_BACK = 2048,       //   from this far before it
};

static const u16 LG[256] = {
    0,6,11,17,23,29,34,40,45,51,57,62,68,73,79,84,90,95,100,106,111,116,122,127,132,138,143,148,153,159,164,169,174,179,
    184,189,194,199,204,209,214,219,224,229,234,239,244,249,254,259,264,268,273,278,283,288,292,297,302,306,311,316,320,
    325,330,334,339,343,348,353,357,362,366,371,375,380,384,388,393,397,402,406,411,415,419,424,428,432,436,441,445,449,
    454,458,462,466,470,475,479,483,487,491,495,500,504,508,512,516,520,524,528,532,536,540,544,548,552,556,560,564,568,
    572,576,580,584,587,591,595,599,603,607,610,614,618,622,626,629,633,637,641,644,648,652,656,659,663,667,670,674,678,
    681,685,689,692,696,699,703,707,710,714,717,721,724,728,731,735,738,742,745,749,752,756,759,763,766,770,773,776,780,
    783,787,790,793,797,800,803,807,810,813,817,820,823,827,830,833,837,840,843,846,850,853,856,859,863,866,869,872,875,
    879,882,885,888,891,894,898,901,904,907,910,913,916,919,922,926,929,932,935,938,941,944,947,950,953,956,959,962,965,
    968,971,974,977,980,983,986,989,992,995,998,1001,1004,1007,1010,1012,1015,1018,1021};

// ---------------------------------------------------------------- arithmetic without a runtime

static inline u32 udiv(u32 n, u32 d) {
    if (!d) return 0;
    u32 q = 0, r = 0;
    for (int i = 31; i >= 0; --i) {
        r = (r << 1) | ((n >> i) & 1u);
        if (r >= d) { r -= d; q |= 1u << i; }
    }
    return q;
}

static inline int msb32(u32 v) {        // the highest bit set; v not 0
    int b = 0;
    if (v >> 16) { v >>= 16; b += 16; }
    if (v >> 8) { v >>= 8; b += 8; }
    if (v >> 4) { v >>= 4; b += 4; }
    if (v >> 2) { v >>= 2; b += 2; }
    if (v >> 1) { b += 1; }
    return b;
}

// log2(x) x 1024 (0 for 0 and 1): the highest bit and the next 8 through the table.
static inline i32 lg(u64 x) {
    u32 hi = (u32)(x >> 32), lo = (u32)x;
    if (!hi && lo < 2) return 0;
    int b;
    u32 m;
    if (hi) {
        b = 32 + msb32(hi);
        if (b >= 40) m = (hi >> (b - 40)) & 255u;
        else m = ((hi << (40 - b)) | (lo >> (b - 8))) & 255u;
    } else {
        b = msb32(lo);
        m = b >= 8 ? (lo >> (b - 8)) & 255u : (lo << (8 - b)) & 255u;
    }
    return b * 1024 + LG[m];
}

static inline i32 sat_add(i32 a, i32 b) {
    u32 s = (u32)a + (u32)b;
    if (((a ^ (i32)s) & (b ^ (i32)s)) < 0) return a < 0 ? (i32)0x80000000 : 0x7fffffff;
    return (i32)s;
}

// a x r / 32768 for r 0 to 32768 (a Q31 sample, r a Q15 gain), without a 64-bit product.
static inline i32 mul_q15(i32 a, u32 r) {
    i32 hi = a >> 16;                    // -32768 .. 32767
    u32 lo = (u32)a & 0xffffu;
    return (i32)((u32)(hi * (i32)r) << 1) + (i32)((lo * r) >> 15);
}

static inline i32 mono(const i32* f) { return (f[0] >> 1) + (f[1] >> 1); }

// ---------------------------------------------------------------- the job

enum Phase { ENERGY, PEAKS, REFINE, GRID, RENDER, DONE, FAILED };

// The reads and writes: byte offset in the clip's partition, bytes (a multiple of 512), the frames. Answer < 0 on
// failure.
typedef i32 (*IoFn)(void* ctx, u32 offset, u32 bytes, i32* frames);

struct Job {
    // set by the caller
    u32 frames;               // the clip's length
    u32 step_q8;              // the grid step, frames x 256
    u32 strength;             // 0 to 100
    u32 phase_given;          // not 0: phase_q8 is the grid's place (from where the lift began on the tape); else the
                              // hits' own (the place within a step that puts them nearest the lines in all)
    u32 phase_q8;             // the grid's place within a step, frames x 256 from the clip's start
    IoFn read, write;
    void* ctx;
    i16* jump;                // a hop each: the level jump, log2 x 1024 (0 below the floor)
    u32 jump_room;            // hops
    i32* hit;                 // hits (frames), then their moved places in `moved`
    i32* moved;
    u32 hit_room;
    i32* ring;                // RING frames of two words
    i32* refine;              // REFINE_FRAMES frames of two words
    i32* piece;               // PIECE_FRAMES frames of two words: the output being written

    // state
    Phase phase;
    u32 pos;                  // ENERGY: the next frame to read; RENDER: the next output frame to write
    u32 hops;
    u64 cum[CUM];             // ENERGY: the sum of the 16-bit mono's squares before frame x, at x & (CUM - 1)
    u32 cand;                 // PEAKS: the hop at hand; REFINE: the candidate at hand
    u32 count;                // candidates, then hits
    u32 hits;
    u32 ahead;                // RENDER: the original frames read into the ring, up to here
    u32 slice;                // RENDER: the first slice that may still reach the output
    u32 moved_hits;           // hits that moved at least a frame
    u32 dropped;              // hits left in place: too far to move, or a line past the clip's ends
    u32 ops;                  // reads and writes so far
    const char* why;          // FAILED: what
    u32 absum[LO_SPAN + HI_SPAN + 48];   // REFINE: the attack search's sums (absum[x]: before frame lo - 22 + x)
    u32 env[LO_SPAN + HI_SPAN + 2];      //   and its 1 ms level
};

static inline void begin(Job* j) {
    j->phase = ENERGY;
    j->pos = 0;
    j->hops = (j->frames + HOP - 1) / HOP;   // HOP is a power of two: a shift
    j->cum[0] = 0;
    j->cand = j->count = j->hits = j->ahead = j->slice = j->moved_hits = j->dropped = j->ops = 0;
    j->why = 0;
    if (j->hops > j->jump_room) { j->phase = FAILED; j->why = "the clip is too long"; }
}

static inline u64 cum_at(const Job* j, i32 x) {      // the sum before frame x (x below 0: 0)
    return x <= 0 ? 0 : j->cum[(u32)x & (CUM - 1)];
}

// The jump at hop p: the 12 ms from p against the 12 ms ending 2 ms before p, each as a mean (the clip's ends cut
// the windows), when cum holds every frame to min(p + W12, frames).
static inline i16 jump_at(const Job* j, u32 p) {
    u32 a1 = p + W12 > j->frames ? j->frames : p + W12;
    i32 b0 = (i32)p - G2 - W12, b1 = (i32)p - G2;
    if (b0 < 0) b0 = 0;
    if (b1 < 0) b1 = 0;
    u32 la = a1 - p, lb = (u32)(b1 - b0);
    if (!la) return 0;
    u64 sa = cum_at(j, (i32)a1) - cum_at(j, (i32)p);
    i32 mean_a = lg(sa) - lg(la);
    if (mean_a < FLOOR_Q10) return 0;
    u64 sb = lb ? cum_at(j, b1) - cum_at(j, b0) : 0;
    i32 mean_b = lb ? lg(sb + lb / 8 + 1) - lg(lb) : lg(1);   // a tenth of a unit a frame: quantize.py's 1e-10
    i32 r = mean_a - mean_b;
    if (r > 32767) r = 32767;
    if (r < -32768) r = -32768;
    return (i16)r;
}

static void energy_step(Job* j, u32 budget) {
    while (budget-- && j->pos < j->frames) {
        u32 n = j->frames - j->pos < (u32)PIECE_FRAMES ? j->frames - j->pos : (u32)PIECE_FRAMES;
        if (j->read(j->ctx, j->pos * 8u, (n * 8u + 511u) & ~511u, j->piece) < 0) {
            j->phase = FAILED; j->why = "a read failed"; return;
        }
        ++j->ops;
        for (u32 i = 0; i < n; ++i) {
            u32 f = j->pos + i;
            i32 m = mono(j->piece + 2 * i) >> 16;
            j->cum[(f + 1) & (CUM - 1)] = j->cum[f & (CUM - 1)] + (u32)(m * m);
            // frame f is in: the hop whose after-window ends here is ready
            i32 p = (i32)f + 1 - W12;
            if (p >= 0 && !((u32)p & (HOP - 1))) j->jump[(u32)p / HOP] = jump_at(j, (u32)p);
        }
        j->pos += n;
    }
    if (j->pos >= j->frames) {
        // the hops whose after-window the clip's end cuts
        u32 first = j->frames >= (u32)W12 ? ((j->frames - W12 + 1 + HOP - 1) & ~(u32)(HOP - 1)) : 0;
        for (u32 p = first; p < j->frames; p += HOP) j->jump[p / HOP] = jump_at(j, p);
        j->phase = PEAKS;
        j->cand = 0;
        j->count = 0;
    }
}

// detect_b.py's peaks: a jump of RISE or more, not below the hop before and above the hop after (the clip's first and
// last hops count too: past the ends counts as lower); two within PEAK_GAP_HOPS keep the larger. The candidates go
// into hit[] as hops.
static void peaks_step(Job* j, u32 budget_hops) {
    const i16* r = j->jump;
    u32 end = j->hops;
    while (budget_hops-- && j->cand < end) {
        u32 k = j->cand++;
        i32 prev = k ? r[k - 1] : -32768, next = k + 1 < end ? r[k + 1] : -32768;
        if (r[k] < RISE_Q10 || r[k] < prev || r[k] <= next) continue;
        if (j->count && k - (u32)j->hit[j->count - 1] < (u32)PEAK_GAP_HOPS) {
            if (r[k] > r[j->hit[j->count - 1]]) j->hit[j->count - 1] = (i32)k;
            continue;
        }
        if (j->count >= j->hit_room) continue;
        j->hit[j->count++] = (i32)k;
    }
    if (j->cand >= end) {
        j->phase = REFINE;
        j->cand = 0;
        j->hits = 0;
    }
}

// The 16-bit mono's square summed over [a0, a1) of the refine buffer (frames from base), cut to the clip.
static u64 sq_sum(const Job* j, i32 base, i32 a0, i32 a1) {
    if (a0 < 0) a0 = 0;
    if (a1 > (i32)j->frames) a1 = (i32)j->frames;
    u64 s = 0;
    for (i32 f = a0; f < a1; ++f) {
        i32 m = mono(j->refine + 2 * (f - base)) >> 16;
        s += (u32)(m * m);
    }
    return s;
}

// One candidate (hop k) refined from the frames read around it: the attack, or -1 when it is not a hit.
static i32 refine_one(Job* j, i32 base, u32 k) {
    i32 c = (i32)(k * HOP);
    i32 lo = c - LO_SPAN < 0 ? 0 : c - LO_SPAN;
    i32 hi = c + HI_SPAN > (i32)j->frames ? (i32)j->frames : c + HI_SPAN;
    if (hi - lo < 4) return -1;
    // the 1 ms level: |mono| >> 8 summed over [f - 22, f + 22) (numpy's convolve 'same' of 44: zeros outside the clip)
    u32* absum = j->absum;
    u32* env = j->env;
    u32 n = (u32)(hi - lo), top = 0;
    i32 from = lo - 22;
    absum[0] = 0;
    for (u32 x = 0; x < n + 44; ++x) {
        i32 g = from + (i32)x;
        u32 v = 0;
        if (g >= 0 && g < (i32)j->frames) { i32 m = mono(j->refine + 2 * (g - base)); v = (u32)(m < 0 ? -m : m) >> 8; }
        absum[x + 1] = absum[x] + v;
    }
    for (u32 i = 0; i < n; ++i) {
        u32 s = absum[i + 44] - absum[i];
        env[i] = s;
        if (s > env[top]) top = i;
    }
    u32 fl = env[0];
    for (u32 i = 1; i <= top; ++i) if (env[i] < fl) fl = env[i];
    u32 rise = env[top] - fl;
    u32 i = top;
    while (i > 0 && 5u * (env[i] - fl) > rise) --i;       // env[i] > fl + 0.2 (top - fl)
    i32 h = lo + (i32)i;
    // the jump at the attack itself
    i32 a1 = h + W12 > (i32)j->frames ? (i32)j->frames : h + W12;
    i32 b0 = h - G2 - W12 < 0 ? 0 : h - G2 - W12, b1 = h - G2 < 0 ? 0 : h - G2;
    u32 la = (u32)(a1 - h), lb = (u32)(b1 - b0);
    if (!la) return -1;
    u64 sa = sq_sum(j, base, h, a1), sb = sq_sum(j, base, b0, b1);
    // 20 log10(rms_a / rms_b) >= 6 dB, rms with quantize.py's 1e-9 added (in these units about 0.03: nothing), and an
    // empty before-window counting as silence
    i32 mean_a = lg(sa) - lg(la);
    i32 mean_b = lb && sb ? lg(sb + 1) - lg(lb) : 0;
    if (mean_a - mean_b < RISE_Q10) return -1;
    return h;
}

static void refine_step(Job* j, u32 budget) {
    while (budget && j->cand < j->count) {
        u32 k = (u32)j->hit[j->cand];
        i32 base = (i32)(k * HOP) - REFINE_BACK;
        if (base < 0) base = 0;
        base &= ~63;                                     // whole sectors
        u32 n = REFINE_FRAMES;
        if ((u32)base + n > j->frames) n = j->frames - (u32)base;
        u32 bytes = (n * 8u + 511u) & ~511u;
        if (j->read(j->ctx, (u32)base * 8u, bytes, j->refine) < 0) { j->phase = FAILED; j->why = "a read failed"; return; }
        ++j->ops;
        budget = budget > (bytes + PIECE_BYTES - 1) / PIECE_BYTES ? budget - (bytes + PIECE_BYTES - 1) / PIECE_BYTES : 0;
        i32 h = refine_one(j, base, k);
        ++j->cand;
        // hits come in order (candidates 45 ms apart, attacks within 30 ms before and 15 ms after them)
        if (h >= 0 && (!j->hits || h - j->hit[j->hits - 1] >= GAP)) j->hit[j->hits++] = h;   // hits[] trails cand
    }
    if (j->cand >= j->count) {
        j->count = j->hits;
        j->phase = GRID;
    }
}

// h mod step, x 256 (frames below 16,777,216: h x 256 fits)
static inline u32 phase_of(u32 h, u32 step_q8) {
    u32 x = h << 8;
    return x - udiv(x, step_q8) * step_q8;
}

static u64 spread(const Job* j, u32 ph) {      // how far the hits lie from the grid placed at ph, in all
    u64 s = 0;
    u32 step = j->step_q8, half = step >> 1;
    for (u32 i = 0; i < j->count; ++i) {
        u32 p = (u32)j->moved[i];                // the hit's own phase (kept here before the moves)
        u32 d = p >= ph ? p - ph : p + step - ph;
        if (d > half) d = step - d;
        s += d;
    }
    return s;
}

// The grid's place in the clip for a lift that began at tape frame `start` (the tape's grid starts at its frame 0).
static inline u32 phase_from_start(u32 start, u32 step_q8) {
    u32 p = phase_of(start, step_q8);
    return p ? step_q8 - p : 0;
}

static void grid(Job* j) {
    u32 step = j->step_q8;
    u32 best = j->phase_q8;
    if (!j->phase_given) {
    for (u32 i = 0; i < j->count; ++i) j->moved[i] = (i32)phase_of((u32)j->hit[i], step);
    best = 0;
    u64 best_s = ~0ull;
    u32 coarse = udiv(step, 64);
    for (u32 c = 0; c < 64; ++c) {
        u64 s = spread(j, c * coarse);
        if (s < best_s) { best_s = s; best = c * coarse; }
    }
    u32 fine = coarse / 16 ? coarse / 16 : 1;
    u32 lo = best >= coarse ? best - coarse : best + step - coarse;
    for (u32 c = 0; c <= 32; ++c) {
        u32 ph = lo + c * fine;
        if (ph >= step) ph -= step;
        u64 s = spread(j, ph);
        if (s < best_s) { best_s = s; best = ph; }
    }
    j->phase_q8 = best;
    }
    // the moves: toward the nearest line by the strength, rounded; in order and 2 x PRE apart; never more than CAP
    i32 last = -0x40000000;
    u32 kept = 0;
    for (u32 i = 0; i < j->count; ++i) {
        u32 h = (u32)j->hit[i];
        u32 x = (h << 8) + step - best;                        // >= 0
        u32 k = udiv(x + (step >> 1), step);
        i32 target_q8 = (i32)(k * step + best) - (i32)step;   // h's nearest line, x 256
        i32 d_q8 = target_q8 - (i32)(h << 8);
        u32 ad = (u32)(d_q8 < 0 ? -d_q8 : d_q8);
        // |d| <= step / 2 <= 2,116,800 (1/8 at 40 BPM, x 256); x 100 fits 32 bits
        u32 mv = udiv(ad * j->strength + 12800u, 25600u);          // frames, rounded: |d| x strength / 100 / 256
        i32 m = (i32)h + (d_q8 < 0 ? -(i32)mv : (i32)mv);
        // the clip's ends: a line before its start, or later than GAP before its end (the note would lose its sound),
        // leaves the hit where it is
        if (m < 0 || (m > (i32)h && m > (i32)j->frames - GAP)) {
            m = (i32)h;
            if (mv) ++j->dropped;                              // counted with those left in place
        }
        if (m < last + 2 * PRE) m = last + 2 * PRE;
        i32 delta = m - (i32)h;
        if (delta > CAP - 2 * PRE || delta < -(CAP - 2 * PRE) || m > (i32)j->frames - PRE) {
            ++j->dropped;                                      // stays where it is, inside the slice before it
            continue;
        }
        if (m != (i32)h) ++j->moved_hits;
        j->hit[kept] = (i32)h;
        j->moved[kept] = m;
        ++kept;
        last = m;
    }
    j->count = kept;
    j->phase = RENDER;
    j->pos = 0;
    j->ahead = 0;
    j->slice = 0;
}

// The slices (quantize.py): source [src_i, src_i+1) put at dst_i; slice 0 is the audio before the first hit, in place.
// A slice starts PRE before its hit, in the source and where it goes; when the clip's start cuts either, both start
// later by the same frames (`cut`), so the hit still lands where it was moved.
static inline i32 cut_of(const Job* j, u32 i) {
    if (i == 0 || i > j->count) return 0;
    i32 a = PRE - j->hit[i - 1], b = PRE - j->moved[i - 1];
    i32 c = a > b ? a : b;
    return c > 0 ? c : 0;
}
static inline i32 src_of(const Job* j, u32 i) {
    if (i == 0) return 0;
    if (i > j->count) return (i32)j->frames;
    return j->hit[i - 1] - PRE + cut_of(j, i);
}
static inline i32 dst_of(const Job* j, u32 i) {
    if (i == 0) return 0;
    if (i > j->count) return (i32)j->frames;
    return j->moved[i - 1] - PRE + cut_of(j, i);
}

struct Slice { i32 s0, d0, length, ext, fade_in, cut; };

static inline int slice_of(const Job* j, u32 i, Slice* sl) {    // 0: the slice puts nothing
    i32 n = (i32)j->frames;
    i32 s0 = src_of(j, i), s1 = src_of(j, i + 1), d0 = dst_of(j, i), d1 = dst_of(j, i + 1);
    i32 room = d1 - d0;
    if (room <= 0 || s1 <= s0 || d0 >= n) return 0;
    i32 length = s1 - s0;
    if (room < length) length = room;
    if (n - d0 < length) length = n - d0;
    i32 ext = 0;
    if (i != j->count) {
        ext = PRE;
        if (n - (s0 + length) < ext) ext = n - (s0 + length);
        if (n - (d0 + length) < ext) ext = n - (d0 + length);
        if (ext < 0) ext = 0;
    }
    sl->s0 = s0; sl->d0 = d0; sl->length = length; sl->ext = ext;
    sl->cut = cut_of(j, i);
    // the fade-in crosses the slice before; at the clip's start there is none, and a cut lead fades only what is left
    sl->fade_in = i > 0 && d0 > 0 && length + ext >= PRE - sl->cut;
    return 1;
}

static inline u32 up_q15(u32 k) { return udiv(k * 32768u, PRE); }   // k / PRE, k < PRE

static inline const i32* orig(const Job* j, i32 f) { return j->ring + 2 * ((u32)f & (RING - 1)); }

static void render_step(Job* j, u32 budget) {
    i32 n = (i32)j->frames;
    while (budget && j->pos < j->frames) {
        // the original ahead of the output: enough for any slice that reaches this piece
        u32 want = j->pos + PIECE_FRAMES + CAP + PRE + PIECE_FRAMES;
        if (want > j->frames) want = j->frames;
        while (budget && j->ahead < want) {
            u32 m = j->frames - j->ahead < (u32)PIECE_FRAMES ? j->frames - j->ahead : (u32)PIECE_FRAMES;
            i32* at = j->ring + 2 * (j->ahead & (RING - 1));        // RING is a multiple of PIECE_FRAMES
            if (j->read(j->ctx, j->ahead * 8u, (m * 8u + 511u) & ~511u, at) < 0) {
                j->phase = FAILED; j->why = "a read failed"; return;
            }
            ++j->ops;
            --budget;
            j->ahead += m;
        }
        if (j->ahead < want || !budget) return;
        // one piece of output
        i32 t0 = (i32)j->pos;
        i32 cnt = n - t0 < PIECE_FRAMES ? n - t0 : PIECE_FRAMES;
        for (i32 i = 0; i < 2 * PIECE_FRAMES; ++i) j->piece[i] = 0;
        while (j->slice <= j->count) {                           // slices wholly before this piece are done
            Slice sl;
            if (slice_of(j, j->slice, &sl) && sl.d0 + sl.length + sl.ext > t0) break;
            if (dst_of(j, j->slice + 1) > t0) break;
            ++j->slice;
        }
        for (u32 i = j->slice; i <= j->count; ++i) {
            if (dst_of(j, i) >= t0 + cnt) break;
            Slice sl;
            if (!slice_of(j, i, &sl)) continue;
            i32 a = sl.d0 > t0 ? sl.d0 : t0;
            i32 b = sl.d0 + sl.length + sl.ext < t0 + cnt ? sl.d0 + sl.length + sl.ext : t0 + cnt;
            for (i32 t = a; t < b; ++t) {
                i32 k = t - sl.d0;                           // place in the slice
                const i32* f = orig(j, sl.s0 + k);
                i32 l = f[0], r = f[1];
                if (sl.fade_in && k + sl.cut < PRE) { u32 g = up_q15((u32)(k + sl.cut)); l = mul_q15(l, g); r = mul_q15(r, g); }
                else if (k >= sl.length) { u32 g = 32768u - up_q15((u32)(k - sl.length)); l = mul_q15(l, g); r = mul_q15(r, g); }
                i32* o = j->piece + 2 * (t - t0);
                o[0] = sat_add(o[0], l);
                o[1] = sat_add(o[1], r);
            }
        }
        if (j->write(j->ctx, (u32)t0 * 8u, ((u32)cnt * 8u + 511u) & ~511u, j->piece) < 0) {
            j->phase = FAILED; j->why = "a write failed"; return;
        }
        ++j->ops;
        --budget;
        j->pos += (u32)cnt;
    }
    if (j->pos >= j->frames) j->phase = DONE;
}

// One step: at most `budget` reads and writes. Answers the phase after it.
static inline Phase step(Job* j, u32 budget) {
    switch (j->phase) {
    case ENERGY: energy_step(j, budget); break;
    case PEAKS: peaks_step(j, budget * 2048u); break;
    case REFINE: refine_step(j, budget); break;
    case GRID: grid(j); break;
    case RENDER:
        if (!j->strength || !j->moved_hits) { j->phase = DONE; break; }     // nothing moves: the clip as it was
        render_step(j, budget);
        break;
    default: break;
    }
    return j->phase;
}

// How far along, 0 to 100 (reads of the clip twice and a write: ENERGY 0-35, REFINE 35-45, RENDER 45-100).
static inline u32 percent(const Job* j) {
    u32 f = j->frames ? j->frames : 1;
    switch (j->phase) {
    case ENERGY: return udiv((j->pos >> 8) * 35u, (f >> 8) + 1);
    case PEAKS: return 35;
    case REFINE: return 35 + udiv(j->cand * 10u, j->count + 1);
    case GRID: return 45;
    case RENDER: return 45 + udiv((j->pos >> 8) * 55u, (f >> 8) + 1);
    default: return 100;
    }
}

// The grid step, frames x 256, from the tempo (BPM x 16) and the grid: 8 (eighths), 16, 32, 12 (eighth triplets),
// 24 (sixteenth triplets). A quarter note is 2,646,000 / BPM frames; a step is a quarter x 4 / grid.
static inline u32 step_q8(u32 bpm_q4, u32 grid) {
    // 10,584,000 x 256 / (BPM x grid) = (2,709,504,000 / (bpm_q4 x grid)) x 16
    u32 d = bpm_q4 * grid;
    return d ? udiv(2709504000u, d) * 16u : 0;
}

}  // namespace qc
