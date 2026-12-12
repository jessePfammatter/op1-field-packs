"""tubes_artwork.py: writes extension/artwork/tubes.svg, the tubes page in the OP-XY's master filter chooser.

    python3 tools/tubes_artwork.py

The OP-1 Field tubes page (my-packs/tubes, tubes_gen.py and tart.h) redrawn as plain vector shapes for the OP-XY: the
same '65 Deluxe Reverb seen from the back, its nine tubes standing on the chassis with their heaters lit, the 12"
speaker on the left, the circuit under the chassis with the four pots in the OP-XY encoders' greys, and the word `tubes` in
neon over the six small tubes. Same places, sizes and colours as the OP-1 page, moved down DY px. The OP-1's soft glows
are stacked solid shapes here (no gradients or transparency), each mixed against black.

Where the OP-1 shows its four knobs, the page carries the OP-XY's own stepped grey header (its encoders' colours,
dark grey to white) with the knob being edited and its value. Nodes 0-1 are the 6V6s' blue glow, which follows Volume (palette 0-7); everything else is still.
The OP-XY's SVG limits: one subpath of at most 64 points per path, no exponents, at most 4 decimals.
"""
import math, pathlib

P = 'tubes'
DY = 4                                    # the OP-1 page is 216 high, this one 222
FONT = 'UniversNextPro-Light'

# The OP-1 page's colours (tart.h)
LIGHTGREY, GREY, DARKGREY1, DARKGREY2 = '#CDD0C2', '#A2A4A6', '#5B6670', '#373D42'
DARKUMBER, UMBER = '#3F3933', '#5E554B'
ORANGE, WHITE_HOT, BLUE_GLOW, GAS = '#FF7A1E', '#FFD2A0', '#5A6EFF', '#FF8380'
# The pots in the OP-XY's encoder colours (dark grey, mid grey, light grey, white; the darkest lifted to show on black)
KNOB_ON = ['#5E5E5E', '#8C8C8C', '#B9B9B9', '#F2F2F2']     # VOL, TREBLE, BASS, REVERB


def rgb(c): return [int(c[i:i + 2], 16) for i in (1, 3, 5)]
def hexc(v): return '#%02X%02X%02X' % tuple(max(0, min(255, int(round(x)))) for x in v)
def mix(c, a, under='#000000'):           # c laid at strength a over `under`
    return hexc([u + (x - u) * a for x, u in zip(rgb(c), rgb(under))])
def add(c, a, under):                     # c's light added at strength a to `under`
    return hexc([u + x * a for x, u in zip(rgb(c), rgb(under))])


def n(v):
    s = ('%.1f' % v).rstrip('0').rstrip('.')
    return '0' if s in ('-0', '') else s


E = []
OFF = [0.0, 0.0]                          # where the picture under the header sits (set below)
def X(v): return n(v + OFF[0])
def Yo(v): return n(v + OFF[1])
def circle(cx, cy, r, fill, stroke=None, w=0):
    s = f' stroke="{stroke}" stroke-width="{n(w)}"' if stroke else ''
    E.append(f'<circle cx="{X(cx)}" cy="{Yo(cy)}" r="{n(r)}" fill="{fill}"{s}/>')
def ring(cx, cy, r, w, c): circle(cx, cy, r, 'none', c, w)
def ellipse(cx, cy, rx, ry, fill):
    E.append(f'<ellipse cx="{X(cx)}" cy="{Yo(cy)}" rx="{n(rx)}" ry="{n(ry)}" fill="{fill}"/>')
def ering(cx, cy, rx, ry, w, c):
    E.append(f'<ellipse cx="{X(cx)}" cy="{Yo(cy)}" rx="{n(rx)}" ry="{n(ry)}" fill="none" stroke="{c}" stroke-width="{n(w)}"/>')
def rect(x0, y0, x1, y1, fill):
    E.append(f'<rect x="{X(x0)}" y="{Yo(y0)}" width="{n(x1 - x0)}" height="{n(y1 - y0)}" fill="{fill}"/>')
def dedupe(pts, gap=0.45):
    out = []
    for p in pts:
        if not out or math.hypot(p[0] - out[-1][0], p[1] - out[-1][1]) >= gap: out.append(p)
    if len(pts) > 1 and out[-1] != pts[-1]:                               # always end where the run ends
        if len(out) > 1 and math.hypot(pts[-1][0] - out[-1][0], pts[-1][1] - out[-1][1]) < gap: out[-1] = pts[-1]
        else: out.append(pts[-1])
    return out
