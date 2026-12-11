// settings: tape sounds' own settings page, with its settings in groups (tape sounds 9.2).
//
// The base draws one flat list of a pack's options under PACKS. As the pack grows that list gets long, and a long name
// runs into its value (SOUNDS PER TAPE did, 12/11). So the options ask names `open` (ts_open): the base then lists
// the pack under PACKS but draws none of its options, and pressing the ochre knob on its name calls ts_open, which
// opens this page. It is laid out as the unit's own settings screen (settings.svg.make, settings_svg.py):
//   - left, the groups: PER TAPE, QUANTIZE, THRESHOLD. The blue knob picks one, as it picks the unit's categories.
//   - right, the chosen group's settings: the ochre knob picks a row, the red knob changes its value (four detents a
//     step for a switch or a list, one for a number, as the base's own list turns them).
//   - T1 closes the page: the unit's PACKS list is back, as after the base's own list.
// The values are still the card's options, under their old names in user/pf/.options: the page reads them with
// op1f_option and sets them with op1f_option_set (from the frame function only). So nothing an owner set is lost.
//
// While the page is shown it takes the four knobs, their clicks and presses, and T1 to T4; the other keys go on to
// the unit (a mode key leaves settings, and the base closes the page). The input function, which may run on the audio
// thread, only adds to single words; the frame function does the rest.

#include "build_r6e_card.h"

typedef unsigned u32;

extern "C" const Op1fCard op1f_card_tape_sounds OP1F_NAMED("op1f_card_tape_sounds");
#define SCARD (&op1f_card_tape_sounds)

static const char LOG_FILE[] = "packs/settings.cpp";
static const char PICTURE[] = "settings.svg";
enum { FRAME_LEVEL_4 = 40, INPUT_LEVEL_4 = 40, LOG_MOST = 60, GROUPS = 3, ROWS = 3, STEP = 1024, KNOB_BLUE = 0,
       KNOB_OCHRE = 1, KNOB_RED = 3, KEY_T1 = 6, KEY_T4 = 9, CLICK_LOW = 54, CLICK_HIGH = 57, PRESS_LOW = 61,
       PRESS_HIGH = 64, NAME_WIDTH = 190, VALUE_WIDTH = 110, ROW_PITCH_X1024 = 23211 };   // 22.67 px a row

enum { SWITCH = 0, LIST = 1, NUMBER = 2 };
struct Setting { const char* name; unsigned option, kind, last; int low; const char* const* words; };
// The firmware's letters are written from lower case (a capital shows as a small letter), so every text here is.
static const char* const GRID_WORDS[5] = {"1/8", "1/16", "1/32", "1/8t", "1/16t"};
static const char* const LEVEL_WORDS[8] = {"te", "-60", "-54", "-48", "-42", "-36", "-30", "-24"};
// The card's options (recipe.json): 0 SOUNDS PER TAPE, 1 MIXER PER TAPE, 2 QUANTIZE, 3 STRENGTH (0 to 100), 4 GRID,
// 5 THRESHOLD REC, 6 THRESHOLD.
static const Setting SETTINGS[GROUPS][ROWS] = {
    {{"sounds", 0, SWITCH, 1, 0, 0}, {"mixer", 1, SWITCH, 1, 0, 0}, {0, 0, 0, 0, 0, 0}},
    {{"quantize", 2, SWITCH, 1, 0, 0}, {"strength", 3, NUMBER, 100, 0, 0}, {"grid", 4, LIST, 4, 0, GRID_WORDS}},
    {{"threshold rec", 5, SWITCH, 1, 0, 0}, {"level", 6, LIST, 7, 0, LEVEL_WORDS}, {0, 0, 0, 0, 0, 0}},
};
static const char* const GROUP_NAMES[GROUPS] = {"per tape", "quantize", "threshold"};
static const char* const PART_G[GROUPS] = {"ts_g0", "ts_g1", "ts_g2"};
static const char* const PART_GC[GROUPS] = {"ts_G0", "ts_G1", "ts_G2"};
static const char* const PART_R[ROWS] = {"ts_r0", "ts_r1", "ts_r2"};
static const char* const PART_RC[ROWS] = {"ts_R0", "ts_R1", "ts_R2"};
static const char* const PART_V[ROWS] = {"ts_v0", "ts_v1", "ts_v2"};

