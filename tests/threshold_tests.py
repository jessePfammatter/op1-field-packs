"""threshold_tests.py [--pack FILE] [--only NAME,...] [--jobs N]: tape sounds 9's THRESHOLD REC (and QUANTIZE's switch)
in op1emu, at the unit's timing, on a copy of the quantize test disk (tests/qdisk: the "play day" tape, whose audio is in
its .emmc.img, so what a take writes on the tape can be read back).

Each case: a fresh clone of the disk with the pack as user/pk/tape sounds.pack, the settings file user/pf/.options if
the case sets options, a WAV on the line input (--line-in), an input script; then checks on the log and on track 1 of
the tape (compared with the tape's export, what the track held before). Results in runs/th-<case>/; a summary on
stdout; the exit code is the number of failed cases. Needs numpy and soundfile (the quantize venv).
"""
import argparse, concurrent.futures, math, os, re, shutil, struct, subprocess, sys, time, wave
import numpy as np
import soundfile as sf

HERE = os.path.dirname(os.path.abspath(__file__))
OF = os.path.expanduser('~/Claude/Local/op1-field/open-field')
EMU = os.path.join(OF, 'emulator')
LDR = os.path.join(OF, 'unit/install-folder/open-field-os.ldr')
QDISK = os.path.join(HERE, 'qdisk')
RUNS = os.path.join(HERE, 'runs')
WAVS = os.path.join(RUNS, 'th-wavs')
EXPORT = os.path.join(HERE, 'qtapes', 'play day')
DEFAULT_PACK = os.path.join(OF, 'out/tapesounds-v9.pack')
UNIT = '--timing unit --tp fit=2 --kb-uart --msi raw --sec-nest --wbuf'.split()
TAPE, FRAMES, CHUNKS = 3, 16384, 969
TAPE_PART_START = 8192 + 2048 * (TAPE - 1)


def make_wav(name, bursts, secs=40, sr=44100):
    """A stereo 16-bit WAV: 220 Hz bursts (start s, length s, dBFS), silence elsewhere."""
    p = os.path.join(WAVS, name)
    if os.path.exists(p):
        return p
    t = np.arange(int(sr * secs)) / sr
    v = np.zeros_like(t)
    for s, d, db in bursts:
        m = (t >= s) & (t < s + d)
        v[m] += 10 ** (db / 20) * np.sin(2 * np.pi * 220 * t[m])
    x = (np.clip(v, -1, 1) * 32767).astype('<i2')
    with wave.open(p, 'wb') as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(sr)
        w.writeframes(np.repeat(x, 2).tobytes())
    return p


# The scripts. Times are the emulator's (the log's). The WAV's tone at 20 s reaches the input about 23.5 s in.
TAPE_T1_INPUT = ['8000 press 4', '8800 press 6', '10000 press 43']          # tape screen, track 1, the tape's input on
HELD = TAPE_T1_INPUT + ['12000 down 33', '13000 shot 01-waiting', '27000 up 33', '29000 press 35', '31000 shot 02-stopped']
ARMED = TAPE_T1_INPUT + ['12000 down 38', '12100 down 33', '12200 up 33', '12300 up 38', '13000 shot 01-armed',
                         '29000 press 35', '31000 shot 02-stopped']
ARMED_KEY = TAPE_T1_INPUT + ['12000 down 38', '12100 down 33', '12200 up 33', '12300 up 38', '13000 shot 01-armed',
                             '16000 down 28', '16400 up 28', '17000 shot 02-after-key', '22000 press 35']
# the input key left off (this disk's tapes start with it off)
TAPE_T1 = ['8000 press 4', '8800 press 6']
HELD_NO_INPUT = TAPE_T1 + ['12000 down 33', '13000 shot 01-waiting', '27000 up 33', '29000 press 35']
# the input key on, then off again, before the wait (the input key under REC held is TE's own: the wait goes to 6)
HELD_INPUT_ON_OFF = TAPE_T1 + ['10000 press 43', '10800 press 43', '12000 down 33', '27000 up 33', '29000 press 35']
# synth slot 7 (sound key 19: the disk's slot 7 is on AMP) put in place, then the tape, the input key left off
AMP_HELD = ['7000 press 2', '7600 press 19', '8000 press 4', '8800 press 6', '12000 down 33', '13000 shot 01-waiting',
            '27000 up 33', '29000 press 35']
SHIFT_HELD = TAPE_T1_INPUT + ['12000 down 33', '22000 down 38', '24500 shot 01-shift', '25000 up 38', '27000 up 33',
                              '29000 press 35']