def polygon(pts, fill, stroke=None, w=0):
    pts = dedupe(pts)
    assert len(pts) <= 64, len(pts)
    s = f' stroke="{stroke}" stroke-width="{n(w)}"' if stroke else ''
    E.append(f'<polygon points="{" ".join(X(x) + "," + Yo(y) for x, y in pts)}" fill="{fill}"{s}/>')
def line(pts, w, c, caps=False, gap=0.45):
    """An open run, at most 60 points a piece; round ends drawn as dots if `caps`."""
    pts = dedupe(pts, gap)
    if len(pts) == 2 and w < 1 and not caps and (pts[0][0] == pts[1][0] or pts[0][1] == pts[1][1]):   # a fine stick
        (x0, y0), (x1, y1) = sorted(pts); hw_ = w / 2
        return rect(x0 - hw_, y0 - hw_, x1 + hw_, y1 + hw_, c) if y0 == y1 else rect(x0 - hw_, y0, x0 + hw_, y1, c)
    for i in range(0, max(1, len(pts) - 1), 59):
        part = pts[i:i + 60]
        if len(part) < 2: break
        E.append(f'<polyline points="{" ".join(X(x) + "," + Yo(y) for x, y in part)}" fill="none" stroke="{c}" stroke-width="{n(w)}"/>')
    if caps:
        for x, y in (pts[0], pts[-1]): circle(x, y, w / 2, c)
def text(id_, x, y, fill, size, s):
    E.append(f'<text id="{id_}" transform="matrix(1 0 0 1 {n(x)} {n(y)})" fill="{fill}" font-family="{FONT}" font-size="{size}px">{s}</text>')


# ---------------------------------------------------------------- the ground and the header
E.append('<path id="tubes_ground" d="M -2 -2 L 482 -2 L 482 224 L -2 224 Z" fill="#000000"/>')
# The OP-XY's own header (the SDK's screen.svg): a 20 px bar stepping from black to light grey, as the encoders go
# from dark grey to white; each encoder's title and value on its 120 px, light text on the dark half, dark on the light.
for i, c in enumerate(['#000000', '#323232', '#4B4B4B', '#646464', '#7D7D7D', '#969696', '#AFAFAF', '#CDCDCD']):
    rect(60 * i, 0, 60 * i + 60, 20, c)
for i in range(4):
    ink = '#CBCBCB' if i < 2 else '#000000'
    text(f'{P}_header_title_{i}', 5 + 120 * i, 10, ink, 10, f'p{i + 1}')
    text(f'{P}_header_value_{i}', 65 + 120 * i, 17.44, ink, 20, '0')
# The picture below the header, centred in what is left (20-222 down, 0-480 across): the OP-1 layout spans x 31-473
# and y 48-216 (with DY, 52-220), so it moves 12 px left and 15 up.
OFF[:] = [-12.0, -15.0]

# ---------------------------------------------------------------- the circuit's units onto the page (tubes_gen.py)
SHIFT, JACKS_FROM = -10, 460
def M2(p): return (p[0] + (SHIFT if p[0] < JACKS_FROM else 0), p[1] + DY)
TUBES0 = [(438, "s"), (410, "s"), (382, "s"), (354, "s"), (326, "s"), (298, "s"), (266, "p"), (234, "p"), (199, "r")]
TX = {i: x for i, (x, _) in enumerate(TUBES0)}
TOPB = 170
A, B, C, D = 176, 188, 200, 211
WW, PWD = 1.5, 1.3

# ---------------------------------------------------------------- the speaker (a 12" from the front)
SX, SY, SR = 85, 102 + DY, 54
f_ = SR / 36.0
circle(SX, SY, 6.4 * f_, DARKGREY2)                                       # the dust cap's fill
for a in (45, 135, 225, 315):                                             # the basket's ribs seen through the cone
    c, s = math.cos(math.radians(a)), math.sin(math.radians(a)); nn = (-s, c)
    hw = lambda r: 0.9 + 0.9 * (r - 14) / 25
    for (r0, r1) in ((25.0, 38.8), (14.6, 19.4)):
        side = lambda r, sg: (SX + r * c + sg * nn[0] * hw(r), SY + r * s + sg * nn[1] * hw(r))
        polygon([side(r0, 1), side(r1, 1), side(r1, -1), side(r0, -1)], mix(DARKGREY2, 0.55), DARKGREY2, 0.4)
ring(SX, SY, 14.2, 0.45, DARKGREY2)                                       # the magnet's edge
line([(SX + 16.5 * math.cos(math.radians(a)), SY + 16.5 * math.sin(math.radians(a))) for a in range(205, 247, 3)],
     2.6, mix(DARKGREY2, 0.5))                                            # the sheen on the inner band
