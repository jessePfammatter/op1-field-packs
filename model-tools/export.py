"""export.py: a trained amp (train.py) and a cab impulse response as dweights.h, every table the deluxe core reads.

    export.py MODEL.pt dweights.h --ir CAB.wav [--ir CAB2.wav ...] [--asm damp.s]

Several --ir files are blended equally (each made equally loud first), as the shipped model blends an SM57 and an R121.
Any rate and length: the cab is resampled to 22,050 Hz and the first 192 taps from its peak are kept, unity at 1 kHz.
--asm also writes damp.s, the Blackfin assembly the OP-1 deluxe pack builds the amp from; the OP-XY port needs only
dweights.h. The knobs' ranges, the spring and the level calibration are the pack's and are written as they are.
"""
import argparse, sys, os, numpy as np, torch
from scipy.signal import remez, resample_poly
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from wavio import read_wav
from make_data import resample
FS2 = 22050

def arr(name, ctype, v, per=16):
    v = [int(a) for a in np.ravel(v)]
    lines = [', '.join(str(a) for a in v[i:i + per]) for i in range(0, len(v), per)]
    return 'static const %s %s[%d] __attribute__((aligned(4))) = {\n    %s };\n' % (ctype, name, len(v), ',\n    '.join(lines))

def q_(v, bits, lo=-32768, hi=32767):
    r = np.round(np.asarray(v, dtype=np.float64) * (1 << bits))
    if r.max() > hi or r.min() < lo: raise SystemExit('out of range at Q%d: %.3f..%.3f' % (bits, np.min(v), np.max(v)))
    return r.astype(np.int64)

