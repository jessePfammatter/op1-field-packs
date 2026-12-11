// tape sounds, version 9 (its first lines written at version 5): each tape keeps its own eight synth and eight drum sounds.
//
// The unit's synth and drum slots are the same for every tape. This pack ties them to the tape:
//   - Each tape gets an id, kept in the tape's own file as the member tapesounds_id (a string of eight hex digits).
//     A tape the unit has just made (new, or a copy) always gets a fresh id, so a copy never shares its original's.
//   - `cur` is the tape whose sounds are on the slots now. When the unit switches to another tape:
//       * the new tape has a saved set (a marker file s<id> says so): SWAP. The slots' sounds are saved as cur's set
//         (op1f_sound_set_save, one file a kind), the slots' recordings are moved into cur's folder
//         (op1f_sound_give), and the new tape's set is loaded onto the slots, its recordings moved back
//         (op1f_sound_set_load with OP1F_SOUND_TAKE_FILE). This is the swap docs/level-7.md describes.
//       * the new tape has no saved set yet: ADOPT. The slots' sounds are saved as cur's set, the recordings copied
//         (op1f_sound_save), and the sounds stay on the slots as the new tape's, as the unit does without the pack.
//   - At the start, the first tape the unit tells of takes the sounds on the slots as its own: nothing is loaded.
//   - A swap notes in job.bin which move it is in, so that one cut short by a power cut is finished at the next start.
//
// Version 2 (after version 1 froze a unit while its sixteen loads were all queued at once, the log lost):
//   - PACED: one slot's load at a time. The next is asked only when the slot was told loaded and op1f_sound_busy says
//     its recording is in place, and GAP_MS after that. A slot that does not end within SLOT_WAIT_MS is let go.
//     The recordings are given one a frame.
//   - TRACE: trace.txt in the pack's folder holds the last TRACE_LINES steps of every move, written to the disk
//     before each load or give is asked and after each one ends. A freeze leaves its last step there, to be read in
//     the bootloader's drive mode.
//   - QUIET START: nothing is resumed, read or moved before START_QUIET_MS after the first frame, while the unit
//     loads its own sounds (version 1, resuming at once, made those loads find no file and lost a recording).
//   - job.bin's magic is "TSS2": a version 1 job is not taken up (it is said and traced).
//
// Version 3 (after version 2 froze a unit on the audio thread: the drum sampler's knob assert under the drum voices'
// MIDI LFO, while a drum slot whose sound was the same on both tapes, dbox "applefly", was loaded again while a key
// was played; a test pack froze the same way with no tape swap at all, just reloading that slot while playing):
//   - SAME SOUND, NO LOAD: after cur's sets are saved, each slot of the new tape's set is compared with the slot's
//     sound now (the two sets' elements, byte for byte; a synth sampler is always loaded, as its element does not tell
//     its recording apart). A slot whose sound is the same is not given and not loaded:
//     its recording, if any, is copied into cur's folder instead (op1f_sound_save), so cur's set stays whole. Only
//     slots whose sound differs are moved and loaded.
//   - QUIET KEYS: a load is asked only while no note is held and none began or ended for QUIET_MS (the notes heard,
//     level 5). Notes held with no news for HELD_STALE_MS are forgotten, and a change of the unit's mode clears them.
//   - job.bin's magic is "TSS3" and it keeps the mask of the slots kept; a version 1 or 2 job is not taken up.
//
// Version 4 (version 3 lagged: each recording the base copies holds the display for 0.3 to 1.2 s, and version 3
// copied every kept drum kit at every swap, about 9 s of lag):
//   - HAVE: h<id> (a word) says which slots' recordings t<id>/ holds for its set. The old tape's set as last saved
//     (its flat copy, read before the new save) tells which slots have not changed since; a kept or adopted slot whose
//     recording the folder already holds for an unchanged sound is not copied again. Between two tapes that share
//     their kits, a swap copies nothing after the first round.
//   - h<id> is cleared before the tape's set is saved again and before a load takes a file out of its folder, and
//     written with its new bits only once the files are there: a power cut leaves it claiming less, never more.
//
// Version 5 (version 4 left drum slot 7, dbox "applefly", silent after a swap that loaded drum 0 while 7 was the slot
// on screen: the base's load of a slot that is not the one the unit plays leaves that instrument's played slot dead
// until the owner picks a slot again. Proved in op1emu: applefly silent after a drum 5 load, its sound back when drum 7
// is loaded after it; and a synth key after a load of synth 3 alone, synth 0 on screen, stopped the unit with the
// assert Cls.cpp:223 "oscs <= kClsOscillatorCount"):
//   - ON-SCREEN SLOT LAST: the slot each instrument plays (the words at 0x84a01524 synth, 0x84a01528 drum, & 7, the
//     "built slot" drumchop and fx train read) is read when the loads begin. Its load comes after the other slots of
//     its kind, and when any other slot of that kind was loaded it is loaded too, even when its sound is the same.
//   - KEYS HELD BACK: while a load is asked and for GUARD_MS after it lands, the note keys (13 to 53 but shift) are
//     taken by this pack's input function and do not reach the firmware (a key during a reload of applefly froze the
//     unit in the drum reload test). The ups go where their downs went, as the base does.
//
// Version 6 (on the unit, version 5's frame call took about 315 ms once a swap: the two sets and their two flat copies,
// four JSON files of up to 14 KB, were written in one frame, and the screen and keys waited for them):
//   - ONE SAVE A FRAME: each set save is its own frame, so the swap holds a frame for one file (about 80 ms) at most.
//
// Version 7 (the master settings per tape, and two switches):
//   - THE MIXER'S PART: save_mod.cpp, save mod 4 by Reverdy-Carrasco (MIT, its notice at its top) as tape recall 5 has
//     it, keeps with each tape the master EQ, the master effect with its switch, the compressor, M1 and M2 and the tape
//     speed, as the member save_mod of the tape's file. ts_frame and ts_changed call its two functions first.
//   - TWO SWITCHES, in the unit's settings under PACKS, TAPE SOUNDS, both on from the start: SOUNDS PER TAPE (option 0,
//     this file) and MIXER PER TAPE (option 1, save_mod.cpp). SOUNDS PER TAPE turned off saves the slots' tape's set as
//     an ADOPT does and leaves the slots playing as no tape's; tape loads then move nothing. Turned on, the tape on
//     screen takes the sounds playing, as at a start.
//
// Version 8 (on the unit, a tape speed set on one tape went with the unit to a tape that kept no master settings yet,
// and that tape kept it as its own):
//   - THE FACTORY MIXER FOR A TAPE WITH NONE: when the unit switches to a tape (or makes or copies one) whose file keeps
//     no save_mod, save_mod.cpp puts the unit's factory master settings on (content/op1.json's master, normal speed)
//     and the tape keeps them from then on. The tape on screen at power-on still keeps what plays: the unit's own file
//     holds the mixer as that tape left it.
//
// Version 9 (the owner's "best of" pack: his utility features in one place):
//   - QUANTIZE: the quantize pack (version 2) is a part of this one now, quantize/quantize.cpp, unchanged in what it
//     does: lift one track, hold tape + split, the hits move onto the grid, drop. Its working memory is the card's
//     fifth ask (2 MiB); its options QUANTIZE (on/off), STRENGTH and GRID are this card's.
//   - THRESHOLD REC: threshold.cpp, new. While REC is held on a stopped tape, or the tape is armed (shift + REC), the
//     first sound on the input over the level starts the take; an armed tape also starts on a key. Level: THRESHOLD,
//     TE (the unit's own input-screen knob) or -60 to -24 dBFS. A listening sound stage (master_out) reads the input;
//     no place of the firmware is changed.
//   - Each part has its switch on the pack's settings page (PACKS > TAPE SOUNDS; settings.cpp, since 9.2).
//   - ts_frame calls the parts in this order: the mixer, the sounds, quantize, threshold, the settings page. ts_input offers a key to
//     the settings page first (9.2, only while it shows), then quantize, then to the sounds' key guard, then to threshold.
//   - 9.1 (12/11, after the first run on the unit: a take started on the input with the input not in use): THRESHOLD
//     REC listens only while the input reaches the tape: the input key on, or the synth sound in place on AMP or the
//     vocoder. Otherwise REC held and armed are the unit's own.
//   - 9.2 (12/11, Jesse: "put stuff in submenus ... as we add stuff it will get confusing in just 1 big list"): the
//     options ask names `open`, and settings.cpp draws the pack's own settings page, laid out as the unit's, with the
//     settings in groups (PER TAPE, QUANTIZE, THRESHOLD). The options and their names in .options are unchanged.
//
// Files, in the pack's hidden folder (user/pf/tapesounds/):
//   t<id>/synth_slots.json, t<id>/drum_slots.json   a tape's set of each kind
//   t<id>/synth_N.raw, t<id>/drum_N.raw              its sampler and drum kit recordings (while not on the slots)
//   t<id>/synth_N.json, t<id>/drum_N.json            left by an ADOPT's copy (op1f_sound_save writes them); unused
//   c<id>_synth.json, c<id>_drum.json               version 3: flat copies of the sets, read to compare them
//   s<id>                                            the marker: the tape has a saved set
//   job.bin                                          the swap under way, if any
//   trace.txt                                        the last steps: "<ms> <n> <step>" a line, oldest first
//
// Every call that may answer "not now" is asked again at the next frame. Nothing is divided anywhere: the module links
// no runtime.