w = 1.3 * f_ ** 0.5
ring(SX, SY, SR - w / 2, w, GREY)                                         # the frame
for a in (45, 135, 225, 315):                                             # its bolt holes
    ring(SX + 32 * f_ * math.cos(math.radians(a)), SY + 32 * f_ * math.sin(math.radians(a)), 1.3 * f_, 0.8, GREY)
for r, wd in ((28, 1.1), (15, 1.0), (7, 1.1)):                            # the cone's two rings and the dust cap
    ring(SX, SY, r * f_ - wd / 2, wd, GREY)
line([(SX + 6.3 * math.cos(math.radians(a)), SY + 6.3 * math.sin(math.radians(a))) for a in range(200, 247, 4)],
     0.8, LIGHTGREY)                                                      # the light on the dust cap
T1, T2 = (SX + 5, SY + SR + 4), (SX - 5, SY + SR + 4)                     # its terminals, under the frame
for (tx_, ty_) in (T1, T2):
    line([(tx_, SY + math.sqrt(SR ** 2 - (tx_ - SX) ** 2) - 0.6), (tx_, ty_)], 1.0, GREY)
    circle(tx_, ty_, 1.9, GREY)

# ---------------------------------------------------------------- the circuit under the chassis
wires, parts, dots, heads = [], [], [], []
pots = [[] for _ in range(4)]
def wire(*pts): wires.append([M2(p) for p in pts])
def part(pts, w=PWD, to=None): (parts if to is None else to).append(([M2(p) for p in pts], w))
def hzig(x0, x1, y, amp, k): return [(x0, y)] + [(x0 + (x1 - x0) * (i + 0.5) / k, y + (amp if i % 2 == 0 else -amp)) for i in range(k)] + [(x1, y)]
def vzig(x, y0, y1, amp, k): return [(x, y0)] + [(x + (amp if i % 2 == 0 else -amp), y0 + (y1 - y0) * (i + 0.5) / k) for i in range(k)] + [(x, y1)]
def arrow(k, p0, p1, w=1.0, head=2.0):
    dx, dy = p1[0] - p0[0], p1[1] - p0[1]; L = math.hypot(dx, dy); ux, uy = dx / L, dy / L
    part([p0, (p1[0] - ux * head * 0.8, p1[1] - uy * head * 0.8)], w, None if k is None else pots[k])
    bx, by = p1[0] - ux * head, p1[1] - uy * head
    heads.append(([M2(p1), M2((bx - uy * head * 0.55, by + ux * head * 0.55)), M2((bx + uy * head * 0.55, by - ux * head * 0.55))], k))
def ground(x, y):
    part([(x, y - 1.0), (x, y)])
    for i, hh in enumerate((2.2, 1.2, 0.3)): part([(x - hh, y + i * 1.5), (x + hh, y + i * 1.5)], 0.8)
def cap(x, y, hh=4.0):
    for xx in (x - 1.5, x + 1.5): part([(xx, y - hh), (xx, y + hh)], 1.1)

JV, JN, JR = (468, B), (468, D), 4.5
wire((TX[0], TOPB), (TX[0], D)); dots.append((TX[0], D))                 # the normal channel
wire((JN[0] - JR, D), (TX[5], D))
wire((JV[0] - JR, B), (452, B)); part(hzig(452, 446, B, 2.0, 4))         # the vibrato channel, in
wire((446, B), (392, B))
wire((TX[1], TOPB), (TX[1], B)); dots.append((TX[1], B))
for i, x in ((1, 402), (2, 396)):                                         # treble and bass to ground
    part(vzig(x, 189, 198, 1.7, 6), PWD, pots[i]); dots.append((x, B)); wire((x, B), (x, 189)); ground(x, 199)