def main(pt, out, irs, asm=None):
    sd = torch.load(pt, map_location='cpu'); H = sd['rnn.weight_hh_l0'].shape[1]
    wih, whh = sd['rnn.weight_ih_l0'].numpy(), sd['rnn.weight_hh_l0'].numpy()      # (3H, 2), (3H, H): rows r, z, n
    bih, bhh = sd['rnn.bias_ih_l0'].numpy(), sd['rnn.bias_hh_l0'].numpy()
    wo, bo = sd['out.weight'].numpy()[0], sd['out.bias'].numpy()[0]
    R, Z, N = slice(0, H), slice(H, 2 * H), slice(2 * H, 3 * H)
    print('largest weights: hh %.2f, ih %.2f, out %.2f; biases %.2f' % (np.abs(whh).max(), np.abs(wih).max(), np.abs(wo).max(), np.abs(np.r_[bih, bhh]).max()))
    o = ['// Written by export.py from %s; do not edit by hand.\n#pragma once\n' % os.path.basename(pt), 'enum { DH = %d };\n' % H]
    # The amp's vector, Q14: [h (H), ONE, 0, X, V, ONE, 0] with ONE = 1.0, X the input, V the volume (0..1). Every gate is
    # then one dot product of Q12 weights with it (Q26): biases ride on ONE, the input and volume on X and V.
    # Per unit j, in this order: r_j (all H + 6), z_j (all H + 6), the hidden part of n_j (h and ONE, 0: H + 2), its input
    # part (X, V, ONE, 0: 4); after the H units the output weights (H), against the new h.
    def q12(v):
        r = int(round(float(v) * 4096))
        if not -32768 <= r <= 32767: raise SystemExit('weight out of range at Q12: %.3f' % v)
        return r
    def split(b):                                    # a bias over two ONE slots, each within Q12's range
        t = int(round(float(b) * 4096)); h1 = t // 2
        if not (-32768 <= h1 <= 32767 and -32768 <= t - h1 <= 32767): raise SystemExit('bias out of range: %.3f' % b)
        return h1, t - h1
    stream = []
    for j in range(H):
        for g in (j, H + j):                         # r_j, z_j
            b1, b2 = split(bih[g] + bhh[g])
            stream += [q12(w) for w in whh[g]] + [b1, 0, q12(wih[g, 0]), q12(wih[g, 1]), b2, 0]
        g = 2 * H + j
        stream += [q12(w) for w in whh[g]] + [q12(bhh[g]), 0]
        stream += [q12(wih[g, 0]), q12(wih[g, 1]), q12(bih[g]), 0]
        bound = np.abs(whh[g]).sum() + abs(bhh[g])
        if bound >= 15.9: raise SystemExit('n_%d hidden part may reach %.1f: dcore needs it below 16' % (j, bound))
    stream += [q12(w) for w in wo]
    o.append('enum { DAW_SHORTS = %d };\n' % len(stream))
    o.append(arr('DAW', 'short', stream))
    o.append('enum { DBO = %d };\n' % int(round(bo * 32768)))
    # the activations: sigmoid on [-16, 16] in 1/64 steps, tanh on [-8, 8] in 1/128 steps, 2049 entries each, read
    # between the two nearest from the middle entry
    sig = np.round(32767 / (1 + np.exp(-np.arange(-1024, 1025) / 64.0)))
    tnh = np.round(32767 * np.tanh(np.arange(-1024, 1025) / 128.0))
    o.append(arr('DSIG', 'short', sig)); o.append(arr('DTANH', 'short', tnh))
    if asm: open(asm, 'w').write(damp_asm(H, stream, sig, tnh, int(round(bo * 32768)))); print('wrote', asm)
    # half-band, 19 taps: K = 5 pairs
    K = 5; L = 4 * K - 1
    hb = remez(L, [0, 0.21, 0.29, 0.5], [1, 0], fs=1.0)
    hb = hb / hb.sum(); c = L // 2
    pairs = [hb[c + 1 + 2 * k] for k in range(K)]
    o.append('enum { DHB_LEN = %d, DHB_HALF = %d, DHB_MID = %d };\n' % (L, K, int(round(hb[c] * 32768))))
    o.append(arr('DHB', 'short', q_(pairs, 15)))
    # the cab: your impulse responses blended, at 22,050, 192 taps, unity at 1 kHz
    def ir(n):
        y, f = read_wav(n); y = y.mean(1); return y / np.abs(y).sum(), f['rate']
    got = [ir(n) for n in irs]
    if len({r for _, r in got}) != 1: raise SystemExit('the impulse responses have different rates: use one rate')
    n = max(len(y) for y, _ in got)
    h = np.r_[resample(sum(np.r_[y, np.zeros(n - len(y))] for y, _ in got) / len(got), got[0][1], FS2), np.zeros(192)]
    pk = int(np.argmax(np.abs(h))); h = h[max(0, pk - 2):][:192]
    h = h * np.r_[np.ones(160), np.hanning(64)[32:]]
    w = np.exp(-2j * np.pi * 1000 / FS2 * np.arange(192)); h = h / np.abs((h * w).sum())
    print('cab: sum |h| = %.2f, peak %.2f' % (np.abs(h).sum(), np.abs(h).max()))
    c = q_(h[::-1], 14); o.append('enum { DCAB_TAPS = 192 };\n'); o.append(arr('DCAB', 'short', c)); o.append(arr('DCAB_ODD', 'short', np.r_[0, c, 0]))
    # shelves at 44,100: bass below about 250 Hz, treble above about 1.8 kHz; knob 50 is flat
    k = lambda fc: int(round((1 - np.exp(-2 * np.pi * fc / 44100)) * 32768))
    o.append('enum { DK_BASS = %d, DK_TREBLE = %d };\n' % (k(250), k(1800)))
    knob = np.arange(101)
    bass_db = np.where(knob < 50, (knob - 50) / 50 * 15, (knob - 50) / 50 * 10)      # -15 .. +10 dB
    treb_db = np.where(knob < 50, (knob - 50) / 50 * 12, (knob - 50) / 50 * 9)       # -12 .. +9 dB
    o.append(arr('DSHELF_BASS', 'short', q_(10 ** (bass_db / 20) - 1, 12)))
    o.append(arr('DSHELF_TREBLE', 'short', q_(10 ** (treb_db / 20) - 1, 12)))
    # the spring, at 22,050
    f0, Q = 1265.0, 0.45; w0 = 2 * np.pi * f0 / FS2; al = np.sin(w0) / (2 * Q); a0 = 1 + al
    b0, b1, b2, a1, a2 = al / a0, 0, -al / a0, -2 * np.cos(w0) / a0, (1 - al) / a0
    o.append('enum { DBP_B0 = %d, DBP_B1 = %d, DBP_B2 = %d, DBP_A1 = %d, DBP_A2 = %d };\n' % tuple(int(round(v * 16384)) for v in (b0, b1, b2, a1, a2)))
    o.append('enum { DSPRING_A = %d, DSPRING_B = %d, DAP_G = %d, DLOOP_K = %d, DFB_A = %d, DFB_B = %d, DREVERB_MOST = %d };\n' % (
        int(0.0330 * FS2), int(0.0415 * FS2), int(0.62 * 32768), int(0.70 * 32768), int(0.80 * 32768), int(0.78 * 32768), int(0.8 * 32768 * 128 / 100)))
    # the body, after the cab at 22,050: +4.5 dB (about +2.5 where it lands) on a band of 80 to 300 Hz (two one-poles' difference), and the top above
    # about 4 kHz brought down 2 dB (a third one-pole), for a fuller, rounder sound than the 192-tap cab alone gives
    k22 = lambda fc: int(round((1 - np.exp(-2 * np.pi * fc / FS2)) * 32768))
    o.append('enum { DK_BODY_LO = %d, DK_BODY_HI = %d, DK_TOP = %d, DG_BODY = %d, DG_TOP = %d };\n' % (
        k22(80), k22(300), k22(4000), int(round((10 ** (4.5 / 20) - 1) * 4096)), int(round((1 - 10 ** (-2 / 20)) * 4096))))
    # Volume under 3 (the captures' lowest): the network stays at 3 and its input comes down 4.5 dB a step, as the
    # captures' breakup moves 4.5 dB a step above it, so 1.0 is 9 dB down; from 1.0 to 0 it fades to nothing. Q12.
    vl = [10 ** (-4.5 * (30 - v) / 10 / 20) * (1 if v >= 10 else v / 10) for v in range(31)]
    o.append(arr('DVOL_LOW', 'short', [int(round(g * 4096)) for g in vl]))
    o.append('enum { DIN_GAIN = 12288, DOUT_GAIN = 2560, DDC_R = 32604 };\n')   # input +9.5 dB (the unit's line in through AMP peaks near -22 dBFS), output -4 dB (peaks near -12)
    open(out, 'w').write('\n'.join(o)); print('wrote', out)