// Shared between the input function (any thread) and the frame function: single words, written by one side each.
static volatile u32 want_open;                          // ts_open was called: open the page at the next frame
static volatile int blue_turn, ochre_turn, red_turn;    // the knobs' turns taken (1024 a detent), totals
static volatile u32 close_asked;                        // T1 went down on the page: a count

static struct {
    u32 asked, opens, closes, sets, shown_was, close_seen, frames_shown;
    int blue_seen, ochre_seen, red_seen, red_left;
    u32 group, row;
    void* doc;
    void* bar;
} st;
static u32 lines;
#define SAY(level, n, ...) do { if (lines < (u32)LOG_MOST) { ++lines; op1f_log((level), LOG_FILE, (n), __VA_ARGS__); } } while (0)

extern "C" void ts_open() OP1F_NAMED("ts_open");
extern "C" void ts_open() { want_open = want_open + 1; }

static u32 rows_in(u32 g) {
    u32 n = 0;
    while (n < (u32)ROWS && SETTINGS[g][n].name) ++n;
    return n;
}

// While the page is shown: the knobs, their clicks and presses, T1 to T4. Single words only (any thread).
extern "C" int st_part_input(const Op1fInput* e) OP1F_NAMED("st_part_input");
extern "C" int st_part_input(const Op1fInput* e) {
    if (e->bytes < (u32)INPUT_LEVEL_4 || !e->mine) return 0;
    if (e->what == (u32)OP1F_TURN) {
        if (e->key == (u32)KNOB_BLUE) blue_turn = blue_turn + e->turn;
        else if (e->key == (u32)KNOB_OCHRE) ochre_turn = ochre_turn + e->turn;
        else if (e->key == (u32)KNOB_RED) red_turn = red_turn + e->turn;
        return 1;                                        // the grey knob too: nothing under the page moves
    }
    u32 k = e->key;
    int ours = (k >= (u32)KEY_T1 && k <= (u32)KEY_T4) || (k >= (u32)CLICK_LOW && k <= (u32)CLICK_HIGH) ||
               (k >= (u32)PRESS_LOW && k <= (u32)PRESS_HIGH);
    if (!ours) return 0;
    if (e->what == (u32)OP1F_DOWN && k == (u32)KEY_T1) close_asked = close_asked + 1;
    return 1;
}

// Whole detents out of a running total, by subtraction (the pack links no division): `left` keeps the rest.
static int detents(int total, int* seen, int* left, int per) {
    int d = total - *seen;
    *seen = total;
    *left += d;
    int n = 0;
    while (*left >= per) { *left -= per; ++n; }
    while (*left <= -per) { *left += per; --n; }
    return n;
}

static void number_text(char* out, int v) {
    u32 n = 0;
    if (v < 0) { out[n++] = '-'; v = -v; }
    char d[4];
    u32 k = 0;
    do { int t = 0; while (v >= 10) { v -= 10; ++t; } d[k++] = (char)('0' + v); v = t; } while (v && k < 4u);
    while (k) out[n++] = d[--k];
    out[n] = 0;
}

static void dress() {
    void* d = st.doc;
    for (u32 g = 0; g < (u32)GROUPS; ++g) {
        op1f_text(d, PART_G[g], g == st.group ? "" : GROUP_NAMES[g], 0);
        op1f_text(d, PART_GC[g], g == st.group ? GROUP_NAMES[g] : "", 0);
    }
    if (st.bar) {
        int m[9] = {1024, 0, 0, 0, 1024, 0, 0, (int)(st.group * (u32)ROW_PITCH_X1024), 1024};
        op1f_move(st.bar, m);
    }
    for (u32 r = 0; r < (u32)ROWS; ++r) {
        const Setting& s = SETTINGS[st.group][r];
        char v[8];
        v[0] = 0;
        if (s.name) {
            int p = op1f_option(SCARD, s.option);
            if (p < 0) p = 0;
            if (s.kind == (u32)SWITCH) { v[0] = 'o'; v[1] = p ? 'n' : 'f'; v[2] = p ? 0 : 'f'; v[3] = 0; }
            else if (s.kind == (u32)LIST) { const char* w = (u32)p <= s.last ? s.words[p] : "?"; u32 i = 0; while (w[i] && i < 7u) { v[i] = w[i]; ++i; } v[i] = 0; }
            else number_text(v, s.low + p);
        }
        op1f_text(d, PART_R[r], s.name && r != st.row ? s.name : "", NAME_WIDTH);
        op1f_text(d, PART_RC[r], s.name && r == st.row ? s.name : "", NAME_WIDTH);
        op1f_text(d, PART_V[r], v, VALUE_WIDTH);
    }
}