arrow(1, (406.5, 193.5), (403.6, 193.5)); arrow(2, (391.5, 193.5), (394.4, 193.5))
part(hzig(392, 386, B, 2.0, 4), PWD, pots[0]); arrow(0, (389, 181.5), (389, 185.6))   # the volume, in series
wire((386, B), (341.5, B))
wire((TX[2], TOPB), (TX[2], C), (378, C)); dots.append((TX[2], B))       # V3 drives the tank
part([(360, 195), (378, 195), (378, 205), (360, 205), (360, 195)], 1.2)
spring = [(362 + 14 * t + 1.2 * math.sin(2 * math.pi * 6 * t), C - 2.5 * math.cos(2 * math.pi * 6 * t)) for t in [i / 41 for i in range(42)]]
part([(360.6, C), (362, C - 2.5)], 0.9); part(spring, 0.8); part([(376, C - 2.5), (377.4, C)], 0.9)
wire((360, C), (357, C))
part(vzig(357, 200, 190, 1.7, 6), PWD, pots[3]); arrow(3, (351.2, 195), (354.6, 195))   # the reverb pot
wire((357, 190), (357, B)); dots.append((357, B))
wire((TX[3], TOPB), (TX[3], B)); dots.append((TX[3], B))
cap(340, B)
wire((338.5, B), (283.5, B))
wire((TX[4], TOPB), (TX[4], B - 8))                                       # the vibrato's LDR
part(vzig(TX[4], 181.2, 184.8, 0.9, 3), 0.6)
wire((TX[4], 186), (TX[4], B)); dots.append((TX[4], B))
arrow(None, (316.0, 179.6), (322.2, 180.9), 0.85, 1.7); arrow(None, (316.0, 182.6), (322.4, 183.7), 0.85, 1.7)
wire((TX[5], TOPB), (TX[5], D)); dots += [(TX[5], B), (TX[5], C), (TX[5], D)]   # the phase inverter
wire((TX[5], C), (283.5, C)); cap(282, B); cap(282, C)
wire((280.5, B), (172, B)); wire((280.5, C), (172, C))
wire((TX[6], TOPB), (TX[6], B)); dots.append((TX[6], B))                 # the two 6V6s
wire((TX[7], TOPB), (TX[7], C)); dots.append((TX[7], C))
wire((TX[8], TOPB), (TX[8], A)); dots.append((TX[8], A))                 # B+ from the rectifier
wire((444, A), (180, A), (180, 194), (172, 194))
for i, (x, kd) in enumerate(TUBES0[:8]):
    bx = x + (5 if kd == "s" else 7); wire((bx, TOPB), (bx, A)); dots.append((bx, A))
prim = []                                                                 # the output transformer
for j in range(4):
    yc = B + 1.5 + 3 * j
    prim += [(172 - 1.6 * math.sin(math.pi * t / 7), yc - 1.5 * math.cos(math.pi * t / 7)) for t in range(8)]
part(prim)
for x in (166, 168): part([(x, 184), (x, 204)], 1.0)
sec = []
for j in range(4):
    yc = 186 + 2 + 4 * j
    sec += [(162 + 2.0 * math.sin(math.pi * t / 7), yc - 2.0 * math.cos(math.pi * t / 7)) for t in range(8)]
part(sec)

line([(150, TOPB + DY), (476, TOPB + DY)], 1.6, DARKGREY2)               # the chassis's top
for pts in wires: line(pts, WW, DARKGREY1)
s1, s2 = M2((162, 186)), M2((162, 202))                                   # the two runs up to the speaker
line([s1, (s1[0] - 2.4, s1[1]), (T1[0], s1[1]), T1], WW, DARKGREY1)
line([s2, (s2[0] - 2.4, s2[1]), (T2[0], s2[1]), T2], WW, DARKGREY1)
for pts, w_ in parts: line(pts, w_, GREY)
for k in range(4):
    for pts, w_ in pots[k]: line(pts, w_, KNOB_ON[k])
for pts, k in heads: polygon(pts, GREY if k is None else KNOB_ON[k])
lx, ly = M2((TX[4], 183)); ring(lx, ly, 3.0, 1.0, GREY)
cx_, cy_ = M2((313.0, 181.0)); lx, ly = round(cx_), round(cy_)            # the tremolo's neon lamp, lit
circle(lx, ly, 4.2, mix(ORANGE, 0.14))
ring(lx, ly, 1.9, 1.0, GREY)
for dx in (-0.9, 0.9): line([(lx + dx, ly - 1.3), (lx + dx, ly + 1.3)], 0.6, GREY)
circle(lx + 1.6, ly - 1.4, 0.45, WHITE_HOT)
for p in dots:
    x, y = M2(p); circle(x, y, 1.8, GREY)
for p in (JV, JN):                                                        # the jacks
    x, y = M2(p); ring(x, y, (JR + 1.8) / 2, JR - 1.8, LIGHTGREY)

# ---------------------------------------------------------------- the tubes
KIND = {
    "s": dict(gw=18, h=44, dome_top=2.0, dome=6.0, gb=40.0, base=None, heat=240, pw=1.0),
    "p": dict(gw=25, h=70, dome_top=2.0, dome=8.5, gb=57.0, base=(55.0, 66.0, 12.0), heat=250, pw=1.3),
    "r": dict(gw=29, h=82, dome_top=2.0, dome=9.5, gb=69.0, base=(67.0, 78.0, 13.5), heat=256, pw=1.4),
}
CHASSIS = TOPB + DY

