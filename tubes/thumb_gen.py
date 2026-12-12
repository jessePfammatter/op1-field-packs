"""Draw the tubes page's three big tubes (GZ34 + two 6V6GTs) at thumbnail size, from tubes_gen.py's own tube code."""
import sys, math, re
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter

SRC, OUT, SCALE = sys.argv[1], sys.argv[2], float(sys.argv[3])
txt = open(SRC).read()
a = txt.index("# ---------------------------------------------------------------- the tubes")
b = txt.index("# ---------------------------------------------------------------- the circuit")
body = txt[a:b]
body = body.replace("M = 12 ", "M = int(round(12 * SC)) ", 1).replace("gblur2(sil, 3.0, 2.5)", "gblur2(sil, 3.0 * SC, 2.5 * SC)")
assert "int(round(12 * SC))" in body and "3.0 * SC" in body
S = 4; SC = SCALE; CHASSIS_Y = 1000
masks = {}
def canvas(w, h): return Image.new("L", (w * S, h * S), 0)
def down(im): return im.reduce(S)
def emit(name, im, x0=0, y0=0, allow_empty=False): masks[name] = (np.asarray(im, dtype=np.float64) / 255.0, x0, y0)
g = dict(S=S, SC=SC, CHASSIS_Y=CHASSIS_Y, canvas=canvas, down=down, emit=emit, np=np, math=math,
         Image=Image, ImageDraw=ImageDraw, ImageFilter=ImageFilter)
exec(compile(body, "tubes_gen-tubes", "exec"), g)
KIND = g["KIND"]

def rgb(h): return np.array([(h >> 16) & 255, (h >> 8) & 255, h & 255], dtype=np.float64)
C = dict(BLACK=0x000000, LIGHTGREY=0xcdd0c2, GREY=0xa2a4a6, DARKGREY1=0x5b6670, DARKGREY2=0x373d42, DARKUMBER=0x3f3933,
         UMBER=0x5e554b, WHITE_HOT=0xffd2a0, ORANGE=0xff7a1e, BLUE_GLOW=0x5a6eff)
W, H = 600, 480
img = np.zeros((H, W, 3))
def lay(name, x, y, colour, b=1.0):
    m, x0, y0 = masks[name]; m = np.clip(m * b, 0, 1)
    X, Y = x + x0, y + y0; h, w = m.shape
    ys, xs = slice(max(Y, 0), min(Y + h, H)), slice(max(X, 0), min(X + w, W))
    mm = m[ys.start - Y: ys.stop - Y, xs.start - X: xs.stop - X][..., None]
    img[ys, xs] = img[ys, xs] + (rgb(C[colour]) - img[ys, xs]) * mm

# the three on the page: GZ34 at 199, 6V6s at 234 and 266, all standing on the chassis
base_line = 400
place = [(199, "r"), (234, "p"), (266, "p")]
mid = (199 + 266) / 2
heater = {"s": 240, "p": 250, "r": 256}
for x, k in place:
    kg = KIND[k]; cx = int(round(W / 2 + (x - mid) * SC)); top = base_line - kg["H"]
    for nm, col in (("body", "BLACK"), ("plate", "DARKGREY2"), ("wire", "DARKGREY1"), ("light", "GREY"), ("base", "DARKUMBER"),
                    ("rim", "UMBER"), ("glass", "GREY"), ("getter", "GREY"), ("high", "LIGHTGREY")):
        lay(f"tt{k}_{nm}", cx, top, col)
for x, k in place:   # warm: the heaters' steady light, then each tube working
    kg = KIND[k]; cx = int(round(W / 2 + (x - mid) * SC)); top = base_line - kg["H"]
    bb = heater[k] / 256
    lay(f"tg{k}_halo", cx, top, "ORANGE", bb * 90 / 256); lay(f"tg{k}_inner", cx, top, "ORANGE", bb * 70 / 256)
    lay(f"tg{k}_heat", cx, top, "ORANGE", bb * 200 / 256); lay(f"tg{k}_spot", cx, top, "WHITE_HOT", bb * 120 / 256)
    A = float(sys.argv[4]) if len(sys.argv) > 4 else 170
    lay(f"tg{k}_inner", cx, top, "ORANGE", A * 340 / 256 / 256)
    if A > 128: lay(f"tg{k}_spot", cx, top, "WHITE_HOT", (A - 128) * 440 / 256 / 256)
    if k == "p":
        blue = float(sys.argv[5]) if len(sys.argv) > 5 else 160
        lay("tgp_halo", cx, top, "BLUE_GLOW", blue / 4 / 256); lay("tgp_blue", cx, top, "BLUE_GLOW", blue / 256)
# the chassis they stand on
cw = int(round(1.4 * SC))
img[base_line:base_line + cw, 40:W - 40] = rgb(C["DARKGREY1"])
Image.fromarray(np.clip(np.round(img), 0, 255).astype("uint8")).save(OUT, optimize=True)
print(OUT, {k: (KIND[k]["H"], KIND[k]["CW"]) for k in "pr"})
