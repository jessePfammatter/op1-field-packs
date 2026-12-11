"""verify_quantize.py RUN_DIR [--bpm-q4 N]: after a quantize run in the emulator (lift, tape + split, drop on one track of
the play day tape), compare the bytes with the Mac harness (quantize-src/qcore_test).

The harness gets the clip as TE's lift leaves it in the emulator: the export's frames of the lifted range with the first
and last 512 zeroed (the clip's padding blocks, which make_tapes does not fill). It runs with the tempo the pack read
(BPM x 16, from the log's tenths unless given), the grid and strength from the log, and the lift's tape start.
Checks: the clipboard partition against the harness's output, and the tape after the drop against the clipboard.
The export is the owner's: nothing is copied out of the scratch folder.
"""
import argparse, json, os, re, struct, subprocess, sys
import numpy as np
import soundfile as sf

HERE = os.path.dirname(os.path.abspath(__file__))
EXPORT = os.path.join(HERE, 'qtapes', 'play day')
HARNESS = os.path.join(os.path.dirname(HERE), 'my-packs', 'tape-sounds', 'quantize', 'qcore_test')
TAPE, FRAMES, CHUNKS = 3, 16384, 969
CLIP_PART_START = {0: 26624, 1: 26880, 2: 27136, 3: 27392}     # 512 KiB units
TAPE_PART_START = 8192 + 2048 * (TAPE - 1)
GRID_N = {'1/8': 8, '1/16': 16, '1/32': 32, '1/8T': 12, '1/16T': 24}

ap = argparse.ArgumentParser()
ap.add_argument('run')
ap.add_argument('--bpm-q4', type=int)
ap.add_argument('--scratch', default=os.environ.get('TMPDIR', '/tmp'))
a = ap.parse_args()
disk = os.path.join(a.run, 'disk')
logs = sorted(os.listdir(os.path.join(disk, 'logs')), key=lambda f: os.path.getmtime(os.path.join(disk, 'logs', f)))
text = open(os.path.join(disk, 'logs', logs[-1]), errors='replace').read()
ch, s0, s1 = map(int, re.search(r'do_lift: ch=(\d+), start=(\d+), end=(\d+)', text).groups())
q = re.search(r'quantize: track (\d+), (\d+) frames, grid (\S+) at (\d+)\.(\d) BPM, strength (\d+)%: (\d+) hits, (\d+) moved, '
              r'(\d+) left, grid phase (\d+)/256', text)
drop = re.search(r'do_drop: src_ch=(\d+), dst_ch=(\d+), start=(\d+), framecount=(\d+)', text)
n = s1 - s0
grid, strength, hits, phase = q.group(3), int(q.group(6)), int(q.group(7)), int(q.group(10))
bpm_q4 = a.bpm_q4 or (int(q.group(4)) * 16 + (int(q.group(5)) * 16 + 9) // 10)
print('lift: track %d, %d..%d (%d frames); pack: grid %s, strength %d%%, %d hits, phase %d/256, BPM x 16 = %d'
      % (ch + 1, s0, s1, n, grid, strength, hits, phase, bpm_q4))


def img_read(off, count):
    with open(os.path.join(disk, '.emmc.img'), 'rb') as f:
        f.seek(off)
        b = f.read(count)
    return b + b'\0' * (count - len(b))


def tape_track(c, start, count):
    m = open(os.path.join(disk, 'user/tape%02d_map.bin' % TAPE), 'rb').read()
    w = struct.unpack('<%dH' % (4 * CHUNKS), m[4:4 + 8 * CHUNKS])[c * CHUNKS:(c + 1) * CHUNKS]
    out = np.zeros((count, 2), dtype=np.int32)
    f = start
    while f < start + count:
        k, o = divmod(f, FRAMES)
        m_ = min(FRAMES - o, start + count - f)
        if w[k] != 0xffff:
            out[f - start:f - start + m_] = np.frombuffer(img_read(TAPE_PART_START * 524288 + (w[k] << 17) + o * 8, m_ * 8), '<i4').reshape(-1, 2)
        f += m_
    return out


data, _ = sf.read(os.path.join(EXPORT, 'track_%d.wav' % (ch + 1)), dtype='int32', always_2d=True)
clip_in = np.zeros((n, 2), dtype=np.int32)
part = data[s0:s1]
clip_in[:len(part)] = part
clip_in[:512] = 0
clip_in[-512:] = 0
wav = os.path.join(a.scratch, 'quantize-clip-in.wav')
sf.write(wav, clip_in, 44100, subtype='PCM_32')
raw, js = os.path.join(a.scratch, 'quantize-clip-out.raw'), os.path.join(a.scratch, 'quantize-hits.json')
out = subprocess.run([HARNESS, wav, raw, js, '--bpm', '%.6f' % (bpm_q4 / 16.0), '--grid', str(GRID_N[grid]),
                      '--strength', str(strength), '--tape-start', str(s0), '--budget', '1'],
                     capture_output=True, text=True, check=True).stdout.strip()
print('harness:', out)
r = json.load(open(js))
print('harness: %d hits, phase %d/256 (pack: %d hits, phase %d/256)' % (len(r['hits']), r['phase_q8'], hits, phase))
want = np.fromfile(raw, '<i4').reshape(-1, 2)
clip = np.frombuffer(img_read(CLIP_PART_START[ch] * 524288, n * 8), '<i4').reshape(-1, 2)
d = np.nonzero(np.any(clip != want, axis=1))[0]
print('clipboard vs harness: %d frames, %d differ%s' % (n, len(d), ' (first %d, last %d)' % (d[0], d[-1]) if len(d) else ''))
d2 = np.nonzero(np.any(clip != clip_in, axis=1))[0]
print('clipboard vs the lift as is: %d frames changed by the quantize' % len(d2))
if drop:
    sc, dc, d0, dn = map(int, drop.groups())
    tape = tape_track(dc, d0, dn)
    d3 = np.nonzero(np.any(tape != clip[:dn], axis=1))[0]
    print('drop: track %d at %d, %d frames; tape vs clipboard: %d differ' % (dc + 1, d0, dn, len(d3)))
for p in (wav, raw):
    os.remove(p)