DOME = 10
def outline(g, cx, top, grow, bottom, closed):
    """The glass's edge, `bottom` in the kind's units: up the left side, over the dome (half an ellipse), down the
    right; closed with rounded corners for a tube without a base."""
    R = g["gw"] / 2 + grow; yd = top + g["dome_top"] + g["dome"]; ry = g["dome"] + grow; yb = top + bottom
    dome = [(cx + R * math.cos(math.pi + math.pi * i / DOME), yd + ry * math.sin(math.pi + math.pi * i / DOME)) for i in range(DOME + 1)]
    if closed and g["base"] is None:
        return [(cx - R, yb - 2)] + dome + [(cx + R, yb - 2), (cx + R - 0.6, yb - 0.6), (cx + R - 2, yb),
                                            (cx - R + 2, yb), (cx - R + 0.6, yb - 0.6)]
    return [(cx - R, yb)] + dome + [(cx + R, yb)]

def pin_xs(r, k, skip=None, phase=0.0):
    return [r * math.sin(math.radians(phase + 360.0 * i / k)) for i in range(k) if i != skip]

glow_nodes = []
for x0, kd in TUBES0:
    g = KIND[kd]; cx = x0 + SHIFT; top = CHASSIS - g["h"]; R = g["gw"] / 2
    heat = g["heat"] / 256
    glass_bot = g["base"][0] if g["base"] else g["gb"]
    def Y(v): return top + v
    # The heaters' light spilling round the glass (none below it): three steps outward.
    for grow, a in ((2.2, 0.09), (1.0, 0.2)):
        polygon(outline(g, cx, top, grow, glass_bot - 1.5, False), mix(ORANGE, a * heat))
    polygon(outline(g, cx, top, 0, glass_bot, True), '#000000')           # the tube's body
    if kd == "p":                                                         # the 6V6's blue glow: a node (Volume)
        glow_nodes.append((cx, Y(13.0), Y(52.0), R - 1.6))
        E.append(None)                                                    # its place in the order, filled in below
    # The light within, along the heater, and the heater's glows at the ends of the cathode.
    if kd == "s":
        for sx in (-4.2, 4.2):
            rect(cx + sx - 2.2, Y(13), cx + sx + 2.2, Y(33), mix(ORANGE, 0.16 * heat))
            for (yy, hh) in ((11.4, 4.6), (34.4, 4.0)):
                for sc_, a in ((1.0, 0.3), (0.45, 0.72)):
                    ellipse(cx + sx, Y(yy), 3.6 * sc_, hh * 0.55 * sc_, mix(ORANGE, a * heat))
    elif kd == "p":
        rect(cx - 3.0, Y(17), cx + 3.0, Y(47), mix(ORANGE, 0.2 * heat))
        for (yy, ww, hh, pk) in ((15.2, 17.6, 8.8, 1.0), (49.4, 11.0, 4.4, 0.55)):
            for sc_, a in ((1.0, 0.28), (0.45, 0.7)):
                ellipse(cx, Y(yy), ww / 2 * sc_, hh / 2 * sc_, mix(ORANGE, a * pk * heat))
    else:
        rect(cx - 3.4, Y(19), cx + 3.4, Y(60), mix(ORANGE, 0.14 * heat))
        rect(cx - 0.8, Y(22), cx + 0.8, Y(58), mix(ORANGE, 0.5 * heat))
        for (yy, ww, hh, pk) in ((19.5, 22.0, 12.1, 1.0), (61.2, 8.8, 3.9, 0.45)):
            for sc_, a in ((1.0, 0.3), (0.45, 0.75)):
                ellipse(cx, Y(yy), ww / 2 * sc_, hh / 2 * sc_, mix(ORANGE, a * pk * heat))
    # The electrodes, in front of the light: plates, their frames and folds, the micas, rods, leads and pins.
    def plate(a0, y0_, a1, y1_, fill=DARKGREY2, frame=0.55):
        E.append(f'<rect x="{X(a0)}" y="{Yo(Y(y0_))}" width="{n(a1 - a0)}" height="{n(y1_ - y0_)}" fill="{fill}" '
                 f'stroke="{DARKGREY1}" stroke-width="{n(frame)}"/>')
    def wire_(pts, w_=0.45, c=DARKGREY1): line([(x, Y(y)) for x, y in pts], w_, c)
    def mica(y, half): rect(cx - half, Y(y), cx + half, Y(y + 1.0), GREY)
    if kd == "s":
        for sgn in (-1, 1):
            a0, a1 = (cx - 7.2, cx - 1.2) if sgn < 0 else (cx + 1.2, cx + 7.2)
            plate(a0, 14.6, a1, 31.4)
            wire_([((a0 + a1) / 2, 15.2), ((a0 + a1) / 2, 30.8)], 0.4, mix(DARKGREY1, 0.6))
            tc = cx + sgn * 4.2
            for dx in (-1.3, 1.3):
                wire_([(tc + dx, 10.9), (tc + dx, 12.6)]); wire_([(tc + dx, 33.4), (tc + dx, 35.0)])
            for (yy, ww, hh) in ((11.6, 2.8, 2.2), (34.1, 2.4, 1.8)):    # the heaters' white-hot ends
                ellipse(tc, Y(yy), ww / 2, hh / 2, mix(WHITE_HOT, 0.45 * heat))
        mica(12.6, 7.7); mica(32.4, 7.7)
        ering(cx, Y(10.0), 3.0, 0.8, 0.45, DARKGREY1); wire_([(cx + 3.0, 10.0), (cx + 3.0, 12.6)], 0.4)
        comb = []
        for x in sorted(set(round(v, 2) for v in pin_xs(5.25, 10, skip=5))):   # front and back pins overlap
            comb += [(cx + x - 0.36, Y(39.4)), (cx + x - 0.36, Y(44.0)), (cx + x + 0.36, Y(44.0)), (cx + x + 0.36, Y(39.4))]
        polygon(comb, GREY)                                               # the nine pins, one shape
        getter = (5.6, 4.8)
    elif kd == "p":
        for a0, a1 in ((cx - 10.4, cx - 6.5), (cx + 6.5, cx + 10.4)): plate(a0, 21.5, a1, 43.0, mix(DARKGREY2, 0.8), 0.45)
        plate(cx - 6.5, 19.5, cx + 6.5, 45.0, DARKGREY2, 0.6)
        for x in (cx - 3.0, cx + 3.0): wire_([(x, 20.4), (x, 44.1)], 0.4, mix(DARKGREY1, 0.5))
        for (yy, ww, hh) in ((15.0, 6.0, 2.6), (49.2, 3.0, 1.4)):
            ellipse(cx, Y(yy), ww / 2, hh / 2, mix(WHITE_HOT, 0.45 * heat))
        mica(16.0, 11.3); mica(47.5, 11.3)
        for x in (cx - 1.4, cx + 1.4, cx - 5.0, cx + 5.0): wire_([(x, 13.4), (x, 16.0)])
        ering(cx, Y(11.4), 4.0, 1.0, 0.5, DARKGREY1); wire_([(cx - 4.0, 11.4), (cx - 4.0, 16.0)], 0.4)
        pins = pin_xs(7.6, 8, phase=22.5)
        for x in pins + [0.0]: wire_([(cx + x, 48.6), (cx + x, 55.5)], 0.4, mix(DARKGREY1, 0.75))
        for x in pins: rect(cx + x - 0.45, Y(66.0), cx + x + 0.45, Y(70.0), GREY)
        rect(cx - 1.1, Y(66.0), cx + 1.1, Y(69.6), GREY)
        getter = (6.4, 6.4)
    else:
        for sgn in (-1, 1):
            a0, a1 = (cx - 12.6, cx - 2.2) if sgn < 0 else (cx + 2.2, cx + 12.6)
            plate(a0, 22.0, a1, 57.5, DARKGREY2, 0.6)
            xm = (a0 + a1) / 2
            wire_([(xm, 22.7), (xm, 56.8)], 0.4, mix(DARKGREY1, 0.6))
            for y in (24.5, 55.0): wire_([(a0 + 0.8, y), (a1 - 0.8, y)], 0.35, mix(DARKGREY1, 0.45))
            for dx in (-0.9, 0.9): wire_([(cx + sgn * 7.4 + dx, 16.0), (cx + sgn * 7.4 + dx, 18.5)])
        ellipse(cx, Y(19.8), 3.5, 1.5, mix(WHITE_HOT, 0.45 * heat))
        mica(18.5, 13.3); mica(60.0, 13.3)
        for x in (cx - 1.0, cx + 1.0): wire_([(x, 15.5), (x, 18.5)])
        ering(cx, Y(13.0), 4.5, 1.1, 0.5, DARKGREY1); wire_([(cx + 4.5, 13.0), (cx + 4.5, 18.5)], 0.4)
        pins = pin_xs(8.2, 8, phase=22.5)
        for x in pins + [0.0]: wire_([(cx + x, 61.1), (cx + x, 67.5)], 0.4, mix(DARKGREY1, 0.75))
        for x in pins: rect(cx + x - 0.5, Y(78.0), cx + x + 0.5, Y(82.0), GREY)
        rect(cx - 1.2, Y(78.0), cx + 1.2, Y(81.6), GREY)
        getter = (7.0, 7.2)
    if g["base"]:                                                         # the bakelite base and its rim
        bt, bb, bh = g["base"]
        polygon([(cx - bh, Y(bt)), (cx + bh, Y(bt)), (cx + bh, Y(bb - 1.4)), (cx + bh - 1.0, Y(bb)),
                 (cx - bh + 1.0, Y(bb)), (cx - bh, Y(bb - 1.4))], DARKUMBER)
        rect(cx - bh + 0.3, Y(bt), cx + bh - 0.3, Y(bt + 0.85), UMBER)
    # The getter's silver in the dome: where the getter's ellipse lies inside the glass.
    gy, gh = getter; Ri = R - 1.0; yd = g["dome_top"] + g["dome"]; ryi = g["dome"] - 1.0
    topl, botl = [], []
    for i in range(13):
        x = -Ri * 0.97 + 2 * Ri * 0.97 * i / 12
        t_ = yd - ryi * math.sqrt(max(0.0, 1 - (x / Ri) ** 2))
        b_ = gy + gh * math.sqrt(max(0.0, 1 - (x / R) ** 2))
        if b_ > t_ + 0.3: topl.append((cx + x, Y(t_))); botl.append((cx + x, Y(b_)))
    if len(topl) >= 2: polygon(topl + botl[::-1], mix(GREY, 0.43))
    # The glass: its edge, a streak of light down its left and a fainter one on its right, a glint on the dome, the pip.
    pts = outline(g, cx, top, -0.5, glass_bot - (0 if g["base"] else 0.5), True)
    if g["base"]: line(pts, 1.0, GREY)
    else: polygon(pts, 'none', GREY, 1.0)
    y0, y1 = top + g["dome_top"] + g["dome"] * 0.9, top + glass_bot - 2.5
    L = y1 - y0
    rect(cx - R + 1.9, y0 + 0.1 * L, cx - R + 3.0, y0 + 0.9 * L, mix(LIGHTGREY, 0.3))
    rect(cx - R + 1.9, y0 + 0.28 * L, cx - R + 3.0, y0 + 0.72 * L, mix(LIGHTGREY, 0.55))
    rect(cx + R - 2.6, y0 + 0.3 * L, cx + R - 2.0, y0 + 0.65 * L, mix(LIGHTGREY, 0.2))
    ellipse(cx + R * 0.38, top + g["dome_top"] + g["dome"] * 0.45, R * 0.16, g["dome"] * 0.13, mix(LIGHTGREY, 0.7))
    rect(cx - g["pw"], top + 0.3, cx + g["pw"], top + g["dome_top"] + 1.0, GREY)

