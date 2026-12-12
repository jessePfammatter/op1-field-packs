// The tubes page: each header column shows the knob it edits now (its own, or after a press, its alternate) as
// 0.0-10.0, bright as off/on; the two 6V6s' blue glow grows with Volume (the OP-1 follows the playing; this page
// can't hear it). GUI only: no audio state is read.
#include "display.h"
namespace opxy { namespace extensions { namespace tubes {
namespace {
const i32 unit = draw::unit;
enum { BRIGHT_SLOT = 6 };
u32 tenths(i32 q31) {                                 // a 0..1 control as 0..100 tenths, rounded
    const u32 v = static_cast<u32>(q31 < 0 ? 0 : q31) >> 15;            // 0..65535
    const u32 t = (v * 100u + 32768u) >> 16;
    return t > 100u ? 100u : t;
}
void tenths_text(char* out, u32 t) {                  // "4.5", "10.0"; no runtime division
    const u32 whole = (t * 205u) >> 11, part = t - whole * 10u;
    u32 n = 0;
    if (whole >= 10u) { out[n++] = '1'; out[n++] = '0'; } else out[n++] = static_cast<char>('0' + whole);
    out[n++] = '.'; out[n++] = static_cast<char>('0' + part); out[n] = 0;
}
}
void display_reset(DisplayState& state) { state = {}; }
void display(DisplayState& state, const draw::Input& input, Frame& frame) {
    for (u32 i = 0; i < page_controls; ++i) {
        char text[draw::header_capacity];
        const u32 slot = input.shown[i];
        if (slot == BRIGHT_SLOT) { const bool on = input.slots[slot] >= (1 << 30);
            text[0] = 'o'; text[1] = on ? 'n' : 'f'; text[2] = on ? 0 : 'f'; text[3] = 0; }
        else tenths_text(text, tenths(slot < parameter_slots ? input.slots[slot] : 0));
        draw::header(frame, i, text);
    }
    const u32 shade = (tenths(input.slots[0]) * 7u + 50u) * 41u >> 12;   // volume 0 -> 0 .. 10 -> 7
    if (state.started && shade == state.shade) return;
    state.started = 1; state.shade = shade;
    for (u32 n = 0; n < 2; ++n) draw::place(frame, n, 0, 0, unit, shade, draw::fill_and_stroke);
}
}}}
