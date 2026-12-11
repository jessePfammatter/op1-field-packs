// qcore_test.cpp: the quantize pack's core (qcore.h) run on the Mac over a WAV export of a tape track, as the pack
// runs it over the clipboard's partition: the same steps with a small budget, reads and writes of whole sectors.
//
//   c++ -O2 -std=c++17 -o qcore_test qcore_test.cpp
//   qcore_test IN.wav OUT.raw HITS.json --bpm 85 --grid 16 --strength 100 [--start S --end S] [--budget 4]
//
// IN.wav: 44.1 kHz stereo 32-bit PCM (the unit's export). OUT.raw: the quantized excerpt as raw frames (two 32-bit
// words). HITS.json: the hits, their moves, the grid's phase and the counts.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "qcore.h"

struct Part { std::vector<unsigned char> bytes; u32 reads = 0, writes = 0; };

static i32 part_read(void* ctx, u32 off, u32 n, i32* buf) {
    Part* p = (Part*)ctx;
    if (off % 512 || n % 512) { fprintf(stderr, "read not in sectors: %u %u\n", off, n); exit(2); }
    for (u32 i = 0; i < n; ++i) ((unsigned char*)buf)[i] = off + i < p->bytes.size() ? p->bytes[off + i] : 0xA5;
    ++p->reads;
    return 0;
}
static i32 part_write(void* ctx, u32 off, u32 n, i32* buf) {
    Part* p = (Part*)ctx;
    if (off % 512 || n % 512) { fprintf(stderr, "write not in sectors: %u %u\n", off, n); exit(2); }
    if (off + n > p->bytes.size()) p->bytes.resize(off + n, 0);
    memcpy(&p->bytes[off], buf, n);
    ++p->writes;
    return 0;
}

static std::vector<i32> read_wav(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) { perror(path); exit(1); }
    std::vector<unsigned char> d;
    unsigned char b[1 << 16];
    size_t n;
    while ((n = fread(b, 1, sizeof b, f)) > 0) d.insert(d.end(), b, b + n);
    fclose(f);
    size_t pos = 12;
    unsigned ch = 0, bits = 0;
    while (pos + 8 <= d.size()) {
        u32 size = d[pos + 4] | d[pos + 5] << 8 | d[pos + 6] << 16 | (u32)d[pos + 7] << 24;
        if (!memcmp(&d[pos], "fmt ", 4)) { ch = d[pos + 10] | d[pos + 11] << 8; bits = d[pos + 22] | d[pos + 23] << 8; }
        if (!memcmp(&d[pos], "data", 4)) {
            if (ch != 2 || bits != 32) { fprintf(stderr, "%s: %u ch %u bits, not 2 x 32\n", path, ch, bits); exit(1); }
            if (pos + 8 + size > d.size()) size = (u32)(d.size() - pos - 8);
            std::vector<i32> x(size / 4);
            memcpy(x.data(), &d[pos + 8], (size / 8) * 8);
            return x;
        }
        pos += 8 + size + (size & 1);
    }
    fprintf(stderr, "%s: no data\n", path);
    exit(1);
}

int main(int argc, char** argv) {
    if (argc < 4) { fprintf(stderr, "usage: qcore_test IN.wav OUT.raw HITS.json --bpm B [--grid G] [--strength S] [--start S --end S] [--budget N]\n"); return 1; }
    double bpm = 0, start = 0, end = -1;
    u32 grid = 16, strength = 100, budget = 4;
    long tape_start = -1;                       // the lift's start on the tape (default: the excerpt's start)
    int hit_phase = 0;
    for (int i = 4; i + 1 < argc; i += 2) {
        std::string k = argv[i];
        if (k == "--bpm") bpm = atof(argv[i + 1]);
        else if (k == "--grid") grid = (u32)atoi(argv[i + 1]);
        else if (k == "--strength") strength = (u32)atoi(argv[i + 1]);
        else if (k == "--start") start = atof(argv[i + 1]);
        else if (k == "--end") end = atof(argv[i + 1]);
        else if (k == "--budget") budget = (u32)atoi(argv[i + 1]);
        else if (k == "--tape-start") tape_start = atol(argv[i + 1]);
        else if (k == "--hit-phase") hit_phase = atoi(argv[i + 1]);
    }
    std::vector<i32> x = read_wav(argv[1]);
    size_t total = x.size() / 2;
    size_t s0 = (size_t)(start * 44100), s1 = end < 0 ? total : (size_t)(end * 44100);
    if (s1 > total) s1 = total;
    Part part;
    part.bytes.resize((s1 - s0) * 8);
    memcpy(part.bytes.data(), &x[2 * s0], (s1 - s0) * 8);

    static qc::Job j;
    memset(&j, 0, sizeof j);
    j.frames = (u32)(s1 - s0);
    j.step_q8 = qc::step_q8((u32)(bpm * 16 + 0.5), grid);
    j.strength = strength;
    if (!hit_phase) {
        j.phase_given = 1;
        j.phase_q8 = qc::phase_from_start(tape_start >= 0 ? (u32)tape_start : (u32)s0, j.step_q8);
    }
    j.read = part_read;
    j.write = part_write;
    j.ctx = &part;
    std::vector<i16> jump(262144);
    std::vector<i32> hit(16384), moved(16384), ring(2 * qc::RING), refine(2 * qc::REFINE_FRAMES), piece(2 * qc::PIECE_FRAMES);
    j.jump = jump.data(); j.jump_room = (u32)jump.size();
    j.hit = hit.data(); j.moved = moved.data(); j.hit_room = (u32)hit.size();
    j.ring = ring.data(); j.refine = refine.data(); j.piece = piece.data();
    qc::begin(&j);
    u32 steps = 0;
    while (j.phase != qc::DONE && j.phase != qc::FAILED) { qc::step(&j, budget); ++steps; }
    if (j.phase == qc::FAILED) { fprintf(stderr, "failed: %s\n", j.why); return 1; }

    FILE* o = fopen(argv[2], "wb");
    fwrite(part.bytes.data(), 1, (s1 - s0) * 8, o);
    fclose(o);
    FILE* h = fopen(argv[3], "w");
    fprintf(h, "{\"frames\": %u, \"step_q8\": %u, \"phase_q8\": %u, \"strength\": %u, \"moved_hits\": %u, \"dropped\": %u, "
               "\"steps\": %u, \"reads\": %u, \"writes\": %u, \"hits\": [", j.frames, j.step_q8, j.phase_q8, j.strength,
            j.moved_hits, j.dropped, steps, part.reads, part.writes);
    for (u32 i = 0; i < j.count; ++i) fprintf(h, "%s%d", i ? "," : "", j.hit[i]);
    fprintf(h, "], \"moved\": [");
    for (u32 i = 0; i < j.count; ++i) fprintf(h, "%s%d", i ? "," : "", j.moved[i]);
    fprintf(h, "]}\n");
    fclose(h);
    printf("%u frames, %u hits (%u moved, %u left in place), phase %.1f of %.1f frames, %u steps, %u reads, %u writes\n",
           j.frames, j.count, j.moved_hits, j.dropped, j.phase_q8 / 256.0, j.step_q8 / 256.0, steps, part.reads, part.writes);
    return 0;
}