# ---------------------------------------------------------------- `tubes` in neon (tubes_gen.py's bent glass word)
T_LEFT, S_RIGHT = -7.5, 151.0
h, a_ = 30, 50
def bent(points, radius):
    """A run through `points`, each corner bent round with `radius` (or less where the runs are short)."""
    if isinstance(radius, (int, float)): radius = [radius] * len(points)
    out = [points[0]]
    for i in range(1, len(points) - 1):
        p0, p1, p2 = points[i - 1], points[i], points[i + 1]
        a = (p0[0] - p1[0], p0[1] - p1[1]); b = (p2[0] - p1[0], p2[1] - p1[1])
        la, lb = math.hypot(*a), math.hypot(*b)
        a = (a[0] / la, a[1] / la); b = (b[0] / lb, b[1] / lb)
        turn = math.acos(max(-1.0, min(1.0, a[0] * b[0] + a[1] * b[1])))
        if radius[i] <= 0 or turn > math.pi - 1e-3: out.append(tuple(p1)); continue
        t = radius[i] / math.tan(turn / 2)
        t = min(t, la * 0.5 if i > 1 else la, lb * 0.5 if i < len(points) - 2 else lb)
        r = t * math.tan(turn / 2)
        s0 = (p1[0] + a[0] * t, p1[1] + a[1] * t); s1 = (p1[0] + b[0] * t, p1[1] + b[1] * t)
        bx, by = a[0] + b[0], a[1] + b[1]; bl = math.hypot(bx, by); bx, by = bx / bl, by / bl
        c = (p1[0] + bx * r / math.sin(turn / 2), p1[1] + by * r / math.sin(turn / 2))
        ang0 = math.atan2(s0[1] - c[1], s0[0] - c[0]); ang1 = math.atan2(s1[1] - c[1], s1[0] - c[0])
        d = (ang1 - ang0 + math.pi) % (2 * math.pi) - math.pi
        for k in range(6): an = ang0 + d * k / 5; out.append((c[0] + r * math.cos(an), c[1] + r * math.sin(an)))
    out.append(points[-1])
    return out