#include "build_r6e_card.h"

typedef unsigned int u32;

extern "C" const Op1fCard op1f_card_tape_sounds OP1F_NAMED("op1f_card_tape_sounds");
#define CARD (&op1f_card_tape_sounds)

static const char LOG_FILE[] = "packs/tapesounds.cpp";
static const char KEY_ID[] = "tapesounds_id";
static const char JOB_FILE[] = "job.bin";
static const char TRACE_FILE[] = "trace.txt";

enum { FOLDER = 0, FRAME_LEVEL_4 = 40, SLOTS = 8, KINDS = 2, ALL = 16, ALL_BOTH = 0xffff, NOTE_LEVEL_5 = 24 };
enum { ASK_KEEPS = 0, ASK_NOTES = 1, ASK_MEMORY = 2, SET_ROOM = 65536, MEMORY_BYTES = 4 * 65536 };
enum { QUIET_MS = 1500, HELD_STALE_MS = 20000, MEMORY_WAIT_MS = 5000, GUARD_MS = 300 };
static const u32 BUILT_SLOT[2] = { 0x84a01524u, 0x84a01528u };   // the slot the synth and the drum play
enum { START_QUIET_MS = 20000, BOOT_WAIT_MS = 8000, SLOT_WAIT_MS = 20000, GAP_MS = 150, SLOW_MS = 20000, LOG_MOST = 120, RETRY_MOST = 300 };
enum { JOB_MAGIC = 0x33535354u /* "TSS3" */, JOB_MAGIC_2 = 0x32535354u /* "TSS2" */, JOB_MAGIC_1 = 0x31535354u /* "TSS1" */,
       JOB_IDLE = 0, JOB_GIVE = 1, JOB_LOAD = 2, JOB_WORDS = 5 };
enum { TRACE_LINES = 128, TRACE_W = 56 };

enum {
    IDLE = 0,
    READ_ID,        // the tape's id read, or a new one made
    SET_ID,         // a new id kept with the tape
    PRE_READ,       // cur's h<id> and its set as last saved (flat copies) read; then its h<id> cleared
    SAVE_SETS,      // cur's set of each kind written
    COMPARE,        // which slots are unchanged since cur's last save, and (SWAP) the same in the new tape's set
    COPY_SAME,      // SWAP: those slots' recordings copied into cur's folder; they are not moved or loaded
    HAVE_FROM,      // cur's h<id> written: the recordings now in its folder
    COPY_SLOTS,     // ADOPT: cur's recordings copied into its folder
    MARK_ADOPT,     // ADOPT: cur's marker written; then the new tape is cur
    JOURNAL_GIVE,   // SWAP: job.bin says "giving"
    GIVE,           // SWAP: the slots' recordings moved into cur's folder, one a frame
    MARK_SWAP,      // SWAP: cur's marker written
    JOURNAL_LOAD,   // SWAP: job.bin says "loading"
    LOAD,           // SWAP: the new tape's set loaded onto the slots, one slot at a time
    JOURNAL_IDLE    // SWAP: job.bin says nothing is under way; the new tape is cur
};

static u32 kind_of(u32 k) { return k ? (u32)OP1F_KEEP_DRUM : (u32)OP1F_KEEP_SYNTH; }
static const char* kind_name(u32 k) { return k ? "drum" : "synth"; }

// Version 7: the mixer's part, save_mod.cpp (save mod 4 by Reverdy-Carrasco, MIT, as tape recall 5 has it), compiled on
// its own; it meets this file through these two functions.
extern "C" void save_mod_part_frame(const Op1fFrame* now) OP1F_NAMED("save_mod_part_frame");
extern "C" void save_mod_part_changed(unsigned where, unsigned which, unsigned how) OP1F_NAMED("save_mod_part_changed");
// Version 9: the quantize part (quantize/quantize.cpp) and the threshold part (threshold.cpp), each compiled on its own.
extern "C" void qz_part_frame(const Op1fFrame* now) OP1F_NAMED("qz_part_frame");
extern "C" int qz_part_input(const Op1fInput* e) OP1F_NAMED("qz_part_input");
extern "C" void th_part_frame(const Op1fFrame* now) OP1F_NAMED("th_part_frame");
extern "C" int th_part_input(const Op1fInput* e) OP1F_NAMED("th_part_input");
extern "C" void st_part_frame(const Op1fFrame* now) OP1F_NAMED("st_part_frame");     // settings.cpp (9.2)
extern "C" int st_part_input(const Op1fInput* e) OP1F_NAMED("st_part_input");

enum { OPTION_SOUNDS = 0 };     // the card's option SOUNDS PER TAPE (option 1, MIXER PER TAPE, is save_mod.cpp's)

// SOUNDS PER TAPE: on unless the base says off (below 0, no such option, is taken as on).
static u32 sounds_on() { return op1f_option(CARD, (unsigned)OPTION_SOUNDS) != 0 ? 1u : 0u; }

