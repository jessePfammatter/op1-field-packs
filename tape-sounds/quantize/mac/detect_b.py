"""detect_b.py: a hit finder the OP-1 can run (no FFT, no median filter): jumps in level, then the same attack
search and the same >= 6 dB check as quantize.find_hits. Compared here with find_hits on the owner's drum tracks.

    detect_b.py WAV [WAV ...]      # per file: hits of each, matched within 5 ms, and what differs
"""
import sys, os
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import quantize as q

HOP = 64


def find_hits_b(mono, rate, sensitivity=1.0):
    """Candidates: hops where the level of the 12 ms after is at least RISE above the 12 ms before (2 ms gap), the
    best such hop within 45 ms; then the attack search and the RISE check of find_hits at the attack."""
    n = len(mono)
    sq = np.concatenate([[0.0], np.cumsum(mono * mono)])
    w12, g2 = int(0.012 * rate), int(0.002 * rate)
    floor = 1e-7                                       # -70 dBFS RMS: quieter than this is not a hit
    def energy(a0, a1):
        a0 = max(0, a0)
        a1 = max(a0, min(n, a1))                       # a window wholly before the clip is empty (not from its end)
        return max(sq[a1] - sq[a0], 0.0) / max(1, a1 - a0)
    pos = np.arange(0, n, HOP)
    ratio = np.zeros(len(pos))
    for k, p in enumerate(pos):
        after = energy(p, p + w12)
        before = energy(p - g2 - w12, p - g2)
        if after < floor:
            continue
        ratio[k] = 10 * np.log10(after / (before + floor * 1e-3))
    rise = q.RISE_DB / sensitivity
    gap = int(q.MIN_GAP_MS / 1000 * rate / HOP)
    peaks = []
    for k in range(len(ratio)):
        prev = ratio[k - 1] if k > 0 else -np.inf
        nxt = ratio[k + 1] if k + 1 < len(ratio) else -np.inf
        if ratio[k] >= rise and ratio[k] >= prev and ratio[k] > nxt:
            if peaks and k - peaks[-1] < gap:
                if ratio[k] > ratio[peaks[-1]]:
                    peaks[-1] = k
                continue
            peaks.append(k)
    a = np.abs(mono)
    w = max(1, int(0.001 * rate))
    env1 = np.convolve(a, np.ones(w) / w, mode='same')
    hits = []
    for k in peaks:
        c = int(pos[k])                                  # where the jump begins
        lo, hi = max(0, c - int(0.030 * rate)), min(n, c + int(0.015 * rate))
        if hi - lo < 4:
            continue
        seg = env1[lo:hi]
        top = int(np.argmax(seg))
        fl = float(np.min(seg[:top + 1]))
        level = fl + 0.2 * (float(seg[top]) - fl)
        j = top
        while j > 0 and seg[j] > level:
            j -= 1
        hits.append(lo + j)
    def rms(a0, a1):
        return np.sqrt(energy(a0, a1)) + 1e-9
    kept = []
    for h in sorted(set(hits)):
        if 20 * np.log10(rms(h, h + w12) / rms(h - g2 - w12, h - g2)) < rise:
            continue
        if kept and h - kept[-1] < q.MIN_GAP_MS / 1000 * rate:
            continue
        kept.append(h)
    return np.array(kept, dtype=np.int64)


def compare(a, b, rate, tol_ms=5.0):
    tol = tol_ms / 1000 * rate
    i = j = 0
    both, only_a, only_b, offs = 0, [], [], []
    while i < len(a) and j < len(b):
        d = b[j] - a[i]
        if abs(d) <= tol:
            both += 1; offs.append(d); i += 1; j += 1
        elif d < 0:
            only_b.append(b[j]); j += 1
        else:
            only_a.append(a[i]); i += 1
    only_a += list(a[i:]); only_b += list(b[j:])
    return both, only_a, only_b, np.array(offs)


if __name__ == '__main__':
    for p in sys.argv[1:]:
        x, fmt = q.read_wav(p)
        rate = fmt['rate']
        mono = x.mean(1)
        a, _, _ = q.find_hits(mono, rate)
        b = find_hits_b(mono, rate)
        both, oa, ob, offs = compare(a, b, rate)
        print('%s: mac %d, b %d, both %d (%.0f%% of mac), mac only %d, b only %d, offset median %.2f ms, 95%% within %.2f ms'
              % (os.path.relpath(p, os.path.dirname(os.path.dirname(p))), len(a), len(b), both, 100.0 * both / max(1, len(a)),
                 len(oa), len(ob), np.median(offs) / rate * 1000 if len(offs) else 0,
                 np.percentile(np.abs(offs), 95) / rate * 1000 if len(offs) else 0))
