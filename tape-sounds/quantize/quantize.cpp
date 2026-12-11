// quantize: lift a tape section, quantize it, drop it back. Drums and percussion.
//
// Tape sounds 9: this was the quantize pack (version 2); it is now a part of tape sounds, compiled on its own as
// save_mod.cpp is, and meets tapesounds.cpp through qz_part_frame and qz_part_input. What it does is unchanged. Its
// settings are the card's options QUANTIZE (the part's switch), STRENGTH and GRID, under PACKS > TAPE SOUNDS; its
// working memory is the card's fifth ask. With QUANTIZE off, tape + split is the unit's own again (a quantize under
// way when it is switched off still ends).
//
// On the tape screen: lift one track as usual (lift, or a loop's lift), then hold the tape key and press split. The
// pack finds the hits in what was lifted and moves each toward its nearest grid line by the Strength in the settings
// (0 to 100 %; at 0 nothing changes), on the Grid in the settings (1/8, 1/16, 1/32, 1/8T, 1/16T) at the tape's tempo.
// Then drop as usual: the quantized audio goes onto the tape. The tape's own undo takes the drop back, and undoing
// the lift brings the original back.
//
// The grid is the tape's own (its bar lines from the tape's start), placed by where the lift began on the tape, which
// the pack reads from TE's highlight of the lift while the lift copies. When it missed that (a lift it did not see,
// or a slide), the grid goes where the hits themselves sit nearest it in all, and the screen says so.
//
// While it works (a few seconds; longer clips longer) the screen shows QUANTIZE and how far along, and lift, drop and
// split do nothing. The work is the core in qcore.h, the same code the Mac harness checks against the prototype
// (quantize/quantize.py). The audio is read and rewritten in place in the clipboard's raw partition, where the lift
// put it ("clipboard/track_<n+1>.raw", frame i at byte 8 x i, two 32-bit words), as clip invert proved in the
// emulator: TE's own drop then lays it on the tape.
//
// What it reads and calls in the firmware (OS 1.7.3); nothing of the firmware is changed:
//   0x84bdd948 / 0x84bdd94c   the clipboard's list of lifted tracks, begin and end (i32 each)
//   0x84bdd9e4                the clipboard's length in frames
//   0x84bdda00                not 0 while the clipboard holds a copied sound (no tape clip then)
//   0x8401ebe0, 0x84bdd930 / 0x84bdd934, 0x84bdda08   TE's edit work: the clip store's state, the edit ring's read and
//                             write places, its at-work byte (all idle: 0, equal, 0)
//   0x848d9cf0 / 0x848d9cf4 / 0x848d9cfc   TE's lift and drop highlight: start, end (tape frames), track; -1 when none
//   0x84c9fddc                the highlight's every-track byte
//   0x8490c8fc                the song tempo, a float (BPM)
//   0x84020e2c                the clipboard partitions' names, 24 bytes apart
//   0x8d501008, 0x8d500688, 0x8d500b88, 0x8d500438, 0x8d500f94   a raw partition's open, read, write, close, sync

#include "build_r6e_card.h"
#include "qcore.h"
#include "popup_art.h"

typedef unsigned char u8;
typedef unsigned short u16;

extern "C" const Op1fCard op1f_card_tape_sounds OP1F_NAMED("op1f_card_tape_sounds");
#define QCARD (&op1f_card_tape_sounds)

typedef i32 (*OpenPartitionFn)(const char* name);
typedef i32 (*PartitionIoFn)(i32 handle, u32 byte_offset, u32 length, void* buffer);
typedef void (*ClosePartitionFn)(i32 handle);
typedef void (*VoidFn)();
#define STOCK_OPEN_PARTITION ((OpenPartitionFn)0x8d501008u)
#define STOCK_PARTITION_READ ((PartitionIoFn)0x8d500688u)
#define STOCK_PARTITION_WRITE ((PartitionIoFn)0x8d500b88u)
#define STOCK_CLOSE_PARTITION ((ClosePartitionFn)0x8d500438u)
#define STOCK_PARTITION_SYNC ((VoidFn)0x8d500f94u)
#define CLIP_NAMES ((const char*)0x84020e2cu)
#define CLIP_BEGIN (*(i32* volatile*)0x84bdd948u)
#define CLIP_END (*(i32* volatile*)0x84bdd94cu)
#define CLIP_FRAMES (*(volatile i32*)0x84bdd9e4u)
#define CLIP_SOUND (*(volatile u32*)0x84bdda00u)
#define CLIPS_STATE (*(volatile u32*)0x8401ebe0u)
#define RING_READ (*(volatile u32*)0x84bdd930u)
#define RING_WRITE (*(volatile u32*)0x84bdd934u)
#define RING_AT_WORK (*(volatile u8*)0x84bdda08u)
#define LIT_START (*(volatile i32*)0x848d9cf0u)
#define LIT_END (*(volatile i32*)0x848d9cf4u)
#define LIT_TRACK (*(volatile i32*)0x848d9cfcu)
#define LIT_ALL (*(volatile u8*)0x84c9fddcu)
#define SONG_BPM_BITS (*(volatile u32*)0x8490c8fcu)