// Told by the base (the display thread, outside the frame function): single words, taken by the frame function.
static volatile u32 tape_told;      // a tape was loaded
static volatile u32 tape_made;      // the last of those loads was a tape the unit has just made
static volatile u32 told[KINDS];    // a bit a slot: a sound was loaded onto it

extern "C" void ts_changed(unsigned where, unsigned which, unsigned how) OP1F_NAMED("ts_changed");
extern "C" void ts_changed(unsigned where, unsigned which, unsigned how) {
    if (how != (unsigned)OP1F_KEPT_LOADED && how != (unsigned)OP1F_KEPT_MADE) return;
    save_mod_part_changed(where, which, how);           // version 7: the mixer's part takes what is its own
    if (where == (unsigned)OP1F_KEEP_TAPE) {
        tape_made = how == (unsigned)OP1F_KEPT_MADE ? 1u : 0u;
        tape_told = 1;
        return;
    }
    if (which >= (unsigned)SLOTS) return;
    if (where == (unsigned)OP1F_KEEP_SYNTH) told[0] |= 1u << which;
    else if (where == (unsigned)OP1F_KEEP_DRUM) told[1] |= 1u << which;
}

// Keys held back while a load runs (version 5): set by the frame function, read by the input function, which may run on
// the audio thread: single words, no call.
static volatile u32 key_guard;
static volatile u32 keys_held_back;

extern "C" int ts_input(const Op1fInput* e) OP1F_NAMED("ts_input");
extern "C" int ts_input(const Op1fInput* e) {
    if (st_part_input(e)) return 1;                     // version 9.2: the settings page, while it is shown
    // version 9: quantize first (tape + split, and lift, drop and split while it works); its "seen" (the tape key,
    // whose up it must have) lets the key go on like a 0
    int q = qz_part_input(e);
    if (q != 0 && q != (int)OP1F_SEEN) return q;
    if (key_guard && (e->what == (u32)OP1F_DOWN || e->what == (u32)OP1F_DOWN_SHIFT) && e->key >= 13u && e->key <= 53u
        && e->key != 38u) {
        ++keys_held_back;
        return 1;
    }
    th_part_input(e);                                   // only looks (and on an armed tape makes the wait REC held's)
    return q;
}

// The notes heard (level 5), on whatever thread asks for them: a bit a held note of each instrument, and a count of
// every begin and end. Single words; the frame function reads them.
static volatile u32 held[KINDS * 4];
static volatile u32 note_events;

extern "C" void ts_note(const Op1fNote* e) OP1F_NAMED("ts_note");
extern "C" void ts_note(const Op1fNote* e) {
    if (e->bytes < (u32)NOTE_LEVEL_5 || e->host > 1u) return;
    u32 n = e->note & 127u;
    volatile u32* w = &held[e->host * 4u + (n >> 5)];
    u32 bit = 1u << (n & 31u);
    if (e->what == (u32)OP1F_NOTE_BEGINS) *w |= bit;
    else *w &= ~bit;
    ++note_events;
}

static struct {
    u32 started, start_ms, ms;
    u32 first_ms;           // the first frame's time: nothing is moved before START_QUIET_MS after it
    u32 checked;            // job.bin read at the start
    u32 cur;                // the tape whose sounds are on the slots; 0 until a tape is known
    u32 phase, phase_ms, slow_said;
    u32 made;               // the load being handled was a tape just made
    u32 target;             // the tape the unit is on
    u32 has_set;            // the target has a saved set
    u32 from;               // the tape whose sounds are being saved (cur when the move began)
    u32 to[KINDS];          // SWAP: where each kind is loaded from (target, or from when target's set is missing)
    u32 k, done, failed, retries;
    u32 idx;                // GIVE, LOAD: the slot at hand, 0..15 (synth 0..7, then drum 0..7)
    u32 asked, ask_ms;      // LOAD: the slot's load was asked, and when
    u32 next_ms;            // LOAD: the next slot's load is not asked before this
    u32 move_ms;            // when the move began
    u32 same;               // SWAP: a bit a slot (synth 0..7, drum 8..15) whose sound is the same on both tapes
    u32 copied;             // the slots copied in this phase
    u32 have_from, have_to; // h<id> of the old and the new tape: the slots whose recordings their folders hold
    u32 unchanged;          // the slots whose sound is the one cur's set had at its last save
    int old_len[KINDS];     // cur's set as last saved, read before the save (-1: none)
    u32 seen_events, last_note_ms, mode, quiet_said, held_forgot;
    u32 act[KINDS];         // LOAD: the slot each instrument played when the loads began; its load comes last
    u32 loaded;             // LOAD: a bit a slot (as same) loaded in this move
    u32 guard_until;        // keys held back until then (after a load lands)
    u32 sounds_off;         // version 7: SOUNDS PER TAPE seen off: the slots are no tape's, tape loads move nothing
} st;

static u32 lines;
#define SAY(level, n, ...) do { if (lines < (u32)LOG_MOST) { ++lines; op1f_log((level), LOG_FILE, (n), __VA_ARGS__); } } while (0)

// ---------------------------------------------------------------- text

static char* put(char* p, const char* s) {
    while (*s) *p++ = *s++;
    *p = 0;
    return p;
}

static char* put_hex(char* p, u32 v) {
    for (int shift = 28; shift >= 0; shift -= 4) {
        u32 d = (v >> shift) & 15u;
        *p++ = (char)(d < 10u ? '0' + d : 'a' + (d - 10u));
    }
    *p = 0;
    return p;
}

// Decimal by subtraction: the module has no division.
static char* put_dec(char* p, u32 v) {
    static const u32 tens[10] = { 1000000000u, 100000000u, 10000000u, 1000000u, 100000u, 10000u, 1000u, 100u, 10u, 1u };
    u32 any = 0;
    for (u32 i = 0; i < 10u; ++i) {
        u32 d = 0;
        while (v >= tens[i]) { v -= tens[i]; ++d; }
        if (d || any || i == 9u) { *p++ = (char)('0' + d); any = 1; }
    }
    *p = 0;
    return p;
}

static char* put_int(char* p, int v) {
    if (v < 0) { *p++ = '-'; return put_dec(p, (u32)(-v)); }
    return put_dec(p, (u32)v);
}

static int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// The id out of the member's JSON text: "xxxxxxxx", eight hex digits in quotes. 0 when it is anything else.
static u32 read_id(const char* t) {
    while (*t == ' ' || *t == '\t' || *t == '\r' || *t == '\n') ++t;
    if (*t++ != '"') return 0;
    u32 v = 0;
    for (int i = 0; i < 8; ++i) {
        int d = hex_value(*t++);
        if (d < 0) return 0;
        v = (v << 4) | (u32)d;
    }
    if (*t != '"') return 0;
    return v;
}

static void tape_name(char* out, u32 id) {             // t<id>: the tape's sub folder, and how the log names a tape
    put_hex(put(out, "t"), id);
}

static void set_name(char* out, u32 id, u32 k) {       // t<id>/synth_slots
    char* p = put_hex(put(out, "t"), id);
    p = put(put(p, "/"), kind_name(k));
    put(p, "_slots");
}