word = [
    bent([(6, a_), (6, h)], 0),                                                     # the t's stem, top
    bent([(T_LEFT, h), (27, h), (27, 22)], 6),                                      # its bar, bent down into the u
    bent([(6, h), (6, 0), (17, 0), (17, 3)], [0, 0, 9, 0]),                         # its foot, a hook
    bent([(27, 22), (27, 0), (51, 0), (51, h)], [0, 0, 12, 0]),                     # the u's bowl
    bent([(51, h), (51, 0), (64, 0)], [0, 0, 0]),                                   # its right side, on to the b
    bent([(64, a_), (64, 0)], 0),                                                   # the b's stem
    bent([(64, h), (84, h), (84, 0), (64, 0)], [0, 10, 10, 0]),                     # its bowl
    bent([(84, 15), (114, 15), (114, h), (90, h), (90, 0), (114, 0)], [0, 0, 11, 11, 11, 0]),   # into the e
    bent([(114, 0), (138, 0), (138, 15), (122, 15), (122, h), (S_RIGHT, h)], [0, 0, 8, 7.5, 7.5, 0]),    # the s
]
WS, WY, ITALIC, GT = 0.76, 111 + DY, 9.0, 5.6
WCX = (288 + 428) / 2                     # over the small tubes' middles
lean = math.tan(math.radians(ITALIC))
sheared = [[(x + y * lean, y) for (x, y) in p] for p in word]
wx = WCX - (min(x for p in sheared for x, _ in p) + max(x for p in sheared for x, _ in p)) / 2 * WS
WP = [[(wx + x * WS, WY - y * WS) for (x, y) in p] for p in sheared]
# The gas's light, strongest along the tube's middle and fading out a little past the glass (the OP-1 draws no glass
# when lit, 12/9).
ends = []                                                                 # each end once, drawn round
for p in WP:
    for q in (p[0], p[-1]):
        if all(math.hypot(q[0] - o[0], q[1] - o[1]) > 0.5 for o in ends): ends.append(q)
