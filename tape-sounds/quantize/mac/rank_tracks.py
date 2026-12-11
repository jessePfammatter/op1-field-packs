"""rank_tracks.py: which exported tape tracks look like drums (first 60 s of each): hits a second, how big the jumps are.

Usage: rank_tracks.py TAPES_FOLDER  (a folder of exported tapes, each a folder of track_*.wav)"""
import glob, os, sys, numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import quantize as q
if len(sys.argv) != 2: sys.exit(__doc__)
base = os.path.expanduser(sys.argv[1])
rows = []
for p in sorted(glob.glob(base + '/*/track_*.wav')):
    if os.path.getsize(p) < 1_000_000: continue
    try:
        x, fmt = q.read_wav(p)
    except Exception as e:
        print('skip', p, e); continue
    rate = fmt['rate']; x = x[:60 * rate]; mono = x.mean(1)
    if np.sqrt(np.mean(mono ** 2)) < 1e-4: continue
    hits, _, _ = q.find_hits(mono, rate)
    bpm = q.tape_bpm(p) or 100
    off = np.abs(q.timing(hits, q.grid_step(bpm, '16', rate), 0, rate))
    rows.append((len(hits) / (len(mono) / rate), os.path.relpath(p, base), bpm, len(hits), float(np.median(off)) if len(off) else 0))
for r in sorted(rows, reverse=True):
    print('%5.2f hits/s  %-28s %5.1f bpm  %4d hits  median off 1/16 grid %.1f ms' % r)