class Run:
    def __init__(self, name, out):
        self.name, self.out, self.fails = name, out, []
        logs = sorted(os.listdir(os.path.join(out, 'disk', 'logs')),
                      key=lambda f: os.path.getmtime(os.path.join(out, 'disk', 'logs', f)))
        self.text = open(os.path.join(out, 'disk', 'logs', logs[-1]), errors='replace').read()

    def check(self, ok, what):
        if not ok:
            self.fails.append(what)

    def logged(self, s):
        self.check(s in self.text, 'logged: %r' % s)

    def not_logged(self, s):
        self.check(s not in self.text, 'not logged: %r' % s)

    def clean(self):
        for bad in ('assert', 'exception', 'Exception', 'abort'):
            self.not_logged(bad)
        self.logged('tape sounds 9: started')

    def track1(self):
        """Track 1 now and as the export had it: (tone seconds, first frame of tone in loop order or None)."""
        exp, _ = sf.read(os.path.join(EXPORT, 'track_1.wav'), dtype='int32', always_2d=True)
        m = open(os.path.join(self.out, 'disk', 'user', 'tape%02d_map.bin' % TAPE), 'rb').read()
        w = struct.unpack('<%dH' % (4 * CHUNKS), m[4:4 + 8 * CHUNKS])[:CHUNKS]
        now = np.zeros(CHUNKS * FRAMES, dtype=np.int64)
        with open(os.path.join(self.out, 'disk', '.emmc.img'), 'rb') as img:
            for k in range(CHUNKS):
                if w[k] == 0xffff:
                    continue
                img.seek(TAPE_PART_START * 524288 + (w[k] << 17))
                b = img.read(FRAMES * 8)
                b += b'\0' * (FRAMES * 8 - len(b))
                now[k * FRAMES:(k + 1) * FRAMES] = np.frombuffer(b, '<i4').reshape(-1, 2)[:, 0]
        before = np.zeros_like(now)
        before[:len(exp)] = exp[:, 0]
        # the tone's bins: 0.1 s pieces of the change with some level and a pitch of 220 Hz
        tone = 0
        # the take adds to what the track held (the tape mixes the input in), so the tone is looked for in the change
        for i in range(0, len(now) - 4410, 4410):
            s = (now[i:i + 4410] - before[i:i + 4410]).astype(float) / 2 ** 31
            if s.std() < 10 ** (-55 / 20):
                continue
            z = np.nonzero(np.diff(np.signbit(s)))[0]
            if len(z) > 4 and abs(44100 / np.median(np.diff(z)) / 2 - 220) < 10:
                tone += 1
        return tone / 10.0


def blocks_line(run):
    m = re.search(r'the take began (\d+) blocks after the input crossed the level \((\d+) after the press\)', run.text)
    return (int(m.group(1)), int(m.group(2))) if m else None


def c_held(run):
    run.clean()
    run.logged('waiting (REC held) for the input over -34 dBFS (TE)')
    run.logged('started the take 1')
    run.logged("the tape's wait 2 -> 3")
    b = blocks_line(run)
    run.check(b is not None and b[0] <= 40, 'the take began within 40 blocks (58 ms) of the crossing: %r' % (b,))
    t = run.track1()
    run.check(3.5 <= t <= 4.3, 'track 1 holds about 4 s of the tone (%.1f s)' % t)
    run.extra = 'take after %s blocks; %.1f s of tone on track 1' % (b[0] if b else '?', t)


def c_armed(run):
    run.clean()
    run.logged("the tape's wait 0 -> 5")
    run.logged('waiting (armed) for the input')
    run.logged('started the take 1')
    run.check(re.search(r"the tape's wait [25] -> 3", run.text) is not None, 'the take began (wait -> 3)')
    t = run.track1()
    run.check(3.5 <= t <= 4.3, 'track 1 holds about 4 s of the tone (%.1f s)' % t)
    run.extra = '%.1f s of tone on track 1' % t


def c_armed_key(run):
    run.clean()
    run.logged('waiting (armed) for the input')
    run.logged('a key started the armed take')
    run.not_logged('started the take 1')
    run.check(re.search(r"the tape's wait [25] -> 3", run.text) is not None, 'the take began (wait -> 3)')


def c_under(run):
    run.clean()
    run.logged('waiting (REC held) for the input over -34 dBFS (TE)')
    run.not_logged('started the take')
    run.logged('the wait ended without the input')
    run.not_logged("the tape's wait 2 -> 3")
    t = run.track1()
    run.check(t == 0, 'no tone on track 1 (%.1f s)' % t)


def c_off(run):
    run.clean()
    run.logged('threshold (tape sounds 9.1): started, off')
    run.not_logged('waiting (REC held)')
    run.not_logged('started the take')
    run.not_logged("the tape's wait 2 -> 3")
    t = run.track1()
    run.check(t == 0, 'no tone on track 1 (%.1f s)' % t)


def c_off_armed_key(run):
    """Switched off, an armed tape is TE's own again: a key does not start it."""
    run.clean()
    run.logged("the tape's wait 0 -> 5")
    run.not_logged('a key started the armed take')
    run.check(re.search(r"the tape's wait \d -> 3", run.text) is None, 'no take began')


def c_fixed(run):
    run.clean()
    run.logged('started, on, level -48')
    run.logged('waiting (REC held) for the input over -48 dBFS (-48)')
    run.logged('started the take 1')
    t = run.track1()
    run.check(t >= 3.5, 'the -40 dBFS tone is on track 1 (%.1f s)' % t)