for wd, c in ((8.0, mix(GAS, 0.09)), (5.6, mix(GAS, 0.24)), (3.4, mix(GAS, 0.5)), (1.6, mix(GAS, 0.78))):
    for p in WP: line(p, wd, c, gap=0.9)
    for x, y in ends: circle(x, y, wd / 2, c)

# ---------------------------------------------------------------- the 6V6s' glow (nodes 0-1) and the palette
BLUE_STEPS = [0.03, 0.07, 0.11, 0.16, 0.22, 0.29, 0.37, 0.46]
glows = []
for i, (cx, y0, y1, hw) in enumerate(glow_nodes):
    pts = [(cx - hw + 2, y0), (cx + hw - 2, y0), (cx + hw, y0 + 2), (cx + hw, y1 - 2), (cx + hw - 2, y1),
           (cx - hw + 2, y1), (cx - hw, y1 - 2), (cx - hw, y0 + 2)]
    c = mix(BLUE_GLOW, BLUE_STEPS[1])
    glows.append(f'<path id="{P}_node_{i}" d="M {X(pts[0][0])} {Yo(pts[0][1])} ' +
                 ' '.join(f'L {X(x)} {Yo(y)}' for x, y in pts[1:]) + f' Z" fill="{c}" stroke="{c}" stroke-width="0.5"/>')
it = iter(glows)
E = [next(it) if e is None else e for e in E]
for i, a in enumerate(BLUE_STEPS):
    c = mix(BLUE_GLOW, a)
    E.append(f'<path id="{P}_palette_{i}" d="M 600 300 L 601 300 L 601 301 Z" fill="{c}" stroke="{c}" stroke-width="0.5"/>')

out = ['<?xml version="1.0" encoding="utf-8"?>',
       '<svg xmlns="http://www.w3.org/2000/svg" width="480" height="222" viewBox="0 0 480 222">'] + E + ['</svg>']
path = pathlib.Path(__file__).resolve().parent.parent / 'extension' / 'artwork' / 'tubes.svg'
path.write_text('\n'.join(out) + '\n')
print('wrote', path, len('\n'.join(out)), 'bytes,', len(E), 'elements')