// c<id>_synth: a flat copy of a tape's set, written beside its sub folder at each save, because op1f_read takes no sub
// folder. The comparison reads these. "c<id>_synth.json" with the extension (with_json) for op1f_read.
static void flat_name(char* out, u32 id, u32 k, u32 with_json) {
    char* p = put_hex(put(out, "c"), id);
    p = put(put(p, "_"), kind_name(k));
    if (with_json) put(p, ".json");
}

static void slot_name(char* out, u32 id, u32 k, u32 s) {   // t<id>/synth_N: the recording is <name>.raw
    char* p = put_hex(put(out, "t"), id);
    p = put(put(put(p, "/"), kind_name(k)), "_");
    *p++ = (char)('0' + s);
    *p = 0;
}

static void mark_name(char* out, u32 id) {             // s<id>
    put_hex(put(out, "s"), id);
}

// ---------------------------------------------------------------- the trace

// A ring of the last TRACE_LINES steps; trace.txt is the ring, oldest first. A line: "<ms> <n> <text>".
static char ring[TRACE_LINES][TRACE_W];
static u32 ring_n;                  // lines added since the start
static u32 ring_dirty;
static char ring_out[TRACE_LINES * TRACE_W];

static void trace_add(const char* text) {
    char* line = ring[ring_n & (u32)(TRACE_LINES - 1)];
    char* p = put_dec(line, st.ms);
    p = put(p, " ");
    p = put_dec(p, ring_n + 1u);
    p = put(p, " ");
    u32 room = (u32)TRACE_W - 2u - (u32)(p - line);
    for (u32 i = 0; text[i] && i < room; ++i) *p++ = text[i];
    *p++ = '\n';
    *p = 0;
    ++ring_n;
    ring_dirty = 1;
}

// trace.txt written now: before a step that might not come back, and once a frame when lines were added.
static void trace_flush() {
    if (!ring_dirty) return;
    u32 first = ring_n > (u32)TRACE_LINES ? ring_n - (u32)TRACE_LINES : 0u;
    char* p = ring_out;
    for (u32 i = first; i < ring_n; ++i) p = put(p, ring[i & (u32)(TRACE_LINES - 1)]);
    int a = op1f_write(CARD, FOLDER, TRACE_FILE, ring_out, (unsigned)(p - ring_out));
    if (a == OP1F_NOT_NOW) return;                      // disk mode: written at a later frame
    ring_dirty = 0;
}

// "<what> <kind> <slot>" with an answer or a time, traced.
static void trace_slot(const char* what, u32 k, u32 s, const char* tail_name, int tail) {
    char t[TRACE_W];
    char* p = put(put(put(t, what), " "), kind_name(k));
    *p++ = ' ';
    *p++ = (char)('0' + s);
    *p = 0;
    if (tail_name) p = put_int(put(put(p, " "), tail_name), tail);
    trace_add(t);
}

static void trace_move(const char* what, u32 a_id, u32 b_id) {
    char t[TRACE_W];
    char* p = put(put(t, what), " t");
    p = put_hex(p, a_id);
    if (b_id) p = put_hex(put(p, " to t"), b_id);
    trace_add(t);
}

// ---------------------------------------------------------------- ids

static u32 rng;

static u32 new_id(u32 ms, u32 frame) {
    rng ^= ms * 2654435761u ^ frame * 40503u ^ 0x9e3779b9u;
    for (;;) {
        if (rng == 0) rng = 0x2545f491u;
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        u32 v = rng & 0x7fffffffu;
        if (v != 0 && v != st.cur && v != st.target) return v;
    }
}

// ---------------------------------------------------------------- steps

static void begin(u32 phase) {
    st.phase = phase;
    st.phase_ms = st.ms;
    st.k = 0;
    st.done = 0;
    st.retries = 0;
    st.slow_said = 0;
    st.idx = 0;
    st.asked = 0;
    st.next_ms = st.ms;
}

// A phase that keeps hearing "not now" for a long time says so once.
static void slow(const char* what) {
    if (st.slow_said || st.ms - st.phase_ms < (u32)SLOW_MS) return;
    st.slow_said = 1;
    SAY(2, 1, "tape sounds: still waiting to %s", what);
    char t[TRACE_W];
    put(put(t, "still waiting to "), what);
    trace_add(t);
}

// job.bin: the move under way. 1 when written (or when it could not be: said, and the move goes on), 0 to ask again.
static int journal(u32 what) {
    u32 w[JOB_WORDS];
    w[0] = JOB_MAGIC;
    w[1] = what;
    w[2] = st.from;
    w[3] = st.target;
    w[4] = st.same;
    int a = op1f_write(CARD, FOLDER, JOB_FILE, w, sizeof w);
    if (a == OP1F_NOT_NOW) return 0;
    if (a != (int)sizeof w) SAY(2, 2, "tape sounds: job.bin not written (answer %d): a power cut now would not be finished at the start", a);
    trace_add(what == (u32)JOB_GIVE ? "job: giving" : what == (u32)JOB_LOAD ? "job: loading" : "job: idle");
    return 1;
}

// The marker that a tape has a saved set. 1 when written (or not: said), 0 to ask again.
static int mark(u32 id) {
    char n[16];
    mark_name(n, id);
    char one = 1;
    int a = op1f_write(CARD, FOLDER, n, &one, 1);
    if (a == OP1F_NOT_NOW) return 0;
    if (a != 1) SAY(1, 3, "tape sounds: the marker %s not written (answer %d): that tape's set will not be loaded", n, a);
    trace_move("marked", id, 0);
    return 1;
}

// h<id>: the slots whose recordings t<id>/ holds for its set. 0 when there is none.
static void have_name(char* out, u32 id) { put_hex(put(out, "h"), id); }

static int read_have(u32 id, u32* out) {
    char n[16];
    have_name(n, id);
    u32 w = 0;
    int a = op1f_read(CARD, FOLDER, n, &w, sizeof w);
    if (a == OP1F_NOT_NOW) return 0;
    *out = a == (int)sizeof w ? (w & (u32)ALL_BOTH) : 0u;
    return 1;
}

static int write_have(u32 id, u32 mask) {
    char n[16];
    have_name(n, id);
    u32 w = mask;
    int a = op1f_write(CARD, FOLDER, n, &w, sizeof w);
    if (a == OP1F_NOT_NOW) return 0;
    if (a != (int)sizeof w) SAY(2, 26, "tape sounds: %s not written (answer %d)", n, a);
    return 1;
}

// The first tape known: its sounds are the ones on the slots.
static void take_as_cur(u32 id, const char* why) {
    char n[16];
    tape_name(n, id);
    st.cur = id;
    SAY(3, 4, "tape sounds: %s %s: its sounds are the ones on the slots", why, n);
    trace_move("start: slots are", id, 0);
    begin(IDLE);
}

// The tape's id is known (st.target, st.has_set): what to do with the slots.
static void after_id() {
    if (st.cur == 0) {
        take_as_cur(st.target, "the tape at the start,");
        return;
    }
    st.from = st.cur;
    st.move_ms = st.ms;
    char a[16], b[16];
    tape_name(a, st.from);
    tape_name(b, st.target);
    if (st.has_set) {
        st.to[0] = st.to[1] = st.target;
        SAY(3, 5, "tape sounds: %s to %s: %s's sounds saved, %s's put on the slots", a, b, a, b);
        trace_move("SWAP", st.from, st.target);
    } else {
        st.to[0] = st.to[1] = 0;
        SAY(3, 6, "tape sounds: %s to %s, which has no sounds saved: %s's saved, and they stay on the slots as %s's", a, b, a, b);
        trace_move("ADOPT", st.from, st.target);
    }
    st.have_from = st.have_to = 0;
    begin(PRE_READ);
}

