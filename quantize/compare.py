"""compare.py WAV --bpm B [--grid G] [--strength S] [--start S --end S]: the pack's core (qcore_test) against the Mac
prototype on the same excerpt.

1. Hits: the core's against detect_b.find_hits_b (the float version of the same finder), matched within 1 ms.
2. Moves: quantize.py's moves from the core's hits, grid phase and strength, against the core's.
3. Sound: quantize.py's slicing (float) from the core's hits and moves, against the core's output: the largest
   difference and the difference's level under the signal.
"""
import argparse, json, os, subprocess, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, 'mac'))
import quantize as q
import detect_b as d


def render(x, hits, moved, rate):
    """quantize.py's slicing with the moves given (its quantize() without the move sums)."""
    n = len(x)
    pre = int(q.PRE_MS / 1000 * rate)
    out = np.zeros_like(x)
    cut = [0] + [max(0, pre - int(h), pre - int(m)) for h, m in zip(hits, moved)] + [0]
    src = [0] + [int(h) - pre + c for h, c in zip(hits, cut[1:])] + [n]
    dst = [0] + [int(m) - pre + c for m, c in zip(moved, cut[1:])] + [n]
    up = np.linspace(0.0, 1.0, pre, endpoint=False)[:, None]
    down = 1.0 - up
    last = len(src) - 2
    for i in range(last + 1):
        s0, s1, d0, d1 = src[i], src[i + 1], dst[i], dst[i + 1]
        room = d1 - d0
        if room <= 0 or s1 <= s0 or d0 >= n:
            continue
        length = min(s1 - s0, room, n - d0)
        ext = 0 if i == last else max(0, min(pre, n - (s0 + length), n - (d0 + length)))
        piece = x[s0:s0 + length + ext].copy()
        lead = pre - cut[i]
        if i > 0 and d0 > 0 and len(piece) >= lead:
            piece[:lead] *= up[cut[i]:]
        if ext:
            piece[length:length + ext] *= down[:ext]
        out[d0:d0 + len(piece)] += piece
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('wav')
    ap.add_argument('--bpm', type=float, required=True)
    ap.add_argument('--grid', default='16')
    ap.add_argument('--strength', type=int, default=100)
    ap.add_argument('--start', type=float, default=0.0)
    ap.add_argument('--end', type=float, default=None)
    ap.add_argument('--budget', type=int, default=4)
    ap.add_argument('--out', default='/tmp/qcompare')
    ap.add_argument('--hit-phase', action='store_true', help="the grid at the hits' own place, not the tape's")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    grid_n = {'8': 8, '16': 16, '32': 32, '8t': 12, '16t': 24}[a.grid]
    raw, js = os.path.join(a.out, 'out.raw'), os.path.join(a.out, 'hits.json')
    cmd = [os.path.join(HERE, 'qcore_test'), a.wav, raw, js, '--bpm', str(a.bpm), '--grid', str(grid_n),
           '--strength', str(a.strength), '--start', str(a.start), '--budget', str(a.budget), '--hit-phase', '1' if a.hit_phase else '0']
    if a.end is not None:
        cmd += ['--end', str(a.end)]
    print(subprocess.run(cmd, capture_output=True, text=True, check=True).stdout.strip())
    r = json.load(open(js))
    x, fmt = q.read_wav(a.wav)
    rate = fmt['rate']
    s0 = int(a.start * rate)
    s1 = len(x) if a.end is None else min(len(x), int(a.end * rate))
    x = x[s0:s1]
    mono = x.mean(1)
    # 1. hits (the core's are after the grid's drops: compare with every hit it kept)
    ref = d.find_hits_b(mono, rate)
    core = np.array(r['hits'], dtype=np.int64)
    both, oa, ob, offs = d.compare(ref, core, rate, tol_ms=1.0)
    print('hits: float %d, core %d, both within 1 ms %d (%.1f%%), float only %d, core only %d, exact %d' % (
        len(ref), len(core), both, 100.0 * both / max(1, len(ref)), len(oa), len(ob), int(np.sum(offs == 0))))
    # 2. moves from the core's hits
    step = r['step_q8'] / 256.0
    offset = r['phase_q8'] / 256.0
    target = q.nearest(core.astype(float), step, offset)
    mv = np.round(core + a.strength / 100.0 * (target - core)).astype(np.int64)
    pre = int(q.PRE_MS / 1000 * rate)
    gap = int(q.MIN_GAP_MS / 1000 * rate)
    edge = (mv < 0) | ((mv > core) & (mv > len(x) - gap))
    mv[edge] = core[edge]
    for i in range(1, len(mv)):
        if mv[i] < mv[i - 1] + 2 * pre:
            mv[i] = mv[i - 1] + 2 * pre
    cm = np.array(r['moved'], dtype=np.int64)
    dm = np.abs(mv - cm)
    print('moves: %d of %d the same, most %d frames apart; phase %.1f frames of a %.1f-frame step' % (
        int(np.sum(dm == 0)), len(cm), int(dm.max()) if len(dm) else 0, offset, step))
    print('timing before: off the grid %.1f ms median; after (planned): %.1f ms median' % (
        np.median(np.abs(q.timing(core, step, offset, rate))), np.median(np.abs(q.timing(cm, step, offset, rate)))))
    # 3. sound from the core's hits and moves
    want = render(x, core, cm, rate)
    got = np.fromfile(raw, '<i4').reshape(-1, 2) / 2147483648.0
    diff = got - np.clip(want, -1, 1)
    sig = np.sqrt(np.mean(want ** 2)) + 1e-12
    print('sound: %d frames, largest difference %.2e (%.1f bits of 31), difference %.1f dB under the signal' % (
        len(got), np.abs(diff).max(), 31 + np.log2(np.abs(diff).max() + 1e-12),
        20 * np.log10(np.sqrt(np.mean(diff ** 2)) / sig + 1e-15)))
    if a.strength == 0 or r['moved_hits'] == 0:
        same = np.array_equal(np.fromfile(raw, '<i4').reshape(-1, 2), np.round(x * 2147483648).astype(np.int64))
        print('strength 0 / no moves: output identical to input:', same)


main()
