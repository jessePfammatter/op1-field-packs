"""montage.py <out.png> <frame.raw>...: several emulator screens stacked, 2 columns, at half size, no Pillow."""
import struct, sys, zlib
W, H, S = 480, 216, 2
def load(p):
    raw = open(p, 'rb').read()
    img = []
    for y in range(0, H, S):
        row = []
        for x in range(0, W, S):
            i = (y + ((479 - x) << 8)) * 2
            v = raw[i] | raw[i + 1] << 8
            r, g, b = (v >> 11) & 31, (v >> 5) & 63, v & 31
            row.append((r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2))
        img.append(row)
    return img
imgs = [load(p) for p in sys.argv[2:]]
cols = 2; w, h = W // S, H // S; gap = 4
rows_n = (len(imgs) + cols - 1) // cols
OW, OH = cols * w + (cols - 1) * gap, rows_n * h + (rows_n - 1) * gap
out = [[(80, 80, 80)] * OW for _ in range(OH)]
for k, img in enumerate(imgs):
    ox, oy = (k % cols) * (w + gap), (k // cols) * (h + gap)
    for y in range(h):
        out[oy + y][ox:ox + w] = img[y]
data = b''.join(b'\x00' + bytes(c for px in row for c in px) for row in out)
def chunk(t, d):
    c = t + d
    return struct.pack('>I', len(d)) + c + struct.pack('>I', zlib.crc32(c) & 0xffffffff)
open(sys.argv[1], 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', OW, OH, 8, 2, 0, 0, 0))
                              + chunk(b'IDAT', zlib.compress(data, 9)) + chunk(b'IEND', b''))