static void read_tape_id() {
    char t[48];
    int got = op1f_value_get(CARD, OP1F_KEEP_TAPE, 0, KEY_ID, t, sizeof t);
    if (got == OP1F_NOT_NOW) { slow("read the tape's id"); return; }
    if (got < 0 && got != OP1F_NO_FILE && got != OP1F_TOO_LARGE) {
        SAY(1, 7, "tape sounds: the tape's id could not be read (answer %d): the slots are left as they are", got);
        st.start_ms = st.ms;                            // at the start: wait again before trying once more
        begin(IDLE);
        return;
    }
    u32 id = got >= 0 ? read_id(t) : 0;
    if (st.made || id == 0) {
        st.target = new_id(st.ms, st.retries);
        st.has_set = 0;
        char n[16];
        tape_name(n, st.target);
        SAY(3, 8, "tape sounds: %s gets the id %s", st.made ? "a tape just made" : "a tape with no id", n);
        trace_move(st.made ? "new id (tape just made)" : "new id (tape had none)", st.target, 0);
        begin(SET_ID);
        return;
    }
    st.target = id;
    if (id == st.cur) { begin(IDLE); return; }        // the same tape: nothing to move
    char m[16];
    mark_name(m, id);
    char one;
    int r = op1f_read(CARD, FOLDER, m, &one, 1);
    if (r == OP1F_NOT_NOW) return;                      // the id is read again at the next frame
    st.has_set = r >= 0 ? 1u : 0u;
    after_id();
}

static void set_tape_id() {
    char t[16];
    char* p = put(t, "\"");
    p = put_hex(p, st.target);
    put(p, "\"");
    int a = op1f_value_set(CARD, OP1F_KEEP_TAPE, 0, KEY_ID, t);
    if (a == OP1F_NOT_NOW) { slow("keep the id with the tape"); return; }
    if (a != 0) SAY(1, 9, "tape sounds: the id could not be kept with the tape (answer %d): its sounds will not come back to it", a);
    after_id();
}

// Before the save: cur's h<id>, the new tape's (SWAP), and cur's flat copies as they stand (its set at its last save),
// one file a frame; then cur's h<id> cleared, so that a cut during the move never leaves it claiming a stale file.
static void pre_read() {
    char* mem = (char*)op1f_memory(CARD, ASK_MEMORY);
    if (mem == 0 && st.ms - st.phase_ms < (u32)MEMORY_WAIT_MS) return;
    char n[40];
    switch (st.k) {
    case 0:
        if (!read_have(st.from, &st.have_from)) return;
        break;
    case 1:
        if (st.has_set && !read_have(st.target, &st.have_to)) return;
        break;
    case 2:
    case 3: {
        u32 k = st.k - 2u;
        st.old_len[k] = -1;
        if (mem) {
            flat_name(n, st.from, k, 1);
            int a = op1f_read(CARD, FOLDER, n, mem + k * (u32)SET_ROOM, (unsigned)SET_ROOM);
            if (a == OP1F_NOT_NOW) return;
            st.old_len[k] = a;
        }
        break;
    }
    default:
        if (st.have_from && !write_have(st.from, 0)) return;
        st.k = 0;
        begin(SAVE_SETS);
        return;
    }
    ++st.k;
}

// One file a frame (version 6): each set save writes a JSON file of up to 14 KB, about 80 ms on the unit's disk;
// all four in one frame held the screen and keys for about 0.3 s.
static void save_sets() {
    char n[40];
    if (st.k < (u32)(KINDS * 2)) {
        if (st.k >= (u32)KINDS) {                       // the flat copies, for the comparison: a failure only means
            u32 k = st.k - (u32)KINDS;                  // that kind's slots are all loaded next time
            flat_name(n, st.from, k, 0);
            int a = op1f_sound_set_save(CARD, FOLDER, n, kind_of(k));
            if (a == 0) { slow("save the sounds"); return; }
            if (a < 0) {
                char t[TRACE_W];
                put_int(put(put(put(t, "flat copy not saved "), kind_name(k)), ": "), a);
                trace_add(t);
            }
            ++st.k;
            return;
        }
        set_name(n, st.from, st.k);
        int a = op1f_sound_set_save(CARD, FOLDER, n, kind_of(st.k));
        if (a == 0) { slow("save the sounds"); return; }
        if (a < 0) {
            // Nothing moved yet: the slots keep their sounds, and they stay cur's.
            SAY(1, 10, "tape sounds: %s not written (answer %d): nothing moved, the slots keep their sounds", n, a);
            char t[TRACE_W];
            put_int(put(put(put(t, "set not saved "), kind_name(st.k)), ": "), a);
            trace_add(t);
            begin(IDLE);
            return;
        }
        char t[TRACE_W];
        put(put(put(t, "set saved "), kind_name(st.k)), "");
        trace_add(t);
        ++st.k;
        return;
    }
    st.same = 0;
    st.unchanged = 0;
    begin(COMPARE);
}

// ---------------------------------------------------------------- the same sounds

// The elements of a set file (a JSON array of eight objects): where each begins in `b` and how long it is. Answers how
// many there are, or -1 when the text is not an array of up to eight objects or arrays.
static int split(const char* b, u32 n, u32* at, u32* len) {
    u32 i = 0;
    while (i < n && (b[i] == ' ' || b[i] == '\t' || b[i] == '\r' || b[i] == '\n')) ++i;
    if (i >= n || b[i] != '[') return -1;
    int depth = 0, count = 0;
    u32 in_str = 0, esc = 0, start = 0;
    for (; i < n; ++i) {
        char c = b[i];
        if (in_str) {
            if (esc) esc = 0;
            else if (c == '\\') esc = 1;
            else if (c == '"') in_str = 0;
            continue;
        }
        if (c == '"') { if (depth == 1) return -1; in_str = 1; continue; }
        if (c == '{' || c == '[') {
            if (depth == 1) start = i;
            ++depth;
            continue;
        }
        if (c == '}' || c == ']') {
            --depth;
            if (depth == 0) return count;
            if (depth == 1) {
                if (count >= SLOTS) return -1;
                at[count] = start;
                len[count] = i + 1u - start;
                ++count;
            }
            if (depth < 0) return -1;
        }
    }
    return -1;
}

static u32 bits(u32 v) {                                // no runtime: counted by hand
    u32 c = 0;
    for (; v; v &= v - 1u) ++c;
    return c;
}

// 1 when `what` is found in the `len` bytes at `a`.
static int contains(const char* a, u32 len, const char* what) {
    u32 w = 0;
    while (what[w]) ++w;
    for (u32 i = 0; i + w <= len; ++i) {
        u32 j = 0;
        while (j < w && a[i + j] == what[j]) ++j;
        if (j == w) return 1;
    }
    return 0;
}

