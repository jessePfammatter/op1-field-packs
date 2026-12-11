"""settings_svg.py: writes settings.svg.make, the picture of tape sounds' settings page (tape sounds 9.2).

    python3 settings_svg.py [--display UNIT/content/display] [--out settings.svg.make]

The page is laid out as the unit's own settings screen (shift + COM, then T1): a column of groups on the left with
the grey bar under the chosen one, a line, the group's settings on the right (names in ochre, the chosen one light
grey, values red), and BACK at the bottom left. Every shape and number below is ours, measured off the screen; the
picture's frame (the SVG's opening and closing, 371 and 7 bytes) is taken on the unit from its own tempo.svg, as
open-field's list example takes it, so no byte of Teenage Engineering's is in this repository or the pack.

Text goes into placeholders (a group holding a stroked path whose top-left is where the text begins, its stroke the
letters' colour): the firmware writes it in its own letters, as its settings lists do.
"""
import argparse, os, zlib

ROW_TOP = [2, 25, 47, 70, 92, 115, 138]      # the stock rows' text tops (22.7 px apart)
GROUPS, ROWS = 3, 3
BLUE, CHOSEN_LEFT, OCHRE, CHOSEN, RED, BAR, PILL = "#396183", "#C5CABD", "#8B6539", "#CDD2C5", "#E42A12", "#1E252B", "#294062"


def place(name, x, top, colour):
    return ('<g id="%s"><path fill="none" stroke="%s" stroke-width="1.3" stroke-linecap="square" d="M%d,%dV%d"/></g>'
            % (name, colour, x, top + 15, top))


def body():
    out = ['<path id="ts_bar" fill="%s" d="M1.5,0H140.5V20H1.5z"/>' % BAR,                    # our own path data, not the
           '<path fill="none" stroke="%s" stroke-width="2" d="M145.5,1.5V201"/>' % BAR,             # stock picture's shapes
           '<path fill="%s" d="M0,206.5L1,204L2.5,202.3L4.8,200.8L8,200H66L69.2,200.8L71.5,202.3L73,204L74.5,206.5V220H0z"/>' % PILL]   # lines only: an arc stops the unit's reader
    for g in range(GROUPS):                                  # each group's name twice: blue, and light grey when chosen
        out.append(place("ts_g%d" % g, 11, ROW_TOP[g], BLUE))
        out.append(place("ts_G%d" % g, 11, ROW_TOP[g], CHOSEN_LEFT))
    for r in range(ROWS):                                    # each row: its name in ochre or light grey, its value red
        out.append(place("ts_r%d" % r, 159, ROW_TOP[r], OCHRE))
        out.append(place("ts_R%d" % r, 159, ROW_TOP[r], CHOSEN))
        out.append(place("ts_v%d" % r, 360, ROW_TOP[r], RED))
    # BACK in the stock pill's smaller letters (a text part keeps the list's size, and a moved one did not show):
    # four letters of straight strokes, measured off the unit's own BACK
    out.append('<path id="ts_back" fill="none" stroke="%s" stroke-width="1.7" stroke-linejoin="round" d="'
               'M15.5,204.5V215.5H21L23,214V211.2L21.5,209.8H15.5M21.5,209.8L23,208.4V206L21.5,204.5H15.5'
               'M26.3,215.8L30.8,204.5L35.3,215.8M28,211.6H33.6'
               'M46,206.2L44.4,204.5H40.6L39,206.2V213.8L40.6,215.5H44.4L46,213.8'
               'M49.5,204.5V215.8M49.5,210.6H51.2L56.4,204.5M51.2,210.6L57.2,215.8"/>' % CHOSEN)
    return "\n".join(out) + "\n"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--display", default=os.path.expanduser("~/Claude/Local/op1-field/tests/qdisk/content/display"))
    ap.add_argument("--out", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "settings.svg.make"))
    a = ap.parse_args()
    stock = open(os.path.join(a.display, "tempo.svg"), "rb").read()
    assert len(stock) == 43996 and zlib.crc32(stock) & 0xffffffff == 0xeb050950, "not the tempo.svg of OS 1.7.3"
    head, tail = 371, 7
    assert stock[-tail:] == b"</svg>\n" and stock[:head].rstrip().endswith(b">")
    ours = body().encode("ascii")
    text = ("op1f picture 2\nsize %d\nfrom tempo.svg %d %08x\nc 0 0 %d\na %d\n" % (
        head + len(ours) + tail, len(stock), zlib.crc32(stock) & 0xffffffff, head, len(ours))).encode("ascii")
    text += ours + b"\nc 0 %d %d\n" % (len(stock) - tail, tail)
    open(a.out, "wb").write(text)
    print("wrote %s: a picture of %d bytes" % (a.out, head + len(ours) + tail))


if __name__ == "__main__":
    main()
