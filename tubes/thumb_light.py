"""Device art on black -> light-mode picture with transparency: lightness inverted, hue kept (as the install page does
for dark mode, so dark mode shows the device's own look), then white taken out to alpha."""
import sys, numpy as np
from PIL import Image
src, out = sys.argv[1], sys.argv[2]
a = np.asarray(Image.open(src).convert('RGB'), dtype=np.float64) / 255
mx, mn = a.max(2), a.min(2); l = (mx + mn) / 2
# invert lightness, keep hue and HSL saturation: new = c + (1 - 2l)  shifts all channels equally  -> same chroma, hue
inv = np.clip(a + (1 - 2 * l)[..., None], 0, 1)
# white to alpha
alpha = (1 - inv).max(2)
col = np.where(alpha[..., None] > 1e-6, (inv - (1 - alpha[..., None])) / np.maximum(alpha[..., None], 1e-6), 0)
rgba = np.dstack([np.clip(col, 0, 1), alpha])
Image.fromarray(np.round(rgba * 255).astype('uint8'), 'RGBA').save(out, optimize=True)
# previews: on white (light mode) and dark mode (invert lightness keeping hue, on the page's dark)
def comp(rgba, bg): return rgba[..., :3] * rgba[..., 3:] + np.array(bg) * (1 - rgba[..., 3:])
def invl(c): l = (c.max(2) + c.min(2)) / 2; return np.clip(c + (1 - 2 * l)[..., None], 0, 1)
lt = comp(rgba, [1, 1, 1]); dk = invl(comp(rgba, [1, 1, 1]))
pv = np.concatenate([lt, np.ones((lt.shape[0], 10, 3)) * 0.5, dk], 1)
Image.fromarray(np.round(pv * 255).astype('uint8')).save(out.replace('.png', '-preview.png'))
