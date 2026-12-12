// Host test: the OP-XY wrapper runs at stock's input scale (nine bits of headroom), holds its state across blocks,
// answers a reset, passes the input untouched when switched off, stays in range, and the page's knobs reach
// the amp. The master processor passes the master through.
#include "../extension.cpp"
#include <cstdio>

using namespace opxy::extensions::tubes;

static int tone(opxy::i32* block, int b, unsigned& seed) {
    for (int i = 0; i < 64; ++i) {               // a decaying square-ish tone at stock scale, both sides alike
        seed = seed * 1103515245u + 12345u;
        int t = b * 64 + i, env = 20000 - (t % 11025) * 20000 / 11025;
        int s = ((t / 50) & 1 ? env : -env) + (int)((seed >> 20) & 255) - 128;
        block[2 * i] = block[2 * i + 1] = s << 6;
    }
    return 0;
}

int main() {
    static_assert(opxy::live_input::valid_controls(input_controls), "controls fit");
    opxy::i32 page[8] = {0x7fffffff / 10 * 6, 0x3fffffff, 0x3fffffff, 0x7fffffff / 10 * 3,
                         0x7fffffff / 10 * 5, 0x7fffffff / 10 * 6, 0x60000000, 0x7fffffff / 10 * 4};
    processor.prepare(page);                      // volume 6, vibrato speed 5 depth 6, bright on, sag 4
    if (knob[VOLUME] != 60 || knob[DEPTH] != 60 || knob[BRIGHT] != 1 || knob[SAG] != 40) {
        std::printf("page knobs: %d %d %d %d\n", knob[VOLUME], knob[DEPTH], knob[BRIGHT], knob[SAG]); return 1; }
    opxy::i32 left[64], right[64];
    for (int i = 0; i < 64; ++i) left[i] = right[i] = i * 1000;
    processor.process(left, right);
    for (int i = 0; i < 64; ++i) if (left[i] != i * 1000 || right[i] != i * 1000) { std::printf("master changed\n"); return 1; }

    opxy::live_input::Parameters p = {{1, 1, 0, 0, 0, 0, 0}, 0};   // amp on, input bright
    prepare_input(p);
    reset_input();
    opxy::i32 block[128], copy[128];
    unsigned seed = 1;
    long long energy = 0;
    int most_out = 0;
    for (int b = 0; b < 4000; ++b) {
        tone(block, b, seed);
        process_input(block);
        for (int i = 0; i < 64; ++i) {
            if (block[2 * i] != block[2 * i + 1]) { std::printf("sides differ\n"); return 1; }
            int v = block[2 * i]; if (v < 0) v = -v; if (v > most_out) most_out = v;
            long long e = (long long)(block[2 * i] >> 8) * (block[2 * i] >> 8);
            if (b >= 20) energy += e;                     // plays at once: no warm-up
        }
    }
    if (energy == 0) { std::printf("silent\n"); return 1; }
    if (most_out > (1 << 23)) { std::printf("output above stock scale: %d\n", most_out); return 1; }

    p.choices[0] = 0; prepare_input(p);          // off: one crossfade block, then the input untouched
    for (int b = 0; b < 3; ++b) {
        for (int i = 0; i < 128; ++i) block[i] = copy[i] = (int)((i * 7919) % 2001 - 1000) << 8;
        process_input(block);
        if (b > 0) for (int i = 0; i < 128; ++i) if (block[i] != copy[i]) { std::printf("off changed the input\n"); return 1; }
    }
    p.choices[0] = 1; prepare_input(p);          // on again: plays at once
    reset_input();
    energy = 0;
    for (int b = 0; b < 200; ++b) {
        tone(block, b, seed);
        process_input(block);
        if (b >= 20) for (int i = 0; i < 64; ++i) energy += (long long)(block[2 * i] >> 8) * (block[2 * i] >> 8);
    }
    if (energy == 0) { std::printf("still silent after switching on\n"); return 1; }
    reset_input();                                // after a reset, silence in gives silence out
    for (int b = 0; b < 400; ++b) {
        for (int i = 0; i < 128; ++i) block[i] = 0;
        process_input(block);
    }
    int most = 0;
    for (int i = 0; i < 128; ++i) { int v = block[i]; if (v < 0) v = -v; if (v > most) most = v; }
    if (most > (64 << 7)) { std::printf("silence in, %d out after reset\n", most); return 1; }
    std::printf("ok\n");
    return 0;
}
