"""popup_art.py: the quantize pack's popup, drawn from TE's own pictures (the unit's content/display/).

    popup_art.py DISPLAY_DIR KERNTABLE OUT.h            # the art header the pack includes
    popup_art.py DISPLAY_DIR KERNTABLE --check SHOT.raw  # TE's UNDO popup drawn our way against an emulator shot of it

The box is TE's delete popup (delete_popup.svg: the light-grey rounded frame and the black field for words, the wide
one) holding the undo popup's tape icon (undo_popup.svg: red square, light-grey disc, two reels and a line), moved
into the delete popup's icon square, as speedlock's popup is made. The letters are TE's font sheet (op_font_34.svg)
at 0.75: 15 px capitals with 1.5 px strokes, in the palette's light grey #CDD0C2.

Needs cairosvg (with Homebrew's cairo: DYLD_FALLBACK_LIBRARY_PATH=/opt/homebrew/lib) and numpy.
"""
import io, json, math, os, re, sys
import xml.etree.ElementTree as ET
import numpy as np
import cairosvg

NS = '{http://www.w3.org/2000/svg}'
ET.register_namespace('', 'http://www.w3.org/2000/svg')
SCALE = 0.75                 # the font's 20-unit capitals as 15 px letters
ROW_TOPS = [10 + 25 * k for k in range(10)]   # the sheet's rows of glyphs: 20 units tall, 25 apart
# the characters the pack writes, and the element of the sheet for each (its letters are named in small letters)
CHARS = {c: c.lower() for c in 'ABCDEFGHIJKLMNOPQRSTUVWXYZ'}
CHARS.update({str(d): '_x3%d_' % d for d in range(10)})
CHARS.update({',': '_x2C__1_', '%': '_x25_', '-': '_x2D__1_', '/': '_x2F__8_', '?': '_x3F_', ':': ':', '.': '_x2E_', '(': '_x28_', ')': '_x29_'})
STROKE_UNITS = 2.0          # 1.5 px at 0.75 (te-design: TE's font at 0.75, 1.5 px strokes for body text)
SPACE = 5                    # px a space takes (calibrated: speedlock's "LOCK SPEED -12" row is 183 px)


