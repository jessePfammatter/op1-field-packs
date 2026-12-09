"""thd.py PAIRS.npz MODEL.pt ...: each model's distortion of a 196 Hz tone against the captures', by Volume and level.

A model that distorts much more than its captures on the clean side (the first columns) will sound fuzzy at low
Volume; train longer, or with more tones in the material. The last column sums the misses (lower is closer).
"""
import os, sys
import numpy as np, torch

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from amp import load, vnorm
from make_data import thd

fs = 22050; t = np.arange(fs * 2) / fs
D = np.load(sys.argv[1]); VOLS = [float(v) for v in D['vols']]; REF = D['thd_ref']; LV = [int(l) for l in D['thd_levels']]
cols = lambda r: ' '.join('%5.1f' % v for v in r)
W = 6 * len(VOLS)
print('%-14s' % 'THD %' + '  '.join(('%d dBFS' % l).center(W) for l in LV))
print('%-14s' % 'Volume' + '  '.join(' '.join('%5g' % v for v in VOLS) for _ in LV))
print('%-14s' % 'captures' + '  '.join(cols(REF[i]) for i in range(len(LV))))
for f in sys.argv[2:]:
    m = load(f); rows = []; err = []
    for i, lvl in enumerate(LV):
        row = []
        for j, vol in enumerate(VOLS):
            x = torch.tensor(np.sin(2 * np.pi * 196 * t) * 10 ** (lvl / 20), dtype=torch.float32)[None, :, None]
            with torch.no_grad(): y = m(x, torch.tensor([[[vnorm(vol)]]]))[0].numpy().ravel()[fs:]
            row.append(thd(y, fs)); err.append(abs(np.log(row[-1] / REF[i][j])))
        rows.append(cols(row))
    print('%-14s' % os.path.basename(f)[:-3][:13] + '  '.join(rows) + '   mean log error %.2f' % np.mean(err))