def c_shift(run):
    run.clean()
    run.logged("waiting for shift's release")
    m = re.search(r'\s(\d+)\.(\d+)\.\d+: I threshold\[7\]', run.text)
    at = int(m.group(1)) + int(m.group(2)) / 1000 if m else 0
    run.check(25.0 <= at <= 25.3, "PLAY pressed as shift was let go at 25 s (%.3f)" % at)
    run.extra = 'PLAY at %.3f s' % at


def c_input_off(run):
    run.clean()
    run.logged('waiting (REC held)')
    run.logged('not listening: the input key is off')
    run.not_logged('started the take')
    run.check(re.search(r"the tape's wait \d -> 3", run.text) is None, 'no take began')


def c_amp(run):
    run.clean()
    run.check('listening: the synth' in run.text or 'listening: the input key is on' in run.text, 'listening on AMP')
    run.not_logged('not listening')
    run.logged('started the take 1')
    run.extra = 'listening: %s' % ('engine' if 'listening: the synth' in run.text else 'input key')


def c_quantize_off(run):
    run.clean()
    run.logged('quantize (tape sounds 9): started (hold tape + split after a lift), off')
    run.not_logged('quantize: track')
    run.logged('do_lift')


TONE = [(20.0, 4.0, -20.0)]
QUIET = [(20.0, 4.0, -40.0)]
OFF = 'tape sounds/THRESHOLD REC=0\n'
QOFF = 'tape sounds/QUANTIZE=0\n'
CASES = [
    # name, script, wav bursts, options file, seconds, check
    ('held', HELD, TONE, None, 33, c_held),
    ('armed', ARMED, TONE, None, 33, c_armed),
    ('armed-key', ARMED_KEY, [], None, 24, c_armed_key),
    ('under-level', HELD, QUIET, None, 33, c_under),
    ('off', HELD, TONE, OFF, 33, c_off),
    ('off-armed-key', ARMED_KEY, [], OFF, 24, c_off_armed_key),
    ('fixed-48', HELD, QUIET, 'tape sounds/THRESHOLD=3\n', 33, c_fixed),
    ('shift-held', SHIFT_HELD, TONE, None, 31, c_shift),
    ('quantize-off', None, [], QOFF, 26, c_quantize_off),
    ('input-off', HELD_NO_INPUT, TONE, None, 31, c_input_off),
    ('input-on-off', HELD_INPUT_ON_OFF, TONE, None, 31, c_input_off),
    ('amp-engine', AMP_HELD, TONE, None, 31, c_amp),
]


def run_case(c, pack):
    name, script, bursts, options, secs, check = c
    out = os.path.join(RUNS, 'th-' + name)
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    disk = os.path.join(out, 'disk')
    subprocess.run(['cp', '-cR', QDISK, disk], check=True)            # APFS clones: the 6 GB sparse image is free
    os.remove(os.path.join(disk, 'user', 'pk', 'quantize.pack'))
    shutil.copyfile(pack, os.path.join(disk, 'user', 'pk', 'tape sounds.pack'))
    if options:
        with open(os.path.join(disk, 'user', 'pf', '.options'), 'w') as f:
            f.write(options)
    if script is None:
        inp = os.path.join(HERE, 'input', 'quantize-2.txt')
    else:
        inp = os.path.join(out, 'input.txt')
        with open(inp, 'w') as f:
            f.write('\n'.join(script) + '\n')
    wav = make_wav(('tone-' + '-'.join('%g_%g_%g' % b for b in bursts) if bursts else 'silence') + '.wav', bursts)
    cmd = [os.path.join(EMU, 'op1emu')] + UNIT + ['--line-in', wav, '--seconds', str(secs), '--rtc',
           '2026-12-06T20:00:00', '--disk', disk, '--out', out, '--frames', '1000', '--input', inp, LDR]
    t0 = time.time()
    with open(os.path.join(out, 'stdout.txt'), 'w') as so, open(os.path.join(out, 'stderr.txt'), 'w') as se:
        subprocess.run(cmd, cwd=EMU, stdout=so, stderr=se)
    run = Run(name, out)
    run.extra = ''
    try:
        check(run)
    except Exception as e:
        run.fails.append('check error: %r' % e)
    run.secs = time.time() - t0
    return run


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--pack', default=DEFAULT_PACK)
    ap.add_argument('--only', default='')
    ap.add_argument('--jobs', type=int, default=3)
    a = ap.parse_args()
    os.makedirs(WAVS, exist_ok=True)
    todo = [c for c in CASES if not a.only or c[0] in a.only.split(',')]
    print('pack %s, %d case(s)' % (a.pack, len(todo)), flush=True)
    failed = 0
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as ex:
        for run in ex.map(lambda c: run_case(c, a.pack), todo):
            print('%-4s %-14s %4.0f s  %s' % ('ok' if not run.fails else 'FAIL', run.name, run.secs, run.extra), flush=True)
            for f in run.fails:
                print('       - ' + f)
            failed += bool(run.fails)
    print('%d of %d passed' % (len(todo) - failed, len(todo)))
    return failed


if __name__ == '__main__':
    sys.exit(main())
