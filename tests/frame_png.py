"""frame_png.py <frame.raw> <out.png>: the emulator's screen (480x256 RGB565, column-major, flipped) as a PNG, no Pillow."""
import struct, sys, zlib
raw = open(sys.argv[1], 'rb').read()
W, H = 480, 216
rows = []
for y in range(H):
    row = bytearray(b'\x00')
    for x in range(W):
        i = (y + ((479 - x) << 8)) * 2
        v = raw[i] | raw[i + 1] << 8
        r, g, b = (v >> 11) & 31, (v >> 5) & 63, v & 31
        row += bytes((r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2))
    rows.append(bytes(row))
def chunk(t, d):
    c = t + d
    return struct.pack('>I', len(d)) + c + struct.pack('>I', zlib.crc32(c) & 0xffffffff)
png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', W, H, 8, 2, 0, 0, 0)) \
    + chunk(b'IDAT', zlib.compress(b''.join(rows), 9)) + chunk(b'IEND', b'')
open(sys.argv[2], 'wb').write(png)
