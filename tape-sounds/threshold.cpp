// threshold: sound on the input starts the tape's take (tape sounds 9).
//
// On the OP-1 Field, REC held on a stopped tape starts a take on the first key, and an armed tape (shift + REC) on
// PLAY. Neither starts on sound coming in on the input. With THRESHOLD REC on, this part does: while REC is held on a
// stopped tape, or the tape is armed, the first sound on the input over the level starts the take, by pressing PLAY
// for the owner. An armed tape also starts on a key, as REC held does.
//
// It listens only while the input is in use, as the unit has it: the input key (the mic key) on, or the synth sound in
// place on an engine that takes the input (AMP or the vocoder). Otherwise the wait is the unit's own, and nothing shows.
//
// The level is the card's option THRESHOLD: TE (the THRESHOLD knob on the unit's own input screen, -48 to 0 dBFS), or
// a fixed -60, -54, -48, -42, -36, -30 or -24 dBFS. Both options are under PACKS > TAPE SOUNDS.
//
// The idea and the firmware's places come from hasis's "recstart" pack (MIT), read from its released file; recstart's
// source is not published and none of its code is here. recstart changes two calls of the firmware; this part changes
// none. Instead:
//   - A listening sound stage (master_out) reads the input's block each audio block (64 frames, all of them) and keeps
//     the loudest sample since the frame function last looked. A listening stage's writes go nowhere: the sound is
//     untouched. It calls nothing.
//   - The frame function (the display thread) sees the tape wait, compares, and presses PLAY through the firmware's
//     key entry, which TE's own sequencers and MIDI also post keys through (it queues into the key loop's ring), then
//     wakes the key loop. One press per wait. While shift is held it waits for shift's release: TE would take a key
//     pressed under shift as shift + PLAY, which plays backward.
//   - The input function, on an armed tape, makes the wait REC held's before a note key goes on to the firmware, so
//     that TE starts the take on that key. The same write is made before the PLAY press on an armed tape, so the take
//     starts at once (no count-in), as REC held's does.
//
// What it reads and writes in the firmware (OS 1.7.3); no place of the firmware is changed:
//   0x848ce528   the tape's wait: 2 REC held on a stopped tape, 5 armed (written 2 over 5, as recstart does)
//   0x119025a0   the input's block: 128 words (64 frames, left and right), Q31
//   0x84ad06f0   TE's THRESHOLD, Q31; 0 or below taken as -40 dBFS, as recstart does
//   0x8400e3bc, 0x8400e3c0   the firmware's time, two words: a key record's last two words
//   0x8c0b2794   the key entry: post a 16-byte key record (key, value, the time); 0x8c0b2530 wakes the key loop
//   0x84c9b114   the input's object (pointer); its byte +0x5c is 1 while the input key has the input off, 0 while on
//                (the audio thread writes it every block, at 0x8fc6123e; found by a memory diff over the key)
//   0x84a01524   the synth slot whose sound is in place; 0x11904714 + 4 x slot its engine type (14 AMP, 15 vocoder)

#include "build_r6e_card.h"

typedef unsigned u32;
typedef int i32;

extern "C" const Op1fCard op1f_card_tape_sounds OP1F_NAMED("op1f_card_tape_sounds");
#define TCARD (&op1f_card_tape_sounds)

typedef void (*PostKeyFn)(u32* record);
typedef void (*VoidFn)();
#define TAPE_WAIT (*(volatile u32*)0x848ce528u)
#define INPUT_BLOCK ((const volatile i32*)0x119025a0u)
#define TE_THRESHOLD (*(volatile i32*)0x84ad06f0u)
#define FW_TIME_A (*(volatile u32*)0x8400e3bcu)
#define FW_TIME_B (*(volatile u32*)0x8400e3c0u)
#define STOCK_POST_KEY ((PostKeyFn)0x8c0b2794u)
#define STOCK_WAKE_KEYS ((VoidFn)0x8c0b2530u)
#define INPUT_OBJECT (*(volatile u32*)0x84c9b114u)
#define SYNTH_BUILT (*(volatile u32*)0x84a01524u)
#define SYNTH_TYPES ((const volatile u32*)0x11904714u)

static const char LOG_FILE[] = "packs/threshold.cpp";
enum { FRAME_LEVEL_4 = 40, INPUT_LEVEL_4 = 40, OPTION_ON = 5, OPTION_LEVEL = 6, ASK_STAGE = 5, LOG_MOST = 60,
       WAIT_HELD = 2, WAIT_ARMED = 5, KEY_PLAY = 34, KEY_SHIFT = 38, NOTE_LOW = 13, NOTE_HIGH = 53, WORDS = 128,
       SCREEN_TAPE = 27, FLASH_MS = 500, METER_X = 460, RED565 = 0xf800, INPUT_OFF_BYTE = 0x5c, ENGINE_AMP = 14,
       ENGINE_VOCODER = 15 };