static int same_text(const char* a, u32 alen, const char* b, u32 blen) {
    if (alen != blen) return 0;
    for (u32 i = 0; i < alen; ++i) if (a[i] != b[i]) return 0;
    return 1;
}

static void trace_bits(char* p, u32 mask) {
    for (u32 s = 0; s < (u32)SLOTS; ++s) *p++ = (mask >> s) & 1u ? (char)('0' + s) : '-';
    *p = 0;
}

// cur's set of each kind (just saved), one kind a frame, beside its set as last saved (unchanged slots) and, in a SWAP,
// beside the new tape's (kept slots). Anything that cannot be read or split counts as changed and not the same: those
// slots are copied, moved and loaded as in version 2.
static void compare() {
    char* mem = (char*)op1f_memory(CARD, ASK_MEMORY);
    if (mem == 0) {
        SAY(2, 24, "tape sounds: no working memory to compare the sets: every slot is copied or loaded");
        trace_add("compare: no memory");
        begin(st.has_set ? (u32)JOURNAL_GIVE : (u32)COPY_SLOTS);
        return;
    }
    if (st.k >= (u32)KINDS) {
        SAY(3, 25, "tape sounds: %u of 16 slots the same on both tapes, %u unchanged since the last save", bits(st.same), bits(st.unchanged));
        begin(st.has_set ? (u32)COPY_SAME : (u32)COPY_SLOTS);
        return;
    }
    u32 k = st.k;
    char* old_buf = mem + k * (u32)SET_ROOM;
    char* cur_buf = mem + 2u * (u32)SET_ROOM;
    char* new_buf = mem + 3u * (u32)SET_ROOM;
    char n[40];
    flat_name(n, st.from, k, 1);
    int a = op1f_read(CARD, FOLDER, n, cur_buf, (unsigned)SET_ROOM);
    if (a == OP1F_NOT_NOW) return;
    int b = -1;
    if (st.has_set) {
        flat_name(n, st.to[k], k, 1);
        b = op1f_read(CARD, FOLDER, n, new_buf, (unsigned)SET_ROOM);
        if (b == OP1F_NOT_NOW) return;
    }
    u32 at_a[SLOTS], len_a[SLOTS], at_b[SLOTS], len_b[SLOTS], at_o[SLOTS], len_o[SLOTS];
    int ca = a > 0 ? split(cur_buf, (u32)a, at_a, len_a) : -1;
    int cb = b > 0 ? split(new_buf, (u32)b, at_b, len_b) : -1;
    int co = st.old_len[k] > 0 ? split(old_buf, (u32)st.old_len[k], at_o, len_o) : -1;
    u32 same = 0, unchanged = 0;
    if (ca == SLOTS) {
        for (u32 s = 0; s < (u32)SLOTS; ++s) {
            const char* e = cur_buf + at_a[s];
            if (co == SLOTS && same_text(e, len_a[s], old_buf + at_o[s], len_o[s])) unchanged |= 1u << s;
            // A synth sampler's element says nothing of its recording's content, so a sampler is always loaded.
            // A drum kit's slice points and time do tell its recording apart.
            if (cb == SLOTS && same_text(e, len_a[s], new_buf + at_b[s], len_b[s]) &&
                !(k == 0u && contains(e, len_a[s], "\"type\":\"sampler\"")))
                same |= 1u << s;
        }
    }
    st.same |= same << (k * 8u);
    st.unchanged |= unchanged << (k * 8u);
    char t[TRACE_W];
    char* p = put(put(put(t, "same "), kind_name(k)), " ");
    trace_bits(p, same);
    p = put(p + SLOTS, " has ");
    trace_bits(p, unchanged & (st.have_from >> (k * 8u)));
    p += SLOTS;
    if (ca != SLOTS || (st.has_set && cb != SLOTS)) { p = put_int(put(p, " r"), a); p = put_int(put(p, "/"), b); }
    trace_add(t);
    ++st.k;
}

// The recordings of the slots in `want` copied beside cur's set (op1f_sound_save writes <name>.json and <name>.raw;
// the .raw is what a set load takes). One recording's copy a frame: the others answer 0 and go at a later frame.
// Answers 1 once every slot in `want` is done. A slot whose copy fails is counted in `failed_mask`.
static int copy_mask(u32 want, u32* failed_mask) {
    if (st.done == 0) {                                 // the first call of the phase: what stays valid
        st.have_from &= st.unchanged;
        st.copied = 0;
    }
    char n[40];
    for (u32 k = 0; k < (u32)KINDS; ++k) {
        for (u32 s = 0; s < (u32)SLOTS; ++s) {
            u32 bit = 1u << (k * 8u + s);
            if (!(want & bit) || (st.done & bit)) continue;
            if (st.have_from & st.unchanged & bit) { st.done |= bit; continue; }   // already in cur's folder
            slot_name(n, st.from, k, s);
            int a = op1f_sound_save(CARD, FOLDER, n, kind_of(k), s, OP1F_SOUND_KEEP_RECORDING);
            if (a == 0) continue;
            st.done |= bit;
            trace_slot("copied", k, s, "=", a);
            if (a < 0) {
                *failed_mask |= bit;
                SAY(2, 11, "tape sounds: %s not copied (answer %d)", n, a);
            } else {
                st.copied |= bit;
            }
        }
    }
    return (st.done & want) == want;
}

// ADOPT: every slot's recording copied beside cur's set.
static void copy_slots() {
    u32 bad = 0;
    int all = copy_mask((u32)ALL_BOTH, &bad);
    st.failed += bits(bad);
    if (!all) { slow("copy the recordings"); return; }
    st.have_from |= st.copied;
    begin(HAVE_FROM);
}

// SWAP: the kept slots' recordings copied beside cur's set. A slot whose copy fails is not kept: it is moved and
// loaded as any other.
static void copy_same() {
    u32 bad = 0;
    int all = copy_mask(st.same, &bad);
    if (bad) {
        st.same &= ~bad;
        trace_add("copy failed: slot(s) loaded instead");
    }
    if (!all) { slow("copy the kept recordings"); return; }
    st.have_from |= st.copied;
    begin(HAVE_FROM);
}

// ---------------------------------------------------------------- quiet keys

// Called every frame: what the notes heard say. A note held with no news at all for HELD_STALE_MS is forgotten (an end
// may never come: the instrument ends notes itself), and a change of the unit's mode clears them.
static void watch_notes(const Op1fFrame* now) {
    u32 ev = note_events;
    if (ev != st.seen_events) { st.seen_events = ev; st.last_note_ms = st.ms; }
    u32 any = 0;
    for (u32 i = 0; i < (u32)(KINDS * 4); ++i) any |= held[i];
    if (now->mode != st.mode) {
        st.mode = now->mode;
        for (u32 i = 0; i < (u32)(KINDS * 4); ++i) held[i] = 0;
        any = 0;
    }
    if (any && st.ms - st.last_note_ms > (u32)HELD_STALE_MS) {
        for (u32 i = 0; i < (u32)(KINDS * 4); ++i) held[i] = 0;
        if (!st.held_forgot) { st.held_forgot = 1; trace_add("held notes forgotten (no news)"); }
    }
}