static void change(int steps) {
    const Setting& s = SETTINGS[st.group][st.row];
    if (!s.name || !steps) return;
    int p = op1f_option(SCARD, s.option);
    if (p < 0) return;
    int q = p + steps;
    if (q < 0) q = 0;
    if (q > (int)s.last) q = (int)s.last;
    if (q == p) return;
    int answer = op1f_option_set(SCARD, s.option, (unsigned)q);
    ++st.sets;
    SAY(3, 6, "settings: %s %s: %d -> %d (%d)", GROUP_NAMES[st.group], s.name, p, q, answer);
}

extern "C" void st_part_frame(const Op1fFrame* now) OP1F_NAMED("st_part_frame");
extern "C" void st_part_frame(const Op1fFrame* now) {
    if (now->bytes < (u32)FRAME_LEVEL_4) return;
    if (!st.asked) {                                     // once, at the first frame: the picture and its bar
        st.asked = 1;
        st.doc = op1f_picture(SCARD, PICTURE);
        st.bar = st.doc ? op1f_node(st.doc, "ts_bar") : 0;
        SAY(3, 1, "settings (tape sounds 9.2): the page's picture %s, its bar %s", st.doc ? "made" : "NOT made",
            st.bar ? "found" : "not found");
        st.close_seen = close_asked;
        st.blue_seen = blue_turn; st.ochre_seen = ochre_turn; st.red_seen = red_turn;
    }
    u32 w = want_open;
    if (w != st.opens) {
        st.opens = w;
        if (st.doc) {
            st.group = 0; st.row = 0; st.red_left = 0;
            st.blue_seen = blue_turn; st.ochre_seen = ochre_turn; st.red_seen = red_turn;
            st.close_seen = close_asked;
            dress();
            int ok = op1f_page_open(SCARD, st.doc);
            SAY(3, 2, "settings: the page asked open (%d), on screen %d", ok, now->screen);
        } else {
            SAY(2, 3, "settings: no picture: the page cannot open");
        }
    }
    u32 shown = st.doc && now->page == SCARD;
    if (shown != st.shown_was) {
        SAY(3, 4, "settings: the page %s (%d frames shown)", shown ? "shown" : "gone", st.frames_shown);
        st.shown_was = shown;
        if (!shown) st.frames_shown = 0;
    }
    if (!shown) return;
    ++st.frames_shown;
    u32 c = close_asked;
    if (c != st.close_seen) {
        st.close_seen = c;
        ++st.closes;
        op1f_page_close(SCARD);
        return;
    }
    int zero = 0;
    int gb = detents(blue_turn, &st.blue_seen, &zero, STEP);
    zero = 0;
    int rb = detents(ochre_turn, &st.ochre_seen, &zero, STEP);
    if (gb) {
        int g = (int)st.group + gb;
        if (g < 0) g = 0;
        if (g > GROUPS - 1) g = GROUPS - 1;
        if ((u32)g != st.group) { st.group = (u32)g; st.row = 0; st.red_left = 0; }
    }
    if (rb) {
        int r = (int)st.row + rb, n = (int)rows_in(st.group);
        if (r < 0) r = 0;
        if (r > n - 1) r = n - 1;
        if ((u32)r != st.row) { st.row = (u32)r; st.red_left = 0; }
    }
    const Setting& s = SETTINGS[st.group][st.row];
    int per = s.kind == (u32)NUMBER ? STEP : 4 * STEP;
    change(detents(red_turn, &st.red_seen, &st.red_left, per));
    dress();
}