static const char LOG_FILE[] = "packs/quantize.cpp";
enum { FRAME_LEVEL_4 = 40, INPUT_LEVEL_4 = 40, NAME_STRIDE = 24, QUIET_FRAMES = 3, LOG_MOST = 80,
       SHOW_MS = 2000, KEY_TAPE = 4, KEY_LIFT = 10, KEY_DROP = 11, KEY_SPLIT = 12, MODE_TAPE = 2,
       ASK_MEMORY = 4, OPTION_QUANTIZE = 2, OPTION_STRENGTH = 3, OPTION_GRID = 4, MOST_FRAMES = 16 * 1024 * 1024 - 1, HOPS = 262144,
       HITS = 16384 };

static const u32 GRID_N[5] = {8, 16, 32, 12, 24};
static const char* const GRID_WORD[5] = {"1/8", "1/16", "1/32", "1/8T", "1/16T"};

// The working memory (one ask): the job, then its buffers.
struct Work {
    qc::Job job;
    i32 ring[2 * qc::RING];
    i16 jump[HOPS];
    i32 hit[HITS], moved[HITS];
    i32 refine[2 * qc::REFINE_FRAMES];
    i32 piece[2 * qc::PIECE_FRAMES];
};
static_assert(sizeof(Work) <= 2u * 1024u * 1024u, "the working memory is 2 MiB");

// Set by the input function (the key thread), read by the frame function.
static volatile u32 tape_held, asked, last_edit, keys_held_back;
enum { EDIT_NONE = 0, EDIT_LIFT = 1, EDIT_OTHER = 2 };

static struct {
    u32 started, quiet, busy;
    i32 handle, track;
    u32 frames, begin_ms, grid, strength, tape_grid;
    i32 lit_start, lit_end, lit_track;   // the last lift TE lit: its range on the tape and its track
    u32 lit_edit;                        // what the last key edit was when it was lit
    u32 show_until;                      // a message on screen until then: one row or two
    char row1[24], row2[24];
} st;

static u32 lines;
#define SAY(level, n, ...) do { if (lines < (u32)LOG_MOST) { ++lines; op1f_log((level), LOG_FILE, (n), __VA_ARGS__); } } while (0)

// The core's cycle counter (400 MHz): op1f_ms moves only once a frame, so a frame call times its own work by this.
static inline u32 cycles() {
    u32 c;
    asm volatile("%0 = CYCLES;" : "=d"(c) : : "memory");
    return c;
}
enum { WORK_CYCLES = 400000 * 12 };

// QUANTIZE: on unless the base says off (below 0, no such option, is taken as on). A single-byte read: any thread.
static int qz_on() { return op1f_option(QCARD, (unsigned)OPTION_QUANTIZE) != 0; }

static int te_idle() { return CLIPS_STATE == 0 && RING_READ == RING_WRITE && RING_AT_WORK == 0; }

static int one_clip(i32* track, i32* frames) {
    i32* b = CLIP_BEGIN;
    i32* e = CLIP_END;
    if (!b || e != b + 1 || CLIP_SOUND != 0) return 0;
    i32 t = *b, n = CLIP_FRAMES;
    if (t < 0 || t > 3 || n <= 0) return 0;
    *track = t;
    *frames = n;
    return 1;
}

// The song tempo x 16 from its float, without float: the mantissa shifted by the exponent.
static u32 bpm_q4() {
    u32 bits = SONG_BPM_BITS;
    i32 exp = (i32)((bits >> 23) & 255u);
    u32 mant = (bits & 0x7fffffu) | 0x800000u;
    i32 shift = exp - 146;                        // value x 16 = mant x 2^(exp - 150 + 4)
    if (shift >= 0) return shift > 8 ? 0 : mant << shift;
    return shift < -31 ? 0 : (mant + (1u << (-shift - 1))) >> -shift;   // rounded: 84.99998 is 85
}

