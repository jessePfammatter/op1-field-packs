"""make_data.py: training pairs for the deluxe amp model, from your own NAM amp captures.

Guitar material (your DI recordings, synthetic Tele phrases, and tones and sweeps) is played through each capture with
NeuralAmpModelerCore's render. Each capture stands for one setting of the pack's Volume knob (3 to 10), and the small
network learns them all, with Volume as its second input.

    make_data.py --amp 3=clean.nam --amp 6=edge.nam --amp 10=cranked.nam [--di guitar.wav ...] --out work/pairs.npz
    make_data.py --amp one.nam [--at 5 --db-per-step 3] [--di guitar.wav ...] --out work/pairs.npz

Several captures: VOLUME=FILE, VOLUME 3 to 10, at least two (five, as 3/4/6/8/10, is what the shipped model used).
One capture: it is put at Volume --at, and the other Volumes are made by driving it harder or softer, --db-per-step a
step; an approximation of a real amp's Volume knob, which also changes its tone.

Writes OUT (x at 22,050 Hz; y<V> the capture's output at Volume V, each made equally loud; the Volumes; and each
capture's distortion of a 196 Hz tone, for thd.py), and keeps the 48 kHz renders beside it.
"""
import argparse, json, os, subprocess, sys
from fractions import Fraction
import numpy as np
from scipy.signal import butter, lfilter, resample_poly

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from wavio import read_wav, write_float_wav

FS2 = 22050                         # the rate the pack's amp runs at
SWEEP_VOLS = (3, 4, 6, 8, 10)       # the Volumes made from a single capture
THD_LEVELS = (-21, -12)             # dBFS of the 196 Hz test tone


def resample(x, src, dst):
    if src == dst:
        return x
    f = Fraction(int(dst), int(src))
    return resample_poly(x, f.numerator, f.denominator)


# ---------------------------------------------------------------- material

def peak(f0, gain_db, qq, fs):
    A = 10 ** (gain_db / 40.0)
    w = 2 * np.pi * f0 / fs
    al = np.sin(w) / (2 * qq)
    b = np.array([1 + al * A, -2 * np.cos(w), 1 - al * A])
    a = np.array([1 + al / A, -2 * np.cos(w), 1 - al / A])
    return b / a[0], a / a[0]


def hp1(x, fc, fs):
    b, a = butter(1, fc / (fs / 2), 'high')
    return lfilter(b, a, x)


def tele_di(fs, seed=3):
    """Plucked strings (Karplus-Strong), through a bridge single coil's response: a short blues phrase, then chords."""
    rng = np.random.default_rng(seed)
    def pluck(freq, dur, vel):
        n = int(dur * fs)
        p = int(round(fs / freq))
        buf = rng.uniform(-1, 1, p) * vel
        buf = lfilter([1.0], [1.0, -0.4], buf)          # a pick, not a thumb: brighter noise
        out = np.zeros(n)
        for i in range(n):
            out[i] = buf[i % p]
            buf[i % p] = 0.4985 * (buf[i % p] + buf[(i + 1) % p])
        return out
    notes = []
    t = 0.0
    a = 110.0
    lick = [(a * 2 ** (s / 12), d) for s, d in ((12, .25), (15, .25), (17, .25), (19, .5), (17, .25), (15, .25),
                                                    (12, .5), (10, .25), (12, .75))]
    for f, d in lick:
        notes.append((t, f, d * 1.6, 0.9))
        t += d * 0.5
    t += 0.6
    chord_shapes = [(0, 7, 12, 16), (5, 12, 17, 21), (7, 14, 19, 23), (0, 7, 12, 16)]
    for ch in chord_shapes:
        for k, s in enumerate(ch):
            notes.append((t + 0.012 * k, a * 2 ** (s / 12), 1.6, 0.6))
        t += 1.0
    n = int((t + 2.5) * fs)
    x = np.zeros(n)
    for start, f, d, vel in notes:
        p = pluck(f, d, vel)
        i = int(start * fs)
        x[i:i + len(p)] += p[:n - i]
    b, aa = peak(4000, 6.0, 2.0, fs)                     # the bridge pickup: a resonance near 4 kHz, the low end thin
    x = lfilter(b, aa, x)
    x = hp1(x, 90, fs)
    return x / np.abs(x).max() * 0.25


def tones(fs):
    """Steady and decaying tones and sweeps at four levels: the clean side of the amp, which guitar alone under-teaches."""
    out = []; rng = np.random.default_rng(7)
    for peak_db in (-30, -20, -12, -6):
        g = 10 ** (peak_db / 20)
        for f0 in (82.4, 110, 146.8, 196, 246.9, 329.6, 440, 659.3):      # plucked: a few harmonics, decaying
            t = np.arange(int(1.2 * fs)) / fs; amps = [1, 0.5, 0.3, 0.15] if rng.random() < 0.7 else [1]
            y = sum(a * np.sin(2 * np.pi * f0 * (k + 1) * t + rng.random() * 6.28) for k, a in enumerate(amps))
            y *= np.exp(-t / 0.6) * np.minimum(1, t / 0.002); out.append(g * y / np.abs(y).max()); out.append(np.zeros(2400))
        for f0 in (110, 196, 330, 523.3):                                  # held sines
            t = np.arange(int(0.6 * fs)) / fs
            out.append(g * np.sin(2 * np.pi * f0 * t) * np.minimum(1, t / 0.01) * np.minimum(1, (t[-1] - t) / 0.01)); out.append(np.zeros(2400))
        if peak_db >= -20:                                                 # a log sweep, 80 Hz to 3 kHz
            t = np.arange(3 * fs) / fs; k = np.log(3000 / 80) / 3
            out.append(g * np.sin(2 * np.pi * 80 * (np.exp(k * t) - 1) / k) * np.minimum(1, t / 0.01) * np.minimum(1, (3 - t) / 0.01)); out.append(np.zeros(2400))
    return out


