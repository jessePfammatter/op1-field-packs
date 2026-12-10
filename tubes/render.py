"""render.py IN.wav OUT.wav VOLUME TREBLE BASS REVERB [--gain G]: the pack's own integer chain (dcore_test) on a
WAV, as the effect hears it: mono 44,100, scaled by G (default 2: the unit's AMP engine lifts its line in about 6 dB)."""
import sys, subprocess, numpy as np, scipy.io.wavfile as w, os
HERE = os.path.dirname(os.path.abspath(__file__))
def render(x, vol, tre, bas, rev):
    q = np.clip(np.round(x * 2147483647), -2**31, 2**31 - 1).astype('<i4')
    pad = (-len(q)) % 64; q = np.r_[q, np.zeros(pad, '<i4')]
    out = subprocess.run([os.path.join(HERE, 'dcore_test'), str(vol), str(tre), str(bas), str(rev)], input=q.tobytes(),
                         capture_output=True, check=True).stdout
    return np.frombuffer(out, '<i4').astype(np.float64)[:len(x)] / 2147483648.0
def read(path):
    r, y = w.read(path); y = y.astype(np.float64)
    if y.ndim > 1: y = y.mean(1)
    if r != 44100: raise SystemExit('needs 44,100')
    return y / 32768.0 if np.abs(y).max() > 2 else y
if __name__ == '__main__':
    a = sys.argv[1:]; g = 2.0
    if '--gain' in a: i = a.index('--gain'); g = float(a[i + 1]); del a[i:i + 2]
    y = render(read(a[0]) * g, *a[2:6]); w.write(a[1], 44100, np.round(np.clip(y, -1, 1) * 32767).astype(np.int16))