static void text_copy(char* out, const char* a, u32 room) {
    u32 i = 0;
    while (a[i] && i + 1 < room) { out[i] = a[i]; ++i; }
    out[i] = 0;
}
static u32 text_put(char* out, u32 at, const char* a, u32 room) {
    while (*a && at + 1 < room) out[at++] = *a++;
    out[at] = 0;
    return at;
}
static u32 num_put(char* out, u32 at, u32 v, u32 room) {
    char d[11];
    u32 n = 0;
    do { u32 q = qc::udiv(v, 10); d[n++] = (char)('0' + (v - q * 10)); v = q; } while (v && n < 10);
    while (n && at + 1 < room) out[at++] = d[--n];
    out[at] = 0;
    return at;
}

static void show(const char* row1, const char* row2, u32 ms) {
    text_copy(st.row1, row1, sizeof st.row1);
    text_copy(st.row2, row2 ? row2 : "", sizeof st.row2);
    st.show_until = ms + SHOW_MS;
}

static i32 part_read(void* ctx, u32 offset, u32 bytes, i32* frames) {
    return STOCK_PARTITION_READ(*(i32*)ctx, offset, bytes, frames);
}
static i32 part_write(void* ctx, u32 offset, u32 bytes, i32* frames) {
    return STOCK_PARTITION_WRITE(*(i32*)ctx, offset, bytes, frames);
}

// ---------------------------------------------------------------- the popup, as TE's own
// TE's delete popup's box with the undo popup's tape icon, and TE's letters (popup_art.h, from the unit's pictures),
// where TE draws its popups over the tape screen. It stands back while TE's own popup or notice is on the screen.

#define STOCK_SCREENS ((u32* (*)(void))0x8fc261fcu)   // the screens registry: 86 screens; byte +0x10: drawn this frame
enum { SCREEN_POPUPS = 59, SCREEN_LAST = 85, SCREEN_PACK_PAGE = 77, SCREEN_DRAWN = 0x10 };

static int te_popup_up() {
    u32* screens = STOCK_SCREENS();
    if (!screens) return 0;
    for (u32 id = SCREEN_POPUPS; id <= (u32)SCREEN_LAST; ++id) {
        if (id == (u32)SCREEN_PACK_PAGE) continue;
        const u8* scr = (const u8*)screens[id];
        if (scr && scr[SCREEN_DRAWN]) return 1;
    }
    return 0;
}

static const art::Glyph* glyph_of(char c) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    for (u32 i = 0; i < sizeof art::GLYPHS / sizeof art::GLYPHS[0]; ++i)
        if (art::GLYPHS[i].ch == c) return &art::GLYPHS[i];
    return glyph_of('?');
}

static i32 kern_q8(char a, char b) {
    for (u32 i = 0; i < sizeof art::KERNS / sizeof art::KERNS[0]; ++i)
        if (art::KERNS[i].a == a && art::KERNS[i].b == b) return art::KERNS[i].q8;
    return 0;
}

// The text's width x 256: each letter's advance, the pairs' kerning, a space SPACE; less the last letter's 2 px gap.
static i32 width_q8(const char* t) {
    i32 w = 0;
    for (u32 i = 0; t[i]; ++i) {
        if (t[i] == ' ') { w += art::SPACE * 256; continue; }
        w += glyph_of(t[i])->advance_q8;
        if (t[i + 1]) w += kern_q8(t[i], t[i + 1]);
    }
    return w > 512 ? w - 512 : w;
}

static void paint_row(void* c, const char* t, int top) {
    i32 x = art::FIELD_X * 256 - (width_q8(t) >> 1);
    for (u32 i = 0; t[i]; ++i) {
        if (t[i] == ' ') { x += art::SPACE * 256; continue; }
        const art::Glyph* g = glyph_of(t[i]);
        op1f_paint_mask(c, ((x + 128) >> 8) + g->dx, top + g->dy, g->w, g->h, art::COVER + g->at, g->w, art::LIGHT);
        x += g->advance_q8;
        if (t[i + 1]) x += kern_q8(t[i], t[i + 1]);
    }
}

// The box's pixels, from its runs once (the key where the soft edge or nothing is): one block a frame, then the soft
// edge's eight strips (the base's calls cost by the call more than by the pixel: runs one by one took 5 ms a frame).
static u16 box_px[art::BOX_W * art::BOX_H];
static u32 box_ready, paint_timed;