def material(fs, dis, n_synth):
    takes = []
    for path in dis:
        x, f = read_wav(path)
        takes.append(resample(x.mean(1), f['rate'], fs))
    for seed in range(3, 3 + n_synth):
        takes.append(tele_di(fs, seed=seed))
    out = tones(fs)
    for t in takes:
        t = t / np.abs(t).max()
        for peak_db in (-20, -12, -6):                                  # soft, normal, hard
            out.append(t * 10 ** (peak_db / 20)); out.append(np.zeros(4800))
    return np.concatenate(out)


# ---------------------------------------------------------------- the 196 Hz distortion check

def thd(y, fs, f=196.0):
    """Harmonics 2-10 against the fundamental, in %."""
    Y = np.abs(np.fft.rfft(y * np.hanning(len(y)))); f0 = int(round(f * len(y) / fs))
    h = [Y[k * f0 - 2:k * f0 + 3].max() for k in range(1, 11)]; return 100 * np.sqrt(sum(a * a for a in h[1:])) / h[0]


def thd_signal(fs):
    """Two seconds of 196 Hz at each test level, half a second apart; thd() reads the second second of each."""
    t = np.arange(2 * fs) / fs; parts = []
    for lvl in THD_LEVELS:
        parts += [np.sin(2 * np.pi * 196 * t) * 10 ** (lvl / 20), np.zeros(fs // 2)]
    return np.concatenate(parts)


def thd_read(y, fs):
    return [thd(y[int((2.5 * i + 1) * fs):int((2.5 * i + 2) * fs)], fs) for i in range(len(THD_LEVELS))]


# ---------------------------------------------------------------- main

def main():
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--amp', action='append', required=True, help='VOLUME=FILE.nam, or one FILE.nam')
    ap.add_argument('--di', action='append', default=[], help='a dry guitar recording (WAV), any rate; repeatable')
    ap.add_argument('--synth', type=int, default=4, help='synthetic Tele phrases to add (default 4)')
    ap.add_argument('--at', type=float, default=5, help='one capture: the Volume it stands for (default 5)')
    ap.add_argument('--db-per-step', type=float, default=3.0, help='one capture: drive change per Volume step (default 3)')
    ap.add_argument('--render', default=os.path.join(here, 'render'), help='NAM render (build_render.sh makes ./render)')
    ap.add_argument('--out', required=True, help='the pairs file, e.g. work/pairs.npz')
    a = ap.parse_args()

    if not os.path.exists(a.render):
        sys.exit('no render at %s: run build_render.sh first' % a.render)
    # (volume, capture, input gain)
    if len(a.amp) == 1 and '=' not in a.amp[0]:
        caps = [(v, a.amp[0], 10 ** (a.db_per_step * (v - a.at) / 20)) for v in SWEEP_VOLS]
    else:
        caps = []
        for s in a.amp:
            if '=' not in s:
                sys.exit('with several captures, give each as VOLUME=FILE.nam')
            v, f = s.split('=', 1); v = float(v)
            if not 3 <= v <= 10:
                sys.exit('Volume %g: the pack\'s network covers Volume 3 to 10' % v)
            caps.append((v, f, 1.0))
        if len(caps) < 2 or len({v for v, _, _ in caps}) != len(caps):
            sys.exit('give at least two captures, at different Volumes')
        caps.sort()
    if not a.di and a.synth == 0:
        sys.exit('no guitar material: give --di or keep --synth above 0')
    rates = set()
    for _, f, _ in caps:
        rates.add(int(json.load(open(f)).get('sample_rate') or 48000))
    if len(rates) != 1:
        sys.exit('the captures run at different rates (%s): use captures of one rate' % sorted(rates))
    fs = rates.pop()

    out = os.path.abspath(a.out); work = os.path.splitext(out)[0] + '-renders'; os.makedirs(work, exist_ok=True)
    x48 = material(fs, a.di, a.synth)
    tone = thd_signal(fs)
    res = {'x': resample(x48, fs, FS2)}
    vols, ref = [], []
    for v, f, g in caps:
        name = ('%g' % v).replace('.', '_')
        for tag, sig in (('in', x48), ('thd', tone)):
            i = os.path.join(work, '%s_v%s.wav' % (tag, name)); o = os.path.join(work, '%s_out_v%s.wav' % (tag, name))
            write_float_wav(i, sig * g, fs)
            r = subprocess.run([a.render, f, i, o], capture_output=True, text=True)
            if r.returncode:
                sys.exit('render failed on %s:\n%s%s' % (f, r.stdout, r.stderr))
            y, _ = read_wav(o); y = y.mean(1)
            if tag == 'in':
                y = resample(y, fs, FS2)
                res['y%s' % name] = y / np.sqrt((y ** 2).mean()) * 0.1   # every volume equally loud: the knob is drive, not level
            else:
                ref.append(thd_read(y, fs))
        vols.append(v)
        print('Volume %-4g %s%s: THD at 196 Hz %s' % (v, os.path.basename(f), '' if g == 1 else ' %+.1f dB' % (20 * np.log10(g)),
              ', '.join('%.1f%% at %d dBFS' % (t, l) for t, l in zip(ref[-1], THD_LEVELS))))
    res['vols'] = np.array(vols); res['thd_ref'] = np.array(ref).T; res['thd_levels'] = np.array(THD_LEVELS)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    np.savez(out, **res)
    print('wrote %s: %.0f s of material, %d Volumes' % (a.out, len(res['x']) / FS2, len(vols)))


if __name__ == '__main__':
    main()
