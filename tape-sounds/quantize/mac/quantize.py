"""quantize.py: audio quantize for OP-1 Field tape tracks (drums), prototype on the Mac.

Finds each hit in a track, works out the tape's grid from its tempo, moves each hit toward its nearest grid line by a
strength (0-100 %), and puts the audio back together slice by slice: each slice runs from just before its hit to just
before the next one, a short fade-in before the hit and a short fade-out where the next slice starts. A slice moved
later leaves a short silence behind the one before it; one moved earlier cuts the one before it short. The output has
the input's length and format, so it lines up with the tape again.

    quantize.py IN.wav OUT.wav --bpm 100 [--grid 16] [--strength 75] [--offset-ms 0] [--start S --end S]
    quantize.py IN.wav --analyse --bpm 100 [--grid 16]       # hits and timing only, nothing written

The grid starts at the tape's frame 0 (the OP-1's bar lines start there) unless --offset-ms moves it. --grid is the
note value: 4 quarter notes, 8 eighths, 16 sixteenths, 32 thirty-seconds; a trailing 't' makes it a triplet (8t, 16t).
Written to port to the OP-1 later: plain loops over slices, no resampling or time-stretching.
"""
import argparse, json, os, struct, sys
import numpy as np
from scipy.ndimage import median_filter

PRE_MS = 4.0        # each slice starts this long before its hit; slices cross over this long
MIN_GAP_MS = 45.0   # two hits closer than this are one hit (a flam counts once)
RISE_DB = 6.0       # a hit: the level after it this much above the level before it


# ---------------------------------------------------------------- WAV in and out (PCM 16/24/32 and float 32)

def read_wav(path):
    with open(path, 'rb') as f:
        data = f.read()
    if data[:4] != b'RIFF' or data[8:12] != b'WAVE':
        raise ValueError('not a WAV file: %s' % path)
    pos, fmt, frames = 12, None, None
    while pos + 8 <= len(data):
        cid, size = data[pos:pos + 4], struct.unpack('<I', data[pos + 4:pos + 8])[0]
        body = data[pos + 8:pos + 8 + size]
        if cid == b'fmt ':
            tag, ch, rate, _, align, bits = struct.unpack('<HHIIHH', body[:16])
            if tag == 0xFFFE and len(body) >= 26:
                tag = struct.unpack('<H', body[24:26])[0]   # WAVE_FORMAT_EXTENSIBLE: the subformat's tag
            fmt = dict(tag=tag, ch=ch, rate=rate, bits=bits)
        elif cid == b'data':
            frames = body
        pos += 8 + size + (size & 1)
    if fmt is None or frames is None:
        raise ValueError('no fmt or data chunk: %s' % path)
    ch, bits, tag = fmt['ch'], fmt['bits'], fmt['tag']
    if tag == 3 and bits == 32:
        x = np.frombuffer(frames, '<f4').astype(np.float64)
    elif tag == 1 and bits == 16:
        x = np.frombuffer(frames, '<i2') / 32768.0
    elif tag == 1 and bits == 24:
        b = np.frombuffer(frames, np.uint8).reshape(-1, 3)
        v = (b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8) | (b[:, 2].astype(np.int32) << 16))
        x = np.where(v >= 1 << 23, v - (1 << 24), v) / float(1 << 23)
    elif tag == 1 and bits == 32:
        x = np.frombuffer(frames, '<i4') / 2147483648.0
    else:
        raise ValueError('WAV format tag %d, %d bits: not handled' % (tag, bits))
    n = len(x) // ch
    return x[:n * ch].reshape(n, ch), fmt


def write_wav(path, x, fmt):
    ch, bits, tag, rate = fmt['ch'], fmt['bits'], fmt['tag'], fmt['rate']
    x = np.clip(x, -1.0, 1.0)
    if tag == 3:
        frames = x.astype('<f4').tobytes()
    elif bits == 16:
        frames = np.round(x * 32767).astype('<i2').tobytes()
    elif bits == 24:
        v = np.round(x * 8388607).astype(np.int32).reshape(-1)
        frames = np.stack([v & 255, (v >> 8) & 255, (v >> 16) & 255], 1).astype(np.uint8).tobytes()
    else:
        frames = np.round(x * 2147483647).astype('<i4').tobytes()
    align = ch * bits // 8
    head = struct.pack('<4sI4s4sIHHIIHH4sI', b'RIFF', 36 + len(frames), b'WAVE', b'fmt ', 16, tag, ch, rate,
                       rate * align, align, bits, b'data', len(frames))
    with open(path, 'wb') as f:
        f.write(head)
        f.write(frames)