def damp_asm(H, stream, sig, tnh, dbo):
    """damp.s: deluxe_damp_block(vec, io), the amp over one block's 32 frames at 22,050, in place, on the Blackfin.
    The same arithmetic as dcore.h's dstep, step for step (the self-test build compares them)."""
    E = H + 6; ROW = E // 2; HN = (H + 2) // 2; TMP = 2 * H
    L = []; a = L.append
    def rows(words, out, back=True):
        a('    A1 = A0 = 0 || R0 = [I0++] || R1 = [I1++];')
        for _ in range(words - 1):
            a('    A1 += R0.H * R1.H, A0 += R0.L * R1.L (IS) || R0 = [I0++] || R1 = [I1++];')
        a('    A1 += R0.H * R1.H, A0 += R0.L * R1.L (IS);')
        a('    %s = (A0 += A1);' % out)
    a('/* Written by export.py; do not edit by hand. The amp of dcore.h (dstep) for the Blackfin: see dcore.h for the')
    a(' * formats. Registers: P5 the vector, P4 the frames, P3 the count, P1 the sigmoid table\'s middle, FP the tanh')
    a(' * table\'s middle, P0 and P2 table places; I0 the weights (M0 their bytes), I1 the vector (M1 its bytes), I2 the')
    a(' * new h on the stack; M3 the frame\'s input. */')
    a('.section .rodata')
    a('.balign 4')
    a('deluxe_daw:')
    for i in range(0, len(stream), 16): a('    .short ' + ', '.join(str(v) for v in stream[i:i + 16]))
    for name, t in (('deluxe_dsig', sig), ('deluxe_dtanh', tnh)):
        a('.balign 4')
        a('%s_first:' % name)
        t = [int(v) for v in t]
        for i in range(0, len(t), 16):
            if i == 1024: a('%s_mid:' % name)
            a('    .short ' + ', '.join(str(v) for v in t[i:i + 16]))
    a('.text')
    a('.balign 4')
    a('.global deluxe_damp_block')
    a('.type deluxe_damp_block, STT_FUNC')
    a('deluxe_damp_block:              /* R0 the vector (H + 6 int16, 4-aligned), R1 32 int frames, Q15, in place */')
    a('    [--SP] = (R7:4, P5:3);')
    a('    [--SP] = FP;')
    a('    SP += -%d;' % (TMP + (TMP & 2)))
    a('    P5 = R0;')
    a('    P4 = R1;')
    a('    P3 = 32 (X);')
    a('    I0.H = deluxe_daw;')
    a('    I0.L = deluxe_daw;')
    a('    R7 = %d (X);' % (2 * len(stream)))
    a('    M0 = R7;')
    a('    R7 = %d (X);' % (2 * E))
    a('    M1 = R7;')
    a('    P1.H = deluxe_dsig_mid;')
    a('    P1.L = deluxe_dsig_mid;')
    a('    FP.H = deluxe_dtanh_mid;')
    a('    FP.L = deluxe_dtanh_mid;')
    a('.Lstep:')
    a('    R0 = [P4];')
    a('    M3 = R0;')
    a('    R0 >>>= 1;')
    a('    W [P5 + %d] = R0;              /* X, Q14 */' % (2 * (H + 2)))
    a('    I1 = P5;')
    a('    I2 = SP;')
    for j in range(H):
        a('    /* unit %d */' % j)
        rows(ROW, 'R2'); a('    I1 -= M1;')
        rows(ROW, 'R3'); a('    I1 -= M1;')
        rows(HN, 'R4')
        rows(2, 'R5'); a('    I1 -= M1;')
        # r and z: sigmoid of a Q26 sum, read from the table at the sum << 1 (saturated): entry s >> 21, fraction bits 6..20
        a('    R2 = R2 << 1 (S);')
        a('    R3 = R3 << 1 (S);')
        a('    R6 = R2 >>> 21;')
        a('    R7 = R3 >>> 21;')
        a('    P0 = R6;')
        a('    P2 = R7;')
        a('    R2 <<= 11;')
        a('    R3 <<= 11;')
        a('    R2 >>= 17;')
        a('    R3 >>= 17;')
        a('    P0 = P1 + (P0 << 1);')
        a('    P2 = P1 + (P2 << 1);')
        a('    R6 = W [P0] (X);')
        a('    R0 = W [P0 + 2] (X);')
        a('    R7 = W [P2] (X);')
        a('    R1 = W [P2 + 2] (X);')
        a('    R0 = R0 - R6;')
        a('    R1 = R1 - R7;')
        a('    R0 = R0.L * R2.L (IS);')
        a('    R1 = R1.L * R3.L (IS);')
        a('    R0 >>>= 15;')
        a('    R1 >>>= 15;')
        a('    R2 = R6 + R0;                  /* r, Q15 */')
        a('    R3 = R7 + R1;                  /* z, Q15 */')
        # n's sum: the input part + r * the hidden part (two 16 x 16 products)
        a('    R0 = R4 >>> 15;')
        a('    R0 = R0.L * R2.L (IS);')
        a('    R4 <<= 17;')
        a('    R4 >>= 17;')
        a('    R4 = R4.L * R2.L (IS);')
        a('    R4 >>>= 15;')
        a('    R0 = R0 + R4;')
        a('    R5 = R5 + R0;')
        # tanh of it, read at the sum << 2 (saturated)
        a('    R5 = R5 << 2 (S);')
        a('    R6 = R5 >>> 21;')
        a('    P0 = R6;')
        a('    R5 <<= 11;')
        a('    R5 >>= 17;')
        a('    P0 = FP + (P0 << 1);')
        a('    R6 = W [P0] (X);')
        a('    R0 = W [P0 + 2] (X);')
        a('    R0 = R0 - R6;')
        a('    R0 = R0.L * R5.L (IS);')
        a('    R0 >>>= 15;')
        a('    R6 = R6 + R0;')
        a('    R6 >>>= 1;                     /* n, Q14 */')
        a('    R0 = W [P5 + %d] (X);          /* the old h */' % (2 * j))
        a('    R0 = R0 - R6;')
        a('    R0 = R0.L * R3.L (IS);')
        a('    R0 >>>= 15;')
        a('    R0 = R0 + R6;')
        a('    W [SP + %d] = R0;              /* the new h */' % (2 * j))
    a('    /* the output: the output weights against the new h, and the dry sound */')
    a('    A1 = A0 = 0 || R0 = [I0++] || R1 = [I2++];')
    for _ in range(H // 2 - 1):
        a('    A1 += R0.H * R1.H, A0 += R0.L * R1.L (IS) || R0 = [I0++] || R1 = [I2++];')
    a('    A1 += R0.H * R1.H, A0 += R0.L * R1.L (IS);')
    a('    R0 = (A0 += A1);')
    a('    R0 >>>= 11;')
    a('    R1 = M3;')
    a('    R0 = R0 + R1;')
    a('    R1 = %d (X);' % dbo)
    a('    R0 = R0 + R1;')
    a('    [P4++] = R0;')
    for k in range(0, H // 2):
        a('    R0 = [SP + %d];' % (4 * k))
        a('    [P5 + %d] = R0;' % (4 * k))
    a('    I0 -= M0;')
    a('    P3 += -1;')
    a('    CC = P3 == 0;')
    a('    if CC jump .Lend;')
    a('    jump.l .Lstep;                 /* the body is beyond a conditional jump\'s reach */')
    a('.Lend:')
    a('    SP += %d;' % (TMP + (TMP & 2)))
    a('    FP = [SP++];')
    a('    (R7:4, P5:3) = [SP++];')
    a('    RTS;')
    a('.size deluxe_damp_block, .-deluxe_damp_block')
    return '\n'.join(L) + '\n'

if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('model'); ap.add_argument('out', help='dweights.h')
    ap.add_argument('--ir', action='append', required=True, help='a cab impulse response (WAV); repeatable')
    ap.add_argument('--asm', help='also write the OP-1 pack\'s damp.s here')
    a = ap.parse_args()
    main(a.model, a.out, a.ir, a.asm)