static const i32 TE_FLOOR = 0x147ae14;                    // -40 dBFS
// THRESHOLD's choices after TE: -60, -54, -48, -42, -36, -30, -24 dBFS as Q31
static const i32 LEVEL_Q31[7] = {2147484, 4284793, 8549286, 17058069, 34035322, 67909396, 135497058};
static const char* const LEVEL_WORD[8] = {"TE", "-60", "-54", "-48", "-42", "-36", "-30", "-24"};

// THRESHOLD REC: on unless the base says off. A single-byte read: any thread.
static int th_on() { return op1f_option(TCARD, (unsigned)OPTION_ON) != 0; }

// The stage (audio thread) and the frame function share single words.
static volatile i32 loudest;        // the loudest |sample| of the input since the frame function took it
static volatile u32 blocks;         // the stage's calls
static volatile u32 armed_keys;     // armed waits made REC held's by a key (the input function)
static volatile i32 watch_level;    // while a wait watches: its level (0: none); the stage notes the first block over it
static volatile u32 over_block;     // that block's number + 1 (0: none yet), for the log's timing

static inline i32 mag(i32 v) { return v < 0 ? (v == (i32)0x80000000 ? 0x7fffffff : -v) : v; }

extern "C" void th_process(Op1fBlock* b) OP1F_NAMED("th_process");
extern "C" void th_process(Op1fBlock* b) {
    (void)b;
    i32 top = loudest;
    for (u32 i = 0; i < (u32)WORDS; ++i) {
        i32 m = mag(INPUT_BLOCK[i]);
        if (m > top) top = m;
    }
    loudest = top;
    i32 wl = watch_level;
    if (wl > 0 && top > wl && !over_block) over_block = blocks + 1;
    blocks = blocks + 1;
}

// A key on an armed tape: the wait becomes REC held's, so TE starts the take on it. Audio-thread rules: one word.
extern "C" int th_part_input(const Op1fInput* e) OP1F_NAMED("th_part_input");
extern "C" int th_part_input(const Op1fInput* e) {
    if (e->bytes < (u32)INPUT_LEVEL_4 || e->what != (u32)OP1F_DOWN) return 0;
    if (e->key < (u32)NOTE_LOW || e->key > (u32)NOTE_HIGH || e->key == (u32)KEY_SHIFT) return 0;
    if (TAPE_WAIT != (u32)WAIT_ARMED || !th_on()) return 0;
    TAPE_WAIT = WAIT_HELD;
    armed_keys = armed_keys + 1;
    return 0;
}

static struct {
    u32 started, waiting, fired, wait_was, since_ms, takes, keys_seen, shift_waits, press_block, use;
    i32 level;
} st;
static u32 lines;
#define SAY(level, n, ...) do { if (lines < (u32)LOG_MOST) { ++lines; op1f_log((level), LOG_FILE, (n), __VA_ARGS__); } } while (0)

// Whether the input reaches the tape, as the unit has it now: 1 the input key on, 2 the synth sound in place on an
// engine that takes the input (AMP, vocoder), 0 neither. The display thread; plain reads of the firmware's words.
static u32 engine_now() {
    u32 slot = SYNTH_BUILT;
    return slot < 8u ? SYNTH_TYPES[slot] : 99u;
}
static u32 input_in_use() {
    u32 o = INPUT_OBJECT;
    if (o >= 0x80000000u && o < 0x90000000u && (o & 3u) == 0 && *(volatile unsigned char*)(o + INPUT_OFF_BYTE) == 0)
        return 1;
    u32 e = engine_now();
    return e == (u32)ENGINE_AMP || e == (u32)ENGINE_VOCODER ? 2u : 0u;
}

static i32 level_now(u32 choice) {
    if (choice >= 1 && choice <= 7) return LEVEL_Q31[choice - 1];
    i32 t = TE_THRESHOLD;
    return t > 0 ? t : TE_FLOOR;
}

// dBFS of a Q31 level, to the nearest whole number, with no division: 6.02 dB a doubling, then half-dB steps.
static i32 dbfs(i32 q) {
    if (q <= 0) return -99;
    i32 c = 0;                                                 // hundredths of a dB
    u32 v = (u32)q;
    while (v < 0x40000000u && c > -9600) { v <<= 1; c -= 602; }
    // v in [2^30, 2^31): 0 .. -6.02 dB more; STEP[k] = 2^31 x 10^(-k/40), k half-dB steps
    static const u32 STEP[13] = {0x7fffffffu, 0x78d6fc9fu, 0x721482c0u, 0x6bb2d604u, 0x65ac8c2fu, 0x5ffc8890u,
                                 0x5a9df7acu, 0x558c4b22u, 0x50c335d4u, 0x4c3ea839u, 0x47faccf0u, 0x43f4057fu,
                                 0x4026e73du};
    i32 k = 0;
    while (k < 12 && v < STEP[k + 1]) ++k;
    c -= 50 * k + 25;                                          // the middle of the half-dB step
    i32 d = 0;
    c = -c + 50;                                               // round: whole dBs of (-c + 0.5 dB)
    while (c >= 100) { c -= 100; ++d; }
    return -d;
}

static void post(u32 key, u32 value) {
    u32 r[4] = {key, value, FW_TIME_A, FW_TIME_B};
    STOCK_POST_KEY(r);
}