static void box_make() {
    for (u32 y = 0; y < (u32)art::BOX_H; ++y) {
        u16* row = box_px + y * art::BOX_W;
        u32 x = 0;
        for (u32 r = art::ROW_AT[y]; r < art::ROW_AT[y + 1]; ++r) {
            const art::Run& run = art::RUNS[r];
            for (u32 i = 0; i < run.n && x < (u32)art::BOX_W; ++i, ++x) row[x] = run.cover == 255 ? run.rgb : (u16)art::KEY;
        }
        for (; x < (u32)art::BOX_W; ++x) row[x] = (u16)art::KEY;
    }
    box_ready = 1;
}

static void paint(const Op1fFrame* now, const char* row1, const char* row2) {
    void* c = now->canvas;
    if (!c || te_popup_up()) return;
    if (!box_ready) box_make();
    u32 t0 = cycles();
    op1f_paint_block(c, art::BOX_X, art::BOX_Y, art::BOX_W, art::BOX_H, box_px, art::BOX_W, art::KEY);
    for (u32 i = 0; i < sizeof art::STRIPS / sizeof art::STRIPS[0]; ++i) {
        const art::Strip& s = art::STRIPS[i];
        op1f_paint_mask(c, art::BOX_X + s.x, art::BOX_Y + s.y, s.w, s.h, art::STRIP_COVER + s.at, s.w, art::LIGHT);
    }
    if (row2 && row2[0]) { paint_row(c, row1, art::ROW1_Y); paint_row(c, row2, art::ROW2_Y); }
    else paint_row(c, row1, art::ONE_ROW_Y);
    if (!paint_timed) { paint_timed = 1; SAY(3, 9, "quantize: the popup paints in %d cycles", cycles() - t0); }
}

static void finish(Work* w, u32 ms) {
    qc::Job* j = &w->job;
    STOCK_PARTITION_SYNC();
    STOCK_CLOSE_PARTITION(st.handle);
    st.busy = 0;
    char m[48];
    u32 at;
    if (j->phase == qc::DONE) {
        at = num_put(m, 0, j->count, sizeof m);
        at = text_put(m, at, j->count == 1 ? " HIT" : " HITS", sizeof m);
        if (!st.tape_grid) {
            u32 plain = at;
            at = text_put(m, at, ", OWN GRID", sizeof m);
            if (width_q8(m) > art::FIELD_W * 256 - 1024) m[plain] = 0;     // the field holds 190 px
        }
        show("QUANTIZED", m, ms);
        SAY(3, 3, "quantize: track %d, %d frames, grid %s at %d.%d BPM, strength %d%%: %d hits, %d moved, %d left, grid phase %d/256 frames (%s), %d reads and writes in %d ms",
            st.track + 1, st.frames, GRID_WORD[st.grid], (int)(bpm_q4() >> 4), (int)(((bpm_q4() & 15u) * 10u) >> 4),
            st.strength, j->count, j->moved_hits, j->dropped, j->phase_q8, st.tape_grid ? "the tape's" : "the hits' own",
            j->ops, ms - st.begin_ms);
    } else {
        show("FAILED", "UNDO THE LIFT", ms);
        SAY(2, 4, "quantize: track %d, %d frames: failed in %d at %d (%s)", st.track + 1, st.frames, j->phase, j->pos,
            j->why ? j->why : "?");
    }
}

static void start(Work* w, u32 ms) {
    i32 t = -1, n = 0;
    if (!one_clip(&t, &n)) { show("LIFT ONE", "TRACK FIRST", ms); return; }
    if ((u32)n > (u32)MOST_FRAMES || (u32)n > (u32)HOPS * qc::HOP) { show("TOO LONG TO", "QUANTIZE", ms); return; }
    u32 bpm = bpm_q4();
    if (bpm < 40u * 16u || bpm > 240u * 16u) { show("NO TEMPO", 0, ms); SAY(2, 5, "quantize: the tempo word %x is no BPM", SONG_BPM_BITS); return; }
    i32 gi = op1f_option(QCARD, OPTION_GRID), si = op1f_option(QCARD, OPTION_STRENGTH);
    if (gi < 0 || gi > 4) gi = 1;
    if (si < 0 || si > 100) si = 100;
    i32 h = STOCK_OPEN_PARTITION(CLIP_NAMES + NAME_STRIDE * t);
    if (h < 0) { show("NO CLIPBOARD", 0, ms); SAY(2, 6, "quantize: the clipboard partition of track %d would not open (%d)", t + 1, h); return; }
    qc::Job* j = &w->job;
    j->frames = (u32)n;
    j->step_q8 = qc::step_q8(bpm, GRID_N[gi]);
    j->strength = (u32)si;
    st.handle = h;
    j->read = part_read;
    j->write = part_write;
    j->ctx = &st.handle;
    j->jump = w->jump; j->jump_room = HOPS;
    j->hit = w->hit; j->moved = w->moved; j->hit_room = HITS;
    j->ring = w->ring; j->refine = w->refine; j->piece = w->piece;
    // the tape's grid when the lift's range was seen lit for this clip
    st.tape_grid = st.lit_edit == EDIT_LIFT && st.lit_track == t && st.lit_end - st.lit_start == n && st.lit_start >= 0;
    j->phase_given = st.tape_grid;
    j->phase_q8 = st.tape_grid ? qc::phase_from_start((u32)st.lit_start, j->step_q8) : 0;
    qc::begin(j);
    st.busy = 1;
    st.track = t;
    st.frames = (u32)n;
    st.grid = (u32)gi;
    st.strength = (u32)si;
    st.begin_ms = ms;
    SAY(3, 7, "quantize: track %d, %d frames from tape frame %d: grid %s, strength %d%%, the %s grid",
        t + 1, n, st.tape_grid ? st.lit_start : -1, GRID_WORD[gi], si, st.tape_grid ? "tape's" : "hits' own");
}

