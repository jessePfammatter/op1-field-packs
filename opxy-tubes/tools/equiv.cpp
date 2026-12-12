// equiv: the OP-1 pack's dcore.h (C path, as its self-test proves equal to its asm) against the OP-XY wrapper, on a
// mono s16le file, the OP-XY side at stock's input scale (nine bits down), input flat, output 13/16.
// Prints the number of differing samples for each setting; exits 1 if any differ. Both sides get the same mono input.
#include <cstdio>
#include <vector>
namespace ref {
#include REF_CORE
#undef DX_SKIP
#undef dsatc
}
#include "../extension/extension.cpp"
int main(int argc, char** argv) {
    FILE* f = std::fopen(argv[1], "rb");
    std::vector<short> in; short s;
    while (std::fread(&s, 2, 1, f) == 1) in.push_back(s);
    using namespace opxy::extensions::tubes;
    static ref::DState rs;
    // volume, treble, bass, reverb, speed, depth, bright, sag
    const int sets[5][8] = {{40,50,50,30,40,0,0,0}, {30,50,50,0,40,0,0,0}, {80,60,40,50,50,60,1,40},
                            {100,50,50,30,90,100,1,100}, {20,30,70,80,10,40,1,20}};
    int diffs = 0, blocks = (int)in.size() / 64;
    for (int k = 0; k < 5; ++k) {
        ref::DValues rv = {sets[k][0], sets[k][1], sets[k][2], sets[k][3], sets[k][4], sets[k][5], sets[k][6], sets[k][7]};
        for (int i = 0; i < KNOBS; ++i) knob[i] = sets[k][i];
        opxy::live_input::Parameters p = {{1, 0, 0, 0, 0, 0, 0}, 0};
        prepare_input(p); reset_input(); was_on = 1;
        int d = 0;
        for (int b = 0; b < blocks; ++b) {
            int r[64]; opxy::i32 st[128];
            for (int i = 0; i < 64; ++i) { int x = in[b * 64 + i] << 16; r[i] = x; st[2*i] = st[2*i+1] = x >> 9; }
            ref::dblock(&rs, r, &rv, b == 0);
            process_input(st);
            for (int i = 0; i < 64; ++i) d += (((r[i] >> 9) * 13) >> 4) != st[2*i];
        }
        std::printf("vol %d tre %d bass %d rev %d speed %d depth %d bright %d sag %d: %d of %d samples differ\n",
                    sets[k][0], sets[k][1], sets[k][2], sets[k][3], sets[k][4], sets[k][5], sets[k][6], sets[k][7], d, blocks * 64);
        diffs += d;
    }
    return diffs != 0;
}