static int keys_quiet() {
    for (u32 i = 0; i < (u32)(KINDS * 4); ++i) if (held[i]) return 0;
    return st.ms - st.last_note_ms >= (u32)QUIET_MS;
}

// SWAP: each slot's recording moved into cur's folder, one move a frame. A slot with none answers OP1F_NO_FILE: done.
static void give() {
    char n[40];
    while (st.idx < (u32)ALL) {
        u32 k = st.idx >> 3, s = st.idx & 7u;
        if (st.same & (1u << st.idx)) { ++st.idx; continue; }   // kept: its recording stays on the slot
        slot_name(n, st.from, k, s);
        int a = op1f_sound_give(CARD, FOLDER, n, kind_of(k), s);
        if (a == 0) { slow("move the recordings"); return; }
        if (a == OP1F_NO_FILE) { st.have_from |= 1u << st.idx; ++st.idx; continue; }
        if (a == 1) {
            st.have_from |= 1u << st.idx;
            trace_slot("gave", k, s, 0, 0);
            ++st.idx;
            return;                                     // one move a frame
        }
        // Some recordings may be in cur's folder already: cur's own set goes back on the slots, which takes them back.
        SAY(1, 12, "tape sounds: %s not moved (answer %d): the sounds that were on the slots are put back", n, a);
        trace_slot("give FAILED", k, s, "=", a);
        st.to[0] = st.to[1] = st.from;
        st.target = st.from;
        begin(JOURNAL_LOAD);
        return;
    }
    begin(MARK_SWAP);
}

static void next_slot() {
    ++st.idx;
    st.asked = 0;
    st.retries = 0;
    st.slow_said = 0;
    st.phase_ms = st.ms;
    st.next_ms = st.ms + (u32)GAP_MS;
}

// SWAP: the new tape's set onto the slots, one slot at a time: asked, then told loaded and no longer busy.
static u32 built_slot(u32 k) { return *(volatile const u32*)BUILT_SLOT[k] & 7u; }

static void trace_built(const char* what) {
    char t[TRACE_W];
    put_dec(put(put_dec(put(put(t, what), " synth "), built_slot(0)), " drum "), built_slot(1));
    trace_add(t);
}

// LOAD's start (and a resume's): the slot each instrument plays now is loaded last.
static void start_load() {
    st.act[0] = built_slot(0);
    st.act[1] = built_slot(1);
    st.loaded = 0;
    trace_built("on screen:");
    begin(LOAD);
}

static void load() {
    if (st.idx >= (u32)ALL) {
        trace_built("after the loads, on screen:");
        begin(JOURNAL_IDLE);
        return;
    }
    u32 k = st.idx >> 3, q = st.idx & 7u, a = st.act[k];
    u32 s = q == 7u ? a : (q < a ? q : q + 1u), bit = 1u << s, b16 = 1u << (k * 8u + s);
    if (!st.asked) {
        if (st.same & b16) {                            // the same sound on both tapes: not loaded again,
            if (q != 7u || !((st.loaded >> (k * 8u)) & 0xffu)) {   // unless it is the slot on screen after others
                trace_slot("kept", k, s, 0, 0);
                ++st.idx;
                return;
            }
        }
        if ((int)(st.ms - st.next_ms) < 0) return;
        if (!keys_quiet()) {                            // a load while a note sounds froze the unit: wait
            if (!st.quiet_said) {
                st.quiet_said = 1;
                trace_slot("waiting for quiet keys", k, s, 0, 0);
            }
            return;
        }
        st.quiet_said = 0;
        // The load takes the recording out of the source tape's folder: its h<id> no longer claims it, first.
        u32 src = st.to[k];
        u32* have = src == st.from ? &st.have_from : src == st.target ? &st.have_to : 0;
        if (have && (*have & b16)) {
            if (!write_have(src, *have & ~b16)) return;
            *have &= ~b16;
        }
        char n[40];
        set_name(n, st.to[k], k);
        trace_slot("asking", k, s, 0, 0);
        trace_flush();                                  // on the disk before the load is asked
        told[k] &= ~bit;
        key_guard = 1;                                  // no note reaches the firmware while the load runs
        int r = op1f_sound_set_load(CARD, FOLDER, n, kind_of(k), s, OP1F_SOUND_TAKE_FILE);
        int a = r;
        if (a == 1) {
            if (st.same & b16) trace_slot("the slot on screen, again", k, s, 0, 0);
            st.loaded |= b16;
            st.asked = 1;
            st.ask_ms = st.ms;
            trace_slot("asked", k, s, 0, 0);
            trace_flush();
            return;
        }
        if (a == 0) { slow("load the sounds"); return; }
        if (a == OP1F_NO_FILE && st.to[k] != st.from) {
            // The tape's set is gone: cur's set of that kind (just saved) goes back on the slots instead.
            SAY(1, 13, "tape sounds: %s.json is missing: the %s sounds that were on the slots are put back", n, kind_name(k));
            trace_slot("set missing, old set used", k, s, 0, 0);
            st.to[k] = st.from;
            return;
        }
        if (a == OP1F_FAILED && ++st.retries < (u32)RETRY_MOST) return;
        ++st.failed;
        SAY(1, 14, "tape sounds: %s slot %u not loaded (answer %d)", n, s, a);
        trace_slot("load REFUSED", k, s, "=", a);
        next_slot();
        return;
    }
    int busy = op1f_sound_busy((int)kind_of(k), (int)s);
    if ((told[k] & bit) && busy <= 0) {
        trace_slot("landed", k, s, "ms", (int)(st.ms - st.ask_ms));
        st.guard_until = st.ms + (u32)GUARD_MS;
        next_slot();
        return;
    }
    if (st.ms - st.ask_ms > (u32)SLOT_WAIT_MS) {
        ++st.failed;
        SAY(2, 15, "tape sounds: %s slot %u did not end in time (told %u, busy %d): let go", kind_name(k), s, (told[k] & bit) ? 1u : 0u, busy);
        trace_slot((told[k] & bit) ? "TIMEOUT told, still busy" : "TIMEOUT never told", k, s, "busy", busy);
        st.guard_until = st.ms + (u32)GUARD_MS;
        next_slot();
    }
}

// job.bin at the start: a swap cut short is finished.
static int check_journal() {
    u32 w[JOB_WORDS];
    int got = op1f_read(CARD, FOLDER, JOB_FILE, w, sizeof w);
    if (got == OP1F_NOT_NOW) return 0;
    st.checked = 1;
    if (got >= 8 && (w[0] == JOB_MAGIC_1 || w[0] == JOB_MAGIC_2) && w[1] != (u32)JOB_IDLE) {
        SAY(2, 22, "tape sounds: job.bin is version %u's, from a move not finished: it is not taken up", w[0] == JOB_MAGIC_1 ? 1u : 2u);
        trace_add("start: older version's job.bin left alone");
        return 1;
    }
    if (got != (int)sizeof w || w[0] != JOB_MAGIC || w[2] == 0 || w[3] == 0) return 1;
    if (w[1] != (u32)JOB_GIVE && w[1] != (u32)JOB_LOAD) return 1;
    st.from = w[2];
    st.target = w[3];
    st.to[0] = st.to[1] = w[3];
    st.same = w[4] & (u32)ALL_BOTH;
    st.cur = w[2];
    if (!read_have(st.from, &st.have_from)) st.have_from = 0;     // cleared before the move began: 0 or its kept slots
    if (!read_have(st.target, &st.have_to)) st.have_to = 0;
    st.has_set = 1;
    st.move_ms = st.ms;
    char a[16], b[16];
    tape_name(a, st.from);
    tape_name(b, st.target);
    SAY(2, 16, "tape sounds: the move from %s to %s was cut short: it is finished now (%s)", a, b, w[1] == (u32)JOB_GIVE ? "moving out" : "loading");
    trace_move(w[1] == (u32)JOB_GIVE ? "RESUME giving" : "RESUME loading", st.from, st.target);
    if (w[1] == (u32)JOB_GIVE) begin(GIVE);
    else start_load();
    return 1;
}