extern "C" void qz_part_frame(const Op1fFrame* now) OP1F_NAMED("qz_part_frame");
extern "C" void qz_part_frame(const Op1fFrame* now) {
    if (now->bytes < (u32)FRAME_LEVEL_4) return;
    if (!st.started) { st.started = 1; SAY(3, 1, "quantize (tape sounds 9): started (hold tape + split after a lift), %s", qz_on() ? "on" : "off"); }
    // TE's highlight of a lift: its range on the tape, while it copies (about a second on the unit)
    i32 ls = LIT_START, le = LIT_END, lt = LIT_TRACK;
    if (ls >= 0 && le > ls && !LIT_ALL && lt >= 0 && lt <= 3 && (ls != st.lit_start || le != st.lit_end || lt != st.lit_track)) {
        st.lit_start = ls; st.lit_end = le; st.lit_track = lt;
        st.lit_edit = last_edit;
    }
    Work* w = (Work*)op1f_memory(QCARD, ASK_MEMORY);
    if (asked) {
        asked = 0;
        if (st.busy) {}
        else if (!w) show("NOT READY YET", 0, now->ms);
        else if (now->disk) show("NOT IN", "DISK MODE", now->ms);
        else if (!te_idle()) show("TAPE BUSY", "TRY AGAIN", now->ms);
        else start(w, now->ms);
    }
    if (st.busy && w && !now->disk && te_idle()) {
        qc::Job* j = &w->job;
        u32 c0 = cycles();
        while (j->phase != qc::DONE && j->phase != qc::FAILED && cycles() - c0 < (u32)WORK_CYCLES) qc::step(j, 1);
        if (j->phase == qc::DONE || j->phase == qc::FAILED) finish(w, now->ms);
    }
    if (st.busy && w) {
        char m[8];
        u32 at = num_put(m, 0, qc::percent(&w->job), sizeof m);
        text_put(m, at, "%", sizeof m);
        paint(now, "QUANTIZING", m);
    } else if (st.show_until && now->ms < st.show_until) {
        paint(now, st.row1, st.row2);
    } else {
        st.show_until = 0;
    }
}

// The keys: tape held + split asks for a quantize (taken: TE never sees that split); lift, drop and split are held
// back while one runs; the tape key and lift and drop are only seen (TE gets them as ever).
extern "C" int qz_part_input(const Op1fInput* e) OP1F_NAMED("qz_part_input");
extern "C" int qz_part_input(const Op1fInput* e) {
    if (e->bytes < (u32)INPUT_LEVEL_4) return 0;
    u32 k = e->key, what = e->what;
    if (what == (u32)OP1F_TURN) return 0;
    if (k == (u32)KEY_TAPE) {
        if (what == (u32)OP1F_UP) { tape_held = 0; return 0; }
        tape_held = 1;
        return OP1F_SEEN;
    }
    if (k != (u32)KEY_LIFT && k != (u32)KEY_DROP && k != (u32)KEY_SPLIT) return 0;
    if (what == (u32)OP1F_UP) return 0;               // an up goes where its down went, whatever this answers
    if (st.busy) { ++keys_held_back; return 1; }
    if (k == (u32)KEY_SPLIT && tape_held && what == (u32)OP1F_DOWN && e->mode == (u32)MODE_TAPE && qz_on()) { asked = 1; return 1; }
    last_edit = k == (u32)KEY_LIFT && what == (u32)OP1F_DOWN ? EDIT_LIFT : EDIT_OTHER;
    return 0;
}
