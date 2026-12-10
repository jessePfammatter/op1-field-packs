// The Mac harness for dcore.h. Raw int32 Q1.31 mono frames on stdin, the same out on stdout.
//   dcore_test VOLUME TREBLE BASS REVERB          the whole chain, 44,100 a second, a block of 64 at a time
//   dcore_test --amp VOLUME                       the amp alone at 22,050: int16 Q15 in and out
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "dcore.h"
static DState st;
int main(int argc, char** argv) {
    if (argc > 1 && !strcmp(argv[1], "--amp")) {
        dprep(&st, atoi(argv[2])); short x;
        while (fread(&x, 2, 1, stdin) == 1) { short y = (short)dsat16(dstep(st.vec, x)); fwrite(&y, 2, 1, stdout); }
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "--cab")) {
        short x;
        while (fread(&x, 2, 1, stdin) == 1) { short y = (short)dsat16(dcab(&st, x)); fwrite(&y, 2, 1, stdout); }
        return 0;
    }
    if (argc != 5) { fprintf(stderr, "usage: dcore_test VOLUME TREBLE BASS REVERB < in > out\n"); return 2; }
    DValues v = { atoi(argv[1]), atoi(argv[2]), atoi(argv[3]), atoi(argv[4]) };
    int io[DFRAMES]; int fresh = 1;
    while (fread(io, 4, DFRAMES, stdin) == DFRAMES) { dblock(&st, io, &v, fresh); fresh = 0; fwrite(io, 4, DFRAMES, stdout); }
    fprintf(stderr, "state %d bytes\n", (int)sizeof(DState));
    return 0;
}