static void step() {
    switch (st.phase) {
    case READ_ID: read_tape_id(); break;
    case SET_ID: set_tape_id(); break;
    case PRE_READ: pre_read(); break;
    case SAVE_SETS: save_sets(); break;
    case COMPARE: compare(); break;
    case COPY_SAME: copy_same(); break;
    case HAVE_FROM:
        if (write_have(st.from, st.have_from)) begin(st.has_set ? (u32)JOURNAL_GIVE : (u32)MARK_ADOPT);
        break;
    case COPY_SLOTS: copy_slots(); break;
    case MARK_ADOPT:
        if (!mark(st.from)) break;
        st.cur = st.target;
        if (st.failed) SAY(2, 19, "tape sounds: %u recording(s) not copied", st.failed);
        {
            char a[16], b[16];
            tape_name(a, st.from);
            tape_name(b, st.cur);
            if (st.cur) SAY(3, 23, "tape sounds: %s's sounds saved; they are %s's now", a, b);
            else SAY(3, 27, "tape sounds: SOUNDS PER TAPE off: %s's sounds saved; the slots keep them, as no tape's", a);
            char t[TRACE_W];
            put_dec(put(put_dec(put(t, "ADOPT done, failed "), st.failed), ", ms "), st.ms - st.move_ms);
            trace_add(t);
        }
        st.failed = 0;
        begin(IDLE);
        break;
    case JOURNAL_GIVE:
        if (journal(JOB_GIVE)) begin(GIVE);
        break;
    case GIVE: give(); break;
    case MARK_SWAP:
        if (st.k == 0) {                                // the given recordings are in cur's folder now
            if (!write_have(st.from, st.have_from)) break;
            st.k = 1;
        }
        if (mark(st.from)) begin(JOURNAL_LOAD);
        break;
    case JOURNAL_LOAD:
        if (journal(JOB_LOAD)) start_load();
        break;
    case LOAD: load(); break;
    case JOURNAL_IDLE:
        if (!journal(JOB_IDLE)) break;
        st.cur = st.target;
        {
            char n[16];
            tape_name(n, st.cur);
            if (st.failed) SAY(2, 20, "tape sounds: %s's sounds are on the slots, %u slot(s) not loaded", n, st.failed);
            else SAY(3, 21, "tape sounds: %s's sounds are on the slots", n);
            char t[TRACE_W];
            put_dec(put(put_dec(put(put_dec(put(t, "SWAP done, failed "), st.failed), ", kept "), bits(st.same)), ", ms "), st.ms - st.move_ms);
            trace_add(t);
            u32 hb = keys_held_back;
            if (hb) {
                keys_held_back = 0;
                put_dec(put(t, "keys held back during loads: "), hb);
                trace_add(t);
            }
        }
        st.failed = 0;
        begin(IDLE);
        break;
    default: begin(IDLE); break;
    }
}

// SOUNDS PER TAPE turned off with a tape's sounds on the slots: that tape's set saved as an ADOPT saves it, the slots
// keeping their sounds, which then belong to no tape (cur 0). Tape loads move nothing until it is on again.
static void start_sounds_off() {
    st.from = st.cur;
    st.target = 0;
    st.has_set = 0;
    st.to[0] = st.to[1] = 0;
    st.have_from = st.have_to = 0;
    st.move_ms = st.ms;
    trace_move("SOUNDS PER TAPE off: saving", st.from, 0);
    begin(PRE_READ);
}

static void sounds_frame(const Op1fFrame* now);

extern "C" void ts_frame(const Op1fFrame* now) OP1F_NAMED("ts_frame");
extern "C" void ts_frame(const Op1fFrame* now) {
    if (now->bytes < (u32)FRAME_LEVEL_4) return;
    save_mod_part_frame(now);                           // version 7: the mixer's part first, as tape recall calls it
    sounds_frame(now);
    qz_part_frame(now);                                 // version 9: quantize
    th_part_frame(now);                                 // version 9: threshold recording
    st_part_frame(now);                                 // version 9.2: the settings page with groups
}

static void sounds_frame(const Op1fFrame* now) {
    st.ms = now->ms;
    if (!st.started) {
        st.started = 1;
        st.start_ms = now->ms;
        st.first_ms = now->ms;
        rng = now->ms ^ 0xa5a5a5a5u;
        SAY(3, 17, "tape sounds 9: started");
    }
    watch_notes(now);
    // Keys are held back only while a load is asked or just landed; a guard is never left on by a phase that ended.
    if (key_guard && !(st.phase == (u32)LOAD && st.asked) && (int)(st.ms - st.guard_until) >= 0) key_guard = 0;
    if (now->disk) return;                              // the computer owns the folder: everything waits
    // The unit loads its own sounds onto the slots for several seconds after a start (a log's kit reads end about 7 s
    // after the first frame). A move during them makes those loads find no file (version 1 lost a drum kit's
    // recording so, resuming at the first frame): nothing is read, moved or resumed before the quiet time. A tape
    // told meanwhile waits in tape_told.
    if (now->ms - st.first_ms < (u32)START_QUIET_MS) return;
    if (!st.checked && !check_journal()) return;

    if (st.phase == (u32)IDLE) {
        u32 on = sounds_on();
        if (!on && !st.sounds_off) {
            st.sounds_off = 1;
            tape_told = 0;
            if (st.cur) start_sounds_off();
            else trace_add("SOUNDS PER TAPE off");
        } else if (on && st.sounds_off) {
            st.sounds_off = 0;                          // cur is 0: the tape on screen takes what plays, as at a start
            st.start_ms = now->ms - (u32)BOOT_WAIT_MS - 1u;
            SAY(3, 28, "tape sounds: SOUNDS PER TAPE on: the tape on screen takes the sounds playing");
            trace_add("SOUNDS PER TAPE on");
        }
    }
    if (st.phase == (u32)IDLE && st.sounds_off) {
        tape_told = 0;                                  // off: a tape load moves nothing
    } else if (st.phase == (u32)IDLE) {
        if (tape_told) {
            tape_told = 0;
            st.made = tape_made;
            begin(READ_ID);
        } else if (st.cur == 0 && now->ms - st.start_ms > (u32)BOOT_WAIT_MS) {
            st.made = 0;
            st.start_ms = now->ms;
            SAY(3, 18, "tape sounds: no tape told since the start: the tape's id is read");
            begin(READ_ID);
        }
    }
    if (st.phase != (u32)IDLE) step();
    trace_flush();
}