def render(svg_text, w, h):
    """RGBA floats 0..1, premultiplied, h x w (cairo's own surface: no PNG round trip)."""
    from cairosvg.parser import Tree
    from cairosvg.surface import PNGSurface
    surf = PNGSurface(Tree(bytestring=svg_text.encode()), io.BytesIO(), 96, output_width=w, output_height=h)
    c = surf.cairo
    c.flush()
    a = np.frombuffer(c.get_data(), np.uint8).reshape(c.get_height(), c.get_stride() // 4, 4)[:, :c.get_width()]
    return a[..., [2, 1, 0, 3]].astype(np.float64) / 255.0       # cairo's ARGB32, little-endian: B G R A


def svg_doc(inner, w=480, h=224):
    return ('<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %d %d">%s</svg>'
            % (w, h, w, h, inner))


def el_text(e):
    return ET.tostring(e, encoding='unicode').replace(' xmlns="http://www.w3.org/2000/svg"', '')


# ---------------------------------------------------------------- the box

def box_svg(display):
    d = ET.parse(os.path.join(display, 'delete_popup.svg')).getroot()
    u = ET.parse(os.path.join(display, 'undo_popup.svg')).getroot()
    save = [e for e in d.iter() if e.get('id') == 'save'][0]
    paths = [e for e in save if e.tag == NS + 'path'][:2]          # the light-grey frame, the black field
    tape = [e for e in u.iter() if e.get('id') == 'tape'][0]       # undo's icon: its reels are black
    parts = [el_text(p) for p in paths]
    # undo's icon square is x 152.5..212.5, y 80..140; delete's x 113..173, y 80.25..140.25
    parts.append('<g transform="translate(-39.5 0.25)">%s</g>' % el_text(tape))
    return ''.join(parts)


def undo_svg(display):
    u = ET.parse(os.path.join(display, 'undo_popup.svg')).getroot()
    save = [e for e in u.iter() if e.get('id') == 'save'][0]
    return el_text(save)


# ---------------------------------------------------------------- the letters

def glyphs(display):
    root = ET.parse(os.path.join(display, 'op_font_34.svg')).getroot()
    by_id = {e.get('id'): e for e in root.iter() if e.get('id')}
    out = {}
    for ch, gid in CHARS.items():
        e = by_id[gid]
        body = el_text(e)
        # light grey ink everywhere: the sheet's black strokes and fills, and no Illustrator frames
        body = re.sub(r'stroke="#FFFF00"', 'stroke="none"', body)
        body = body.replace('#000000', '#FFFFFF')
        # the firmware strokes body text 1.5 px whatever the sheet says: 2 units at 0.75
        body = re.sub(r'stroke-width="[^"]*"', 'stroke-width="%g"' % STROKE_UNITS, body)
        if 'fill=' not in body.split('>')[0] and e.tag != NS + 'g':
            pass
        # the ink's place on the sheet (rendered at 4x to find it)
        big = render(svg_doc('<g transform="scale(4)">%s</g>' % body, 480 * 4, 260 * 4), 480 * 4, 260 * 4)[..., 3]
        ys, xs = np.nonzero(big > 0.02)
        x0, x1 = xs.min() / 4.0, (xs.max() + 1) / 4.0
        yc = (ys.min() + ys.max()) / 8.0
        top = min(ROW_TOPS, key=lambda t: abs(t + 10 - yc))
        out[ch] = {'body': body, 'x0': x0, 'x1': x1, 'top': top}
    return out


def kerns(path):
    txt = open(path).read()
    pairs = dict(re.findall(r'"(..)"\s*:\s*(-?[\d.]+)', txt))
    return {k: float(v) for k, v in pairs.items()}


def layout(text, g, kern):
    """x of each character's ink left edge from the text's left, in px; and the width."""
    xs, x = [], 0.0
    for i, ch in enumerate(text):
        if ch == ' ':
            xs.append(None); x += SPACE; continue
        k = g[ch]
        w = (k['x1'] - k['x0']) * SCALE
        xs.append(x)
        x += math.ceil(w) + 2                    # the stroke's own half on each side is inside the ink box
        if i + 1 < len(text):
            x += kern.get(ch.lower() + text[i + 1].lower(), 0.0) * SCALE
    return xs, (x - 2) if text else 0


def text_svg(text, g, kern, left, top):
    xs, w = layout(text, g, kern)
    parts = []
    for ch, x in zip(text, xs):
        if x is None: continue
        k = g[ch]
        parts.append('<g transform="translate(%.3f %.3f) scale(%g) translate(%.3f %.3f)">%s</g>'
                     % (left + x, top, SCALE, -k['x0'], -k['top'], k['body']))
    return ''.join(parts), w


def mask_of(text_inner, w, h):
    return render(svg_doc(text_inner, w, h), w, h)[..., 3]


# ---------------------------------------------------------------- the check against a shot of TE's UNDO popup

def shot(path):
    raw = np.fromfile(path, '<u2')
    img = np.zeros((216, 480, 3))
    for x in range(480):
        col = raw[((479 - x) << 8):((479 - x) << 8) + 216]
        img[:, x, 0] = ((col >> 11) & 31) / 31.0
        img[:, x, 1] = ((col >> 5) & 63) / 63.0
        img[:, x, 2] = (col & 31) / 31.0
    return img


def check(display, kt, shot_path):
    g, kern = glyphs(display), kerns(kt)
    s = shot(shot_path)
    lt = np.array([0xCD, 0xD0, 0xC2]) / 255.0
    # TE's text field of the undo popup: rect 225.5, 102, 93.4 x 15; the words centred on it
    best = None
    for dy in range(-4, 5):
        for space_dx in (0,):
            inner, w = text_svg('UNDO', g, kern, 0, 0)
            left = 225.5 + (93.4 - w) / 2.0
            inner, w = text_svg('UNDO', g, kern, left, 102 + dy)
            box = render(svg_doc(undo_svg(display) + inner), 480, 224)
            a = box[..., 3:4]
            img = box[..., :3] + (1 - a) * 0                         # over black: compare only the box's pixels
            sl = (slice(76 + dy, 143 + dy), slice(150, 330))
            ref = s[76:143, 150:330]
            mine = render(svg_doc('<g transform="translate(0 %d)">%s%s</g>' % (dy, undo_svg(display), text_svg('UNDO', g, kern, left, 102)[0])), 480, 224)
            m = mine[76:143, 150:330, :3]
            err = np.abs(m - ref).mean()
            if best is None or err < best[0]:
                best = (err, dy, w, left)
    print('the best vertical offset: %d px (mean difference %.4f); UNDO %.1f px wide from x %.1f' % (best[1], best[0], best[2], best[3]))
    # the words alone: where TE's ink is in the shot against ours
    ref = s[100:120, 225:320].mean(2)
    mine = render(svg_doc('<g transform="translate(0 %d)">%s</g>' % (best[1], text_svg('UNDO', g, kern, best[3], 102)[0])), 480, 224)[100:120, 225:320, 3]
    cols_ref = np.nonzero(ref.max(0) > 0.5)[0]; cols_me = np.nonzero(mine.max(0) > 0.5)[0]
    print('TE ink x %d..%d, ours %d..%d' % (225 + cols_ref.min(), 225 + cols_ref.max(), 225 + cols_me.min(), 225 + cols_me.max()))
    for name, a in (('TE ', ref > 0.5), ('our', mine > 0.5)):
        print(name, ''.join('#' if c else '.' for c in a.max(0)))
    return best


# ---------------------------------------------------------------- the header

SCREEN_DY = 1                # TE's popups land 1 px lower on the screen than in their 220-px pictures (the undo shot)
LIGHT = (0xCD, 0xD0, 0xC2)


def rgb565(r, g, b):
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def build(display, kt, out_path):
    g, kern = glyphs(display), kerns(kt)
    # the box: premultiplied RGBA over nothing; opaque pixels go as RGB565 runs, the soft edge as light-grey cover
    img = render(svg_doc('<g transform="translate(0 %d)">%s</g>' % (SCREEN_DY, box_svg(display))), 480, 224)
    a = img[..., 3]
    ys, xs = np.nonzero(a > 0)
    x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
    runs, worst = [], 0.0
    for y in range(y0, y1):
        row, x = [], x0
        while x < x1:
            al = a[y, x]
            if al >= 1.0 - 1e-9:
                c = img[y, x, :3]
                v = rgb565(*[int(round(t * 255)) for t in c])
                n = 1
                while x + n < x1 and a[y, x + n] >= 1.0 - 1e-9 and rgb565(*[int(round(t * 255)) for t in img[y, x + n, :3]]) == v and n < 255:
                    n += 1
                row.append((n, 255, v)); x += n
            else:
                cov = int(round(al * 255))
                if cov:
                    c = img[y, x, :3] / al
                    worst = max(worst, float(np.abs(c * 255 - np.array(LIGHT)).max()))
                row.append((1, cov, 0)); x += 1
        runs.append(row)
    # the glyphs: each one's cover, its ink's left edge at 0 and the text's top at row 0 (strokes reach above)
    names = sorted(g)
    masks, table = [], []
    for ch in names:
        k = g[ch]
        inner = '<g transform="translate(2 2) scale(%g) translate(%.3f %.3f)">%s</g>' % (SCALE, -k['x0'], -k['top'], k['body'])
        m = mask_of(inner, 40, 24)
        yy, xx = np.nonzero(m > 0)
        gx0, gx1, gy0, gy1 = xx.min(), xx.max() + 1, yy.min(), yy.max() + 1
        cover = np.round(m[gy0:gy1, gx0:gx1] * 255).astype(int)
        w = (k['x1'] - k['x0']) * SCALE
        table.append((ch, len(sum(masks, [])), gx1 - gx0, gy1 - gy0, gx0 - 2, gy0 - 2, int(math.ceil(w) + 2) * 256))
        masks.append([int(v) for v in cover.flatten()])
    # the soft edge (cover under 255) in eight strips: the four corners' squares, then the sides between them
    soft = (a[y0:y1, x0:x1] > 0) & (a[y0:y1, x0:x1] < 1.0 - 1e-9)
    H, W = soft.shape
    sy, sx = np.nonzero(soft)
    K = 0
    for yy, xx in zip(sy, sx):
        dy_, dx_ = min(yy, H - 1 - yy), min(xx, W - 1 - xx)
        if dy_ > 0 and dx_ > 0: K = max(K, min(dy_, dx_) + 1)   # off both edges' lines: a corner's pixel
    rows_top = max([yy for yy, xx in zip(sy, sx) if K <= xx < W - K and yy < H // 2] + [-1]) + 1
    rows_bot = H - min([yy for yy, xx in zip(sy, sx) if K <= xx < W - K and yy >= H // 2] + [H])
    cols_left = max([xx for yy, xx in zip(sy, sx) if K <= yy < H - K and xx < W // 2] + [-1]) + 1
    cols_right = W - min([xx for yy, xx in zip(sy, sx) if K <= yy < H - K and xx >= W // 2] + [W])
    strips = [(0, 0, K, K), (W - K, 0, K, K), (0, H - K, K, K), (W - K, H - K, K, K),
              (K, 0, W - 2 * K, rows_top), (K, H - rows_bot, W - 2 * K, rows_bot),
              (0, K, cols_left, H - 2 * K), (W - cols_right, K, cols_right, H - 2 * K)]
    covered = np.zeros_like(soft)
    soft_cover, soft_rects = [], []
    for (sx0, sy0, sw, sh) in strips:
        if sw <= 0 or sh <= 0: continue
        cov = np.where(soft[sy0:sy0 + sh, sx0:sx0 + sw], np.round(a[y0 + sy0:y0 + sy0 + sh, x0 + sx0:x0 + sx0 + sw] * 255), 0).astype(int)
        covered[sy0:sy0 + sh, sx0:sx0 + sw] |= soft[sy0:sy0 + sh, sx0:sx0 + sw]
        soft_rects.append((sx0, sy0, sw, sh, len(soft_cover)))
        soft_cover += [int(v) for v in cov.flatten()]
    assert covered[soft].all(), 'a soft pixel outside the strips'
    pairs = [(a_, b_, int(round(v * SCALE * 256))) for (ab, v) in kern.items() for a_, b_ in [ab] if
             a_.upper() in g and b_.upper() in g and v]
    used = {r[2] for row in runs for r in row if r[1] == 255}
    key = next(v for v in range(0x0821, 0xFFFF, 0x0821) if v not in used)   # a pixel no opaque run uses
    L = ['// popup_art.h: made by popup_art.py from TE\'s own pictures (delete_popup.svg, undo_popup.svg, op_font_34.svg,',
         '// kerntable.json); do not edit. The box at its place on the screen: rows of runs (length, cover, RGB565; a cover',
         '// under 255 is the light grey over what lies there). The letters: TE\'s font at 0.75 with 1.5 px strokes.',
         'namespace art {',
         'enum { BOX_X = %d, BOX_Y = %d, BOX_W = %d, BOX_H = %d, SPACE = %d, LIGHT = 0x%04x, KEY = 0x%04x,' % (x0, y0, x1 - x0, y1 - y0, SPACE, rgb565(*LIGHT), key),
         '       FIELD_X = %d, ROW1_Y = %d, ROW2_Y = %d, ONE_ROW_Y = %d, FIELD_W = %d };' % (
             round((177.5 + 367.5) / 2), round(89.25 + SCREEN_DY), round(114.35 + SCREEN_DY), round(102.35 + SCREEN_DY), 190),
         'struct Run { unsigned char n, cover; unsigned short rgb; };']
    flat, starts = [], []
    for row in runs:
        starts.append(len(flat)); flat += row
    starts.append(len(flat))
    L.append('static const unsigned short ROW_AT[%d] = {%s};' % (len(starts), ','.join(map(str, starts))))
    L.append('static const Run RUNS[%d] = {' % len(flat))
    for i in range(0, len(flat), 8):
        L.append('    ' + ' '.join('{%d,%d,0x%04x},' % r for r in flat[i:i + 8]))
    L.append('};')
    allm = sum(masks, [])
    L.append('struct Strip { short x, y, w, h; unsigned short at; };   // the soft edge: cover over the box, in light grey')
    L.append('static const Strip STRIPS[%d] = {%s};' % (len(soft_rects), ','.join('{%d,%d,%d,%d,%d}' % r for r in soft_rects)))
    L.append('static const unsigned char STRIP_COVER[%d] = {' % len(soft_cover))
    for i in range(0, len(soft_cover), 32):
        L.append('    ' + ','.join(map(str, soft_cover[i:i + 32])) + ',')
    L.append('};')
    L.append('struct Glyph { char ch; unsigned short at; unsigned char w, h; signed char dx, dy; unsigned short advance_q8; };')
    L.append('static const Glyph GLYPHS[%d] = {' % len(table))
    for t in table:
        L.append("    {'%s', %d, %d, %d, %d, %d, %d}," % (t[0].replace('\\', '\\\\').replace("'", "\\'"), *t[1:]))
    L.append('};')
    L.append('static const unsigned char COVER[%d] = {' % len(allm))
    for i in range(0, len(allm), 32):
        L.append('    ' + ','.join(map(str, allm[i:i + 32])) + ',')
    L.append('};')
    L.append('struct Kern { char a, b; short q8; };')
    L.append('static const Kern KERNS[%d] = {%s};' % (max(1, len(pairs)), ','.join("{'%s','%s',%d}" % (a_.upper(), b_.upper(), v) for a_, b_, v in pairs) or "{0,0,0}"))
    L.append('}  // namespace art')
    open(out_path, 'w').write('\n'.join(L) + '\n')
    print('soft edge: %d strips, %d bytes (corners %d px square)' % (len(soft_rects), len(soft_cover), K))
    print('box x %d..%d, y %d..%d: %d runs; %d glyphs, %d bytes of cover, %d kerning pairs; soft edge off the light grey by %.1f at most'
          % (x0, x1, y0, y1, len(flat), len(table), len(allm), len(pairs), worst))


if __name__ == '__main__':
    display, kt = sys.argv[1], sys.argv[2]
    if sys.argv[3] == '--check':
        check(display, kt, sys.argv[4])
    else:
        build(display, kt, sys.argv[3])