static void flash(const Op1fFrame* now, u32 choice) {
    if (!now->canvas || now->screen != (u32)SCREEN_TAPE || now->popup || now->page) return;
    if ((now->ms / FLASH_MS) & 1u) return;
    char m[24];
    u32 n = 0;
    const char* a = "WAITING: INPUT ";
    while (*a) m[n++] = *a++;
    for (const char* w = LEVEL_WORD[choice < 8 ? choice : 0]; *w && n < 20; ) m[n++] = *w++;
    if (choice == 0) {                                         // TE's knob: its level in dB too, "TE -24"
        i32 d = dbfs(st.level);
        m[n++] = ' ';
        if (d < 0) { m[n++] = '-'; d = -d; }
        if (d >= 10) { i32 t = 0; while (d >= 10) { d -= 10; ++t; } m[n++] = (char)('0' + t); }
        m[n++] = (char)('0' + d);
    }
    m[n] = 0;
    i32 w = 6 * (i32)n - 1;                                    // the base font's width at scale 1
    op1f_paint_text(now->canvas, METER_X - 8 - w, 6, m, RED565, 1);   // top right, left of TE's level meter, red
}

extern "C" void th_part_frame(const Op1fFrame* now) OP1F_NAMED("th_part_frame");
extern "C" void th_part_frame(const Op1fFrame* now) {
    if (now->bytes < (u32)FRAME_LEVEL_4) return;
    u32 choice = (u32)op1f_option(TCARD, (unsigned)OPTION_LEVEL);
    if (choice > 7) choice = 0;
    if (!st.started) {
        st.started = 1;
        SAY(3, 1, "threshold (tape sounds 9.1): started, %s, level %s (%d dBFS now), stage %d",
            th_on() ? "on" : "off", LEVEL_WORD[choice], dbfs(level_now(choice)), op1f_stage(TCARD, ASK_STAGE));
    }
    i32 heard = loudest;
    loudest = 0;                                               // a word: the stage may have raised it meanwhile
    u32 w = TAPE_WAIT;
    if (w != st.wait_was) {
        u32 b = blocks, o = over_block;
        SAY(3, 2, "threshold: the tape's wait %d -> %d at %d ms (input %d dBFS, %d blocks)", st.wait_was, w, now->ms,
            dbfs(heard), b);
        if (w == 3u && st.fired && o)                          // the take began: blocks since the input crossed the level
            SAY(3, 8, "threshold: the take began %d blocks after the input crossed the level (%d after the press)",
                b - (o - 1), b - st.press_block);
        st.wait_was = w;
    }
    u32 waiting = (w == (u32)WAIT_HELD || w == (u32)WAIT_ARMED) && th_on() && !now->disk;
    if (!waiting) {
        if (st.waiting && !st.fired)
            SAY(3, 3, "threshold: the wait ended without the input (%d ms)", now->ms - st.since_ms);
        st.waiting = 0; st.fired = 0; watch_level = 0;
        if (armed_keys != st.keys_seen) { st.keys_seen = armed_keys; SAY(3, 4, "threshold: a key started the armed take"); }
        return;
    }
    if (!st.waiting) {
        st.waiting = 1; st.fired = 0; st.since_ms = now->ms; st.use = 3;   // 3: not looked at yet
        SAY(3, 5, "threshold: waiting (%s) for the input over %d dBFS (%s)", w == (u32)WAIT_ARMED ? "armed" : "REC held",
            dbfs(level_now(choice)), LEVEL_WORD[choice]);
    }
    u32 use = input_in_use();
    if (use != st.use) {                                       // the wait began, or the input came into use or left it
        if (use) SAY(3, 9, "threshold: listening: %s", use == 1u ? "the input key is on" : "the synth's engine takes the input");
        else SAY(3, 10, "threshold: not listening: the input key is off and the synth's engine (%d) takes no input",
                 engine_now());
        st.use = use;
        st.level = level_now(choice);
        over_block = 0; watch_level = use ? st.level : 0;
        return;                                                // what was heard before does not count
    }
    if (!use) return;                                          // the unit's own wait: nothing heard, nothing shown
    st.level = level_now(choice);                              // TE's knob may turn while it waits
    watch_level = st.level;
    if (!st.fired && heard > st.level) {
        if (now->shift) {
            if (!st.shift_waits) SAY(3, 6, "threshold: the input is over the level; waiting for shift's release");
            st.shift_waits = 1;
            return;
        }
        st.shift_waits = 0;
        if (w == (u32)WAIT_ARMED) TAPE_WAIT = WAIT_HELD;      // start at once, as REC held does
        post(KEY_PLAY, 1);
        post(KEY_PLAY, 0);
        STOCK_WAKE_KEYS();
        st.fired = 1;
        st.press_block = blocks;
        ++st.takes;
        SAY(3, 7, "threshold: the input (%d dBFS, over %d) started the take %d after %d ms of waiting",
            dbfs(heard), dbfs(st.level), st.takes, now->ms - st.since_ms);
        return;
    }
    if (!st.fired) flash(now, choice);
}