# ---------------------------------------------------------------- hits

def onset_envelope(mono, rate, hop):
    """Spectral flux of the log magnitude, upper bands weighted up (the snap of a hit), one value a hop."""
    n_fft = 1024
    win = np.hanning(n_fft)
    pad = np.concatenate([np.zeros(n_fft // 2), mono, np.zeros(n_fft)])
    count = (len(pad) - n_fft) // hop
    idx = np.arange(n_fft)[None, :] + hop * np.arange(count)[:, None]
    spec = np.abs(np.fft.rfft(pad[idx] * win, axis=1))
    logm = np.log1p(1000.0 * spec)
    weight = np.linspace(0.5, 2.0, logm.shape[1])
    flux = np.maximum(logm[1:] - logm[:-1], 0.0) @ weight
    return np.concatenate([[0.0], flux])


def find_hits(mono, rate, sensitivity=1.0):
    """Sample positions of the hits: peaks of the flux over a moving median, then each moved back to where the
    signal's short envelope starts to rise (the attack), not where the flux peaks."""
    hop = 128
    env = onset_envelope(mono, rate, hop)
    base = median_filter(env, size=int(0.4 * rate / hop) | 1)
    spread = median_filter(np.abs(env - base), size=int(2.0 * rate / hop) | 1) + 1e-9
    score = (env - base) / spread
    thresh = 4.0 / sensitivity
    gap = int(MIN_GAP_MS / 1000 * rate / hop)
    peaks = []
    for i in range(1, len(score) - 1):
        if score[i] >= thresh and score[i] >= score[i - 1] and score[i] > score[i + 1]:
            if peaks and i - peaks[-1] < gap:
                if score[i] > score[peaks[-1]]:
                    peaks[-1] = i
                continue
            peaks.append(i)
    # the attack: 1 ms envelope; from the flux peak, back to where it is under 20 % of the local rise
    a = np.abs(mono)
    w = max(1, int(0.001 * rate))
    env1 = np.convolve(a, np.ones(w) / w, mode='same')
    hits = []
    for p in peaks:
        c = p * hop
        lo, hi = max(0, c - int(0.030 * rate)), min(len(mono), c + int(0.015 * rate))
        if hi - lo < 4:
            continue
        seg = env1[lo:hi]
        top = int(np.argmax(seg))
        floor = float(np.min(seg[:top + 1]))
        level = floor + 0.2 * (float(seg[top]) - floor)
        j = top
        while j > 0 and seg[j] > level:
            j -= 1
        hits.append(lo + j)
    # a hit is a jump in level: the 12 ms after it louder than the 12 ms before it by RISE (amplitude, RMS). A change
    # of tone inside a decay (a kick's falling pitch, a snare's rattle) has no such jump and is left out.
    rise = RISE_DB / sensitivity
    w12, g2 = int(0.012 * rate), int(0.002 * rate)
    sq = np.concatenate([[0.0], np.cumsum(mono * mono)])
    def rms(a0, a1):
        a0, a1 = max(0, a0), min(len(mono), a1)
        return np.sqrt(max(sq[a1] - sq[a0], 0.0) / max(1, a1 - a0)) + 1e-9
    kept = []
    for h in sorted(set(hits)):
        jump = 20 * np.log10(rms(h, h + w12) / rms(h - g2 - w12, h - g2))
        if jump < rise:
            continue
        if kept and h - kept[-1] < MIN_GAP_MS / 1000 * rate:
            continue
        kept.append(h)
    return np.array(kept, dtype=np.int64), score, hop


# ---------------------------------------------------------------- the grid

def grid_step(bpm, grid, rate):
    """Samples per grid step (a float). grid 16 = sixteenths; '16t' = sixteenth triplets."""
    g = str(grid)
    triplet = g.endswith('t')
    note = int(g.rstrip('t'))
    beat = 60.0 / bpm * rate                  # a quarter note
    step = beat * 4.0 / note
    return step * 2.0 / 3.0 if triplet else step


def nearest(t, step, offset):
    return offset + np.round((t - offset) / step) * step


# ---------------------------------------------------------------- moving the slices

def quantize(x, hits, step, offset, strength, rate, start=0, end=None):
    """x: frames by channels. Hits between start and end (samples) move by strength toward the grid; the rest stay.
    Answers the new audio (same length) and the hits' new places."""
    n = len(x)
    end = n if end is None else min(end, n)
    pre = int(PRE_MS / 1000 * rate)

    moved = hits.astype(np.float64).copy()
    inside = (hits >= start) & (hits < end)
    target = nearest(hits.astype(np.float64), step, offset)
    moved[inside] = hits[inside] + strength * (target[inside] - hits[inside])
    moved = np.round(moved).astype(np.int64)
    # keep the order (two hits never swap) and at least a fade apart
    for i in range(1, len(moved)):
        if moved[i] < moved[i - 1] + 2 * pre:
            moved[i] = moved[i - 1] + 2 * pre
    out = np.zeros_like(x)
    # The slices: source [s_i, s_i+1) put at d_i (slice 0, the audio before the first hit, stays in place). Each slice
    # but the first fades in over its pre-roll; each but the last runs `pre` samples past where the next one starts,
    # fading out, so the two cross over the next slice's pre-roll. Linear ramps of one length sum to 1: where nothing
    # moved, the output is the input.
    src = [0] + [max(0, int(h) - pre) for h in hits] + [n]
    dst = [0] + [max(0, int(m) - pre) for m in moved] + [n]
    up = np.linspace(0.0, 1.0, pre, endpoint=False)[:, None]
    down = 1.0 - up
    last = len(src) - 2
    for i in range(last + 1):
        s0, s1, d0, d1 = src[i], src[i + 1], dst[i], dst[i + 1]
        room = d1 - d0                            # until the next slice starts
        if room <= 0 or s1 <= s0 or d0 >= n:
            continue
        length = min(s1 - s0, room, n - d0)
        ext = 0 if i == last else max(0, min(pre, n - (s0 + length), n - (d0 + length)))
        piece = x[s0:s0 + length + ext].copy()
        if i > 0 and len(piece) >= pre:
            piece[:pre] *= up
        if ext:
            piece[length:length + ext] *= down[:ext]
        out[d0:d0 + len(piece)] += piece
    return out, moved


# ---------------------------------------------------------------- reports

def timing(hits, step, offset, rate):
    """Each hit's distance from its nearest grid line, in ms (signed: + late)."""
    if len(hits) == 0:
        return np.array([])
    return (hits - nearest(hits.astype(np.float64), step, offset)) / rate * 1000.0


def lock(hits, step):
    """How strictly the hits keep to the grid's spacing, 0 (none) to 1 (every hit at the same place between grid
    lines), and that place (samples after a grid line). Hits played to the tape's tempo give a high lock even when
    loose; hits played to no click, or at another tempo, give a low one."""
    if len(hits) < 8:
        return 0.0, 0.0
    v = np.mean(np.exp(2j * np.pi * (hits % step) / step))
    phase = (np.angle(v) / (2 * np.pi)) * step
    return float(abs(v)), float(phase)


def sequenced_offset(wav_path, grid, rate, bpm):
    """Where the tape's sequenced hits land after a grid line (samples): the phase of the other track in the tape's
    folder that keeps to the 1/16 grid best (lock 0.9 or more), or None. Sequenced drums land a few ms after the line
    (the samples' own lead-in), so that place, not the line itself, is on time on this tape."""
    folder = os.path.dirname(os.path.abspath(wav_path))
    step16 = grid_step(bpm, '16', rate)
    best = None
    for name in sorted(os.listdir(folder)):
        p = os.path.join(folder, name)
        if not name.endswith('.wav') or os.path.samefile(p, wav_path) or os.path.getsize(p) < 1_000_000:
            continue
        try:
            x, fmt = read_wav(p)
        except Exception:
            continue
        hits, _, _ = find_hits(x.mean(axis=1), fmt['rate'])
        r, phase = lock(hits, step16)
        if r >= 0.9 and (best is None or r > best[0]):
            best = (r, phase, name)
    return best


def tape_bpm(wav_path):
    p = os.path.join(os.path.dirname(wav_path), 'tape.json')
    try:
        d = json.load(open(p))
        return d['tempobpmdecimal'] / 10.0
    except Exception:
        return None


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('inp')
    ap.add_argument('out', nargs='?')
    ap.add_argument('--bpm', type=float, help="the tape's tempo (default: its tape.json beside the WAV)")
    ap.add_argument('--grid', default='16')
    ap.add_argument('--strength', type=float, default=100.0, help='0-100 %%')
    ap.add_argument('--offset-ms', default='tape',
                    help="where 'on time' is after a grid line: a number of ms, or 'tape' (default: where the tape's "
                         "sequenced tracks land, 0 if it has none)")
    ap.add_argument('--listen', help='also write a 16-bit PCM copy here (plays anywhere)')
    ap.add_argument('--start', type=float, default=0.0, help='seconds: only hits from here...')
    ap.add_argument('--end', type=float, default=None, help='...to here are moved')
    ap.add_argument('--sensitivity', type=float, default=1.0)
    ap.add_argument('--analyse', action='store_true')
    ap.add_argument('--hits-json', help='write the hits and their moves here')
    a = ap.parse_args()

    x, fmt = read_wav(a.inp)
    rate = fmt['rate']
    bpm = a.bpm or tape_bpm(a.inp)
    if not bpm:
        sys.exit('no --bpm and no tape.json beside the WAV')
    step = grid_step(bpm, a.grid, rate)
    if a.offset_ms == 'tape':
        ref = sequenced_offset(a.inp, a.grid, rate, bpm)
        offset = ref[1] if ref else 0.0
        print("on time: %s" % ('%.1f ms after each grid line, where %s lands (lock %.2f)' % (
            offset / rate * 1000, ref[2], ref[0]) if ref else 'on the grid lines (no sequenced track on this tape)'))
    else:
        offset = float(a.offset_ms) / 1000.0 * rate
    mono = x.mean(axis=1)
    hits, _, _ = find_hits(mono, rate, a.sensitivity)
    r, _ = lock(hits, grid_step(bpm, '16', rate))
    print('lock to the tape tempo (1/16): %.2f%s' % (r, '' if r >= 0.5 else
          '  WARNING: this track does not follow the tape tempo; quantizing it will pull it apart'))
    start = int(a.start * rate)
    end = int(a.end * rate) if a.end is not None else len(x)
    sel = (hits >= start) & (hits < end)
    before = timing(hits[sel], step, offset, rate)
    print('%s: %.1f s, %d ch, %d-bit %s, %.1f bpm, grid 1/%s = %.1f ms' % (
        os.path.basename(a.inp), len(x) / rate, fmt['ch'], fmt['bits'], 'float' if fmt['tag'] == 3 else 'PCM',
        bpm, a.grid, step / rate * 1000))
    print('hits: %d in the range (%d in all)' % (sel.sum(), len(hits)))
    if len(before):
        print('before: off the grid by %.1f ms on average (median %.1f, 90%% within %.1f ms)' % (
            np.mean(np.abs(before)), np.median(np.abs(before)), np.percentile(np.abs(before), 90)))
    if a.analyse or not a.out:
        return
    out, moved = quantize(x, hits, step, offset, a.strength / 100.0, rate, start, end)
    write_wav(a.out, out, fmt)
    if a.listen:
        write_wav(a.listen, out, dict(fmt, tag=1, bits=16))
    # check: find the hits again in what was written
    again, _, _ = find_hits(out.mean(axis=1), rate, a.sensitivity)
    sel2 = (again >= start) & (again < end)
    after = timing(again[sel2], step, offset, rate)
    if len(after):
        print('after (%d%%): hits found again: %d; off the grid by %.1f ms on average (median %.1f, 90%% within %.1f ms)'
              % (a.strength, sel2.sum(), np.mean(np.abs(after)), np.median(np.abs(after)),
                 np.percentile(np.abs(after), 90)))
    if a.hits_json:
        json.dump({'rate': rate, 'bpm': bpm, 'grid': a.grid, 'strength': a.strength,
                   'hits': hits.tolist(), 'moved': moved.tolist()}, open(a.hits_json, 'w'))
    print('wrote', a.out)


if __name__ == '__main__':
    main()
