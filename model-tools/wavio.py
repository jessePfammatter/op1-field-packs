"""wavio.py: WAV in and out (PCM 16/24/32 and float 32), with nothing beyond numpy. From quantize/quantize.py."""
import struct
import numpy as np


def read_wav(path):
    """(frames, channels) float64 in -1..1, and the format: dict(tag, ch, rate, bits)."""
    with open(path, 'rb') as f:
        data = f.read()
    if data[:4] != b'RIFF' or data[8:12] != b'WAVE':
        raise ValueError('not a WAV file: %s' % path)
    pos, fmt, frames = 12, None, None
    while pos + 8 <= len(data):
        cid, size = data[pos:pos + 4], struct.unpack('<I', data[pos + 4:pos + 8])[0]
        body = data[pos + 8:pos + 8 + size]
        if cid == b'fmt ':
            tag, ch, rate, _, align, bits = struct.unpack('<HHIIHH', body[:16])
            if tag == 0xFFFE and len(body) >= 26:
                tag = struct.unpack('<H', body[24:26])[0]   # WAVE_FORMAT_EXTENSIBLE: the subformat's tag
            fmt = dict(tag=tag, ch=ch, rate=rate, bits=bits)
        elif cid == b'data':
            frames = body
        pos += 8 + size + (size & 1)
    if fmt is None or frames is None:
        raise ValueError('no fmt or data chunk: %s' % path)
    ch, bits, tag = fmt['ch'], fmt['bits'], fmt['tag']
    if tag == 3 and bits == 32:
        x = np.frombuffer(frames, '<f4').astype(np.float64)
    elif tag == 1 and bits == 16:
        x = np.frombuffer(frames, '<i2') / 32768.0
    elif tag == 1 and bits == 24:
        b = np.frombuffer(frames, np.uint8).reshape(-1, 3)
        v = (b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8) | (b[:, 2].astype(np.int32) << 16))
        x = np.where(v >= 1 << 23, v - (1 << 24), v) / float(1 << 23)
    elif tag == 1 and bits == 32:
        x = np.frombuffer(frames, '<i4') / 2147483648.0
    else:
        raise ValueError('WAV format tag %d, %d bits: not handled' % (tag, bits))
    n = len(x) // ch
    return x[:n * ch].reshape(n, ch), fmt


def write_float_wav(path, x, rate):
    """A mono or (frames, channels) signal as 32-bit float, unclipped (a capture can be driven past 0 dBFS)."""
    x = np.asarray(x, dtype=np.float64)
    if x.ndim == 1:
        x = x[:, None]
    ch = x.shape[1]
    frames = x.astype('<f4').tobytes()
    align = ch * 4
    head = struct.pack('<4sI4s4sIHHIIHH4sI', b'RIFF', 36 + len(frames), b'WAVE', b'fmt ', 16, 3, ch, rate,
                       rate * align, align, 32, b'data', len(frames))
    with open(path, 'wb') as f:
        f.write(head)
        f.write(frames)
