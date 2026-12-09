// equiv: the OP-1 pack's dcore.h (C path, as its self-test proves equal to its asm) against the OP-XY wrapper, on a
// mono s16le file, the OP-XY side at stock's input scale (nine bits down). Prints the number of differing samples. Both sides given the same mono input (L = R = x).
#include <cstdio>
#include <vector>
namespace ref {
#include REF_CORE
#undef DX_SKIP
}
#include "../extension/extension.cpp"
int main(int argc, char** argv) {
    FILE* f = std::fopen(argv[1], "rb");
    std::vector<short> in; short s;
    while (std::fread(&s, 2, 1, f) == 1) in.push_back(s);
    using namespace opxy::extensions::deluxe;
    static ref::DState rs;
    int diffs = 0, blocks = (int)in.size() / 64, sets[4][4] = {{40,50,50,30},{30,50,50,0},{80,60,40,50},{100,50,50,30}};
    for (int k = 0; k < 4; ++k) {
        ref::DValues rv = {sets[k][0], sets[k][1], sets[k][2], sets[k][3]};
        opxy::live_input::Parameters p = {{1,(unsigned)sets[k][0]/10,(unsigned)sets[k][3]/10,(unsigned)sets[k][1]/10,(unsigned)sets[k][2]/10,0,0},0};
        prepare_input(p); reset_input();
        int d = 0;
        for (int b = 0; b < blocks; ++b) {
            int r[64]; opxy::i32 st[128];
            for (int i = 0; i < 64; ++i) { int x = in[b * 64 + i] << 16; r[i] = x; st[2*i] = st[2*i+1] = x >> 9; }
            ref::dblock(&rs, r, &rv, b == 0);
            process_input(st);
            for (int i = 0; i < 64; ++i) d += ((((r[i] >> 9) * 13) >> 4)) != st[2*i];   // bright off, output trimmed 13/16
        }
        std::printf("volume %d treble %d bass %d reverb %d: %d of %d samples differ\n", sets[k][0], sets[k][1], sets[k][2], sets[k][3], d, blocks * 64);
        diffs += d;
    }
    return diffs != 0;
}
