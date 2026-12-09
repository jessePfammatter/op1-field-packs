"""train.py: train the small Volume-conditioned GRU to imitate the captures in a pairs file, at 22,050 Hz.

    train.py PAIRS.npz HIDDEN MINUTES OUT.pt [--from EARLIER.pt] [--lr 5e-3]

HIDDEN must be even: 10 is what the OP-1 deluxe pack runs (8 is cheaper). The best model so far (by the error on the
last 10 % of the material, held out) is saved to OUT.pt every 300 steps, so stopping early keeps it.
"""
import argparse, os, sys, time
import numpy as np, torch, torch.nn as nn

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from amp import Amp, vnorm, vkey

ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
ap.add_argument('pairs'); ap.add_argument('hidden', type=int); ap.add_argument('minutes', type=float); ap.add_argument('out')
ap.add_argument('--from', dest='start', help='go on from a model trained before')
ap.add_argument('--lr', type=float, default=5e-3)
ap.add_argument('--threads', type=int, default=4)
a = ap.parse_args()
if a.hidden % 2 or not 2 <= a.hidden <= 16:
    sys.exit('HIDDEN must be even, 2 to 16 (the pack\'s arithmetic works in pairs; the OP-1 has room for about 10)')
torch.set_num_threads(a.threads)

D = np.load(a.pairs)
VOLS = [float(v) for v in D['vols']]
x = torch.tensor(D['x'], dtype=torch.float32)
ys = {v: torch.tensor(D[vkey(v)], dtype=torch.float32) for v in VOLS}
N = len(x); cut = int(N * 0.9)                                       # last 10 % held out

def pre(a): return a[:, 1:] - 0.85 * a[:, :-1]                       # pre-emphasis, as the amp-modelling papers use
def esr(p, t): p, t = pre(p), pre(t); return ((p - t) ** 2).sum() / ((t ** 2).sum() + 1e-9)

m = Amp(a.hidden)
if a.start: m.load_state_dict(torch.load(a.start))
opt = torch.optim.Adam(m.parameters(), a.lr)
sched = torch.optim.lr_scheduler.ReduceLROnPlateau(opt, factor=0.5, patience=4)
SEG, WARM, B = 4096, 1024, 40
def batch(lo, hi, n):
    xi, yi, vi = [], [], []
    for _ in range(n):
        v = VOLS[np.random.randint(len(VOLS))]; s = np.random.randint(lo, hi - SEG - WARM)
        xi.append(x[s:s + SEG + WARM]); yi.append(ys[v][s:s + SEG + WARM]); vi.append(vnorm(v))
    return torch.stack(xi)[..., None], torch.stack(yi)[..., None], torch.tensor(vi)[:, None, None]

def validate():
    m.eval(); tot = []
    with torch.no_grad():
        for v in VOLS:
            p, _ = m(x[cut:][None, :, None], torch.tensor([[[vnorm(v)]]]))
            tot.append(esr(p, ys[v][cut:][None, :, None]).item())
    m.train(); return tot

print('%d s of material, Volumes %s, hidden %d, %g minutes' % (N / 22050, ' '.join('%g' % v for v in VOLS), a.hidden, a.minutes), flush=True)
t0 = time.time(); step = 0; best = 9
while time.time() - t0 < a.minutes * 60:
    xb, yb, vb = batch(0, cut, B)
    p, _ = m(xb, vb); loss = esr(p[:, WARM:], yb[:, WARM:])
    opt.zero_grad(); loss.backward(); nn.utils.clip_grad_norm_(m.parameters(), 1.0); opt.step(); step += 1
    if step % 300 == 0:
        val = validate(); mv = float(np.mean(val)); sched.step(mv)
        if mv < best: best = mv; torch.save(m.state_dict(), a.out)
        print('%5.1f min step %d train %.4f val %.4f  per volume %s  lr %.1e' % ((time.time() - t0) / 60, step, loss.item(), mv,
              ' '.join('%.3f' % e for e in val), opt.param_groups[0]['lr']), flush=True)
if best == 9:
    sys.exit('stopped before the first check (300 steps): nothing saved; give it more minutes')
print('best val ESR %.4f, saved to %s' % (best, a.out))
