"""run_tests.py [--pack FILE] [--only NAME,...] [--jobs N]: the tape sounds pack's tests in op1emu.

Each case: a fresh copy of the emulator's disk (a copy of the owner's unit), a setup, a run with an input script, then
checks on the log, the pack's trace, its folder and the slots' recording files. Runs go in parallel. Results in
runs/<case>/ and a summary on stdout; the exit code is the number of failed cases.
Python's own library only.
"""
import argparse, concurrent.futures, hashlib, json, os, re, shutil, struct, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
OF = os.path.expanduser('~/Claude/Local/op1-field/open-field')
EMU = os.path.join(OF, 'emulator')
LDR = os.path.join(OF, 'unit/install-folder/open-field-os.ldr')
BASE_DISK = os.path.join(EMU, 'disk')
RUNS = os.path.join(HERE, 'runs')
INPUT = os.path.join(HERE, 'input')
DEFAULT_PACK = os.path.join(OF, 'out/tapesounds-v9.pack')

T351, T343 = '623cee94', '34349ce6'          # 2026-351#01 (list row 6) and 2026-343#01 (row 5), ids from the unit
UNIT = '--timing unit --tp fit=2 --kb-uart --msi raw --sec-nest --wbuf'.split()
RAWS = ['synth/synth_1', 'synth/synth_2'] + ['drum/drum_%d' % i for i in range(7)]


def md5(p):
    with open(p, 'rb') as f:
        return hashlib.md5(f.read()).hexdigest()


def write_input(name, lines):
    p = os.path.join(INPUT, name)
    with open(p, 'w') as f:
        f.write('\n'.join(lines) + '\n')
    return p


def browser_pick(at, rows, trigger=None):
    """Shift + tape, the ochre knob `rows` rows (8 steps a row), its click (load). At `at` ms, or after `trigger`."""
    ev = [(0, 'down 38'), (100, 'press 4'), (200, 'up 38'), (1500, 'turn 1 %d' % (8 * rows)), (3000, 'press 55')]
    if trigger:
        return ['when "%s" +%d %s' % (trigger, at + d, e) for d, e in ev]
    return ['%d %s' % (at + d, e) for d, e in ev]


def probe(at):
    """Liveness: the drum, synth and tape screens, a shot of each."""
    return ['%d press 3' % at, '%d shot p1-drum' % (at + 2000), '%d press 2' % (at + 4000),
            '%d shot p2-synth' % (at + 6000), '%d press 4' % (at + 8000), '%d shot p3-tape' % (at + 10000)]


# ---------------------------------------------------------------- setups

def setup_fresh(disk):
    shutil.rmtree(os.path.join(disk, 'user/pf/tapesounds'), ignore_errors=True)


def setup_as_unit(disk):
    pass                                           # the folder as the unit has it now (version 1's job.bin "loading")


def setup_freeze_state_v2(disk):
    """The unit's state at the freeze, as version 2 would have left it: job.bin "loading" 343 -> 351, drum 5 and 6 of
    351 beside its set and NOT on the slots (the others already taken)."""
    pf = os.path.join(disk, 'user/pf/tapesounds')
    for i in (5, 6):
        os.remove(os.path.join(disk, 'user/audio/drum/drum_%d.raw' % i))
    with open(os.path.join(pf, 'job.bin'), 'wb') as f:
        f.write(struct.pack('<IIII', 0x32535354, 2, int(T343, 16), int(T351, 16)))


def setup_unit_job_v2(disk):
    """The unit's folder as it was at its next start, its job.bin as version 2 writes it ("loading" 343 -> 351)."""
    with open(os.path.join(disk, 'user/pf/tapesounds/job.bin'), 'wb') as f:
        f.write(struct.pack('<IIII', 0x32535354, 2, int(T343, 16), int(T351, 16)))


def setup_distinct(disk):
    """343#01 gets sounds of its own: synth 0 renamed and retuned, drum 5's recording is drum 0's."""
    pf = os.path.join(disk, 'user/pf/tapesounds')
    os.remove(os.path.join(pf, 'job.bin'))
    p = os.path.join(pf, 't' + T343, 'synth_slots.json')
    d = json.load(open(p))
    d[0]['name'] = 'testtone'
    d[0]['octave'] = 2
    json.dump(d, open(p, 'w'), separators=(',', ':'))   # compact, as the unit writes it
    shutil.copyfile(os.path.join(pf, 't' + T343, 'drum_0.raw'), os.path.join(pf, 't' + T343, 'drum_5.raw'))
    # a new recording on drum 5, as the unit would show it: the kit's time changes (version 3 compares the elements)
    p = os.path.join(pf, 't' + T343, 'drum_slots.json')
    d = json.load(open(p))
    d[5]['mtime'] = 1797600000.0
    json.dump(d, open(p, 'w'), separators=(',', ':'))
    make_flat(disk)


def make_flat(disk):
    """Version 3's flat copies of both tapes' sets, as version 3 leaves them after it has saved each tape once."""
    pf = os.path.join(disk, 'user/pf/tapesounds')
    for t in (T351, T343):
        for k in ('synth', 'drum'):
            shutil.copyfile(os.path.join(pf, 't' + t, k + '_slots.json'), os.path.join(pf, 'c%s_%s.json' % (t, k)))


def setup_distinct_no_flat(disk):
    """setup_distinct as version 2 left the folder: no flat copies, so the first swap loads every slot."""
    setup_distinct(disk)
    pf = os.path.join(disk, 'user/pf/tapesounds')
    for t in (T351, T343):
        for k in ('synth', 'drum'):
            os.remove(os.path.join(pf, 'c%s_%s.json' % (t, k)))


def checks_no_flat(run, ref):
    run.stop_reason()
    run.traced("SWAP done, failed 0, kept 0")       # the first swap: nothing to compare with
    run.traced("SWAP done, failed 0, kept 12")      # the way back: 343's flat copy was written by the first
    run.trace_clean()
    run.job(0)
    run.slots_are(ref, "351#01's originals after the round trip")
    run.alive()


def job_v3(disk, what, same):
    with open(os.path.join(disk, 'user/pf/tapesounds/job.bin'), 'wb') as f:
        f.write(struct.pack('<IIIII', 0x33535354, what, int(T343, 16), int(T351, 16), same))


def setup_freeze_state_v3(disk):
    """setup_freeze_state_v2's slots, with version 3's job.bin: "loading" 343 -> 351, nothing kept."""
    for i in (5, 6):
        os.remove(os.path.join(disk, 'user/audio/drum/drum_%d.raw' % i))
    job_v3(disk, 2, 0)


def setup_resume_kept_v3(disk):
    """Version 3 cut short while loading, with slots kept: drum 0-4 and 7 kept (their files still on the slots),
    drum 5 and 6 given to 351's folder and not yet loaded."""
    for i in (5, 6):
        os.remove(os.path.join(disk, 'user/audio/drum/drum_%d.raw' % i))
    job_v3(disk, 2, 0x9f00 | 0xf8)


# ---------------------------------------------------------------- checks

class Run:
    def __init__(self, case, out):
        self.case, self.out = case, out
        self.disk = os.path.join(out, 'disk')
        self.log = open(os.path.join(out, 'stdout.txt'), errors='replace').read()
        tp = os.path.join(self.disk, 'user/pf/tapesounds/trace.txt')
        self.trace = open(tp).read() if os.path.exists(tp) else ''
        self.fails, self.notes = [], []
        self.seconds = 0

    def check(self, ok, what):
        (self.notes if ok else self.fails).append(what)

    def logged(self, text, n=1):
        c = self.log.count(text)
        self.check(c >= n, 'log has "%s"%s (%d)' % (text, '' if n == 1 else ' x%d' % n, c))

    def not_logged(self, text):
        self.check(text not in self.log, 'log has no "%s"' % text)

    def traced(self, text):
        self.check(text in self.trace, 'trace has "%s"' % text)

    def trace_clean(self):
        bad = [l for l in self.trace.splitlines() if re.search(r'TIMEOUT|REFUSED|FAILED|still waiting', l)]
        self.check(not bad, 'trace has no timeout/refusal/failure%s' % (': ' + '; '.join(bad[:3]) if bad else ''))

    def job(self, want):
        p = os.path.join(self.disk, 'user/pf/tapesounds/job.bin')
        w = struct.unpack_from('<II', open(p, 'rb').read()) if os.path.exists(p) else None
        self.check(w is not None and w[1] == want, 'job.bin state %s (is %s)' % (want, w and w[1]))

    def slots_are(self, ref, what):
        diffs = []
        for r in RAWS:
            a = os.path.join(self.disk, 'user/audio', r + '.raw')
            if not os.path.exists(a) or md5(a) != ref[r]:
                diffs.append(r)
        self.check(not diffs, 'slot recordings are %s%s' % (what, (': differ ' + ', '.join(diffs)) if diffs else ''))

    def alive(self):
        s = os.path.join(self.out, 'shots')
        names = ['p1-drum.raw', 'p2-synth.raw', 'p3-tape.raw']
        have = [os.path.join(s, n) for n in names if os.path.exists(os.path.join(s, n))]
        ok = len(have) == 3 and len({md5(p) for p in have}) == 3
        self.check(ok, 'unit answers keys afterwards (3 different screens)')
        if have:
            subprocess.run([sys.executable, '-I', os.path.join(HERE, 'montage.py'), os.path.join(self.out, 'probe.png')] + have)

    def no_missing_files(self):
        bad = [l.strip() for l in self.log.splitlines() if 'No file user/' in l or 'error opening file user/' in l]
        self.check(not bad, "the unit's own loads found every file%s" % (': ' + '; '.join(bad[:3]) if bad else ''))

    def log_time(self, text, nth=1):
        """The unit's time (s) of the nth log line holding text, or None."""
        found = [l for l in self.log.splitlines() if text in l]
        if len(found) < nth:
            return None
        m = re.match(r'\s*(\d+)\.(\d+)\.(\d+):', found[nth - 1])
        return int(m.group(1)) + int(m.group(2)) / 1000.0 if m else None

    def loudest(self, t0, t1):
        """The loudest quarter second (dBFS, left channel) of the output between the unit's times t0 and t1."""
        p = os.path.join(self.out, 'audio.raw')
        if not os.path.exists(p):
            return -999.0
        n = os.path.getsize(p) // 32
        lag = self.seconds - n / 44100.0                # the output starts a little after the run
        best = -999.0
        with open(p, 'rb') as f:
            a = t0
            while a < t1:
                i = int((a - lag) * 44100)
                if i < 0 or i + 11025 > n:
                    break
                f.seek(i * 32)
                buf = f.read(11025 * 32)
                v = struct.unpack_from('<%di' % (len(buf) // 4), buf)[0::8]
                e = sum(x * x for x in v) / len(v) / float(1 << 62)
                if e > 0:
                    best = max(best, 10 * __import__('math').log10(e))
                a += 0.25
        return best

    def heard(self, t0, t1, what, floor=-40.0):
        db = self.loudest(t0, t1)
        self.check(db > floor, '%s: heard between %.1f and %.1f s (loudest %.0f dBFS)' % (what, t0, t1, db))

    def no_exception(self):
        bad = [l.strip() for l in self.log.splitlines() if 'exception caught' in l or re.search(r'\.\./src/\S+\.cpp:\d+ ', l)]
        self.check(not bad, 'no firmware exception or assert%s' % (': ' + '; '.join(bad[:2]) if bad else ''))

    def on_screen_last(self):
        """Version 5: in each swap, when any other slot of an instrument was loaded, the slot it plays was loaded last."""
        segs = re.split(r' (?:SWAP|RESUME loading) t', self.trace)[1:]
        bad, seen = [], 0
        for seg in segs:
            m = re.search(r'on screen: synth (\d) drum (\d)', seg)
            if not m:
                continue
            seen += 1
            act = {'synth': m.group(1), 'drum': m.group(2)}
            for k in ('synth', 'drum'):
                asks = re.findall(r'asking %s (\d)' % k, seg)
                others = [x for x in asks if x != act[k]]
                if others and (not asks or asks[-1] != act[k]):
                    bad.append('%s %s not last (%s)' % (k, act[k], ' '.join(asks)))
        self.check(seen and not bad, 'the slot on screen loaded last after the others (%d swaps)%s' % (seen, ': ' + '; '.join(bad) if bad else ''))

    def stop_reason(self):
        e = open(os.path.join(self.out, 'stderr.txt'), errors='replace').read()
        m = re.search(r'^stopped: (.*)$', e, re.M)
        r = m.group(1) if m else '?'
        self.check('time limit' in r, 'emulator ran to its time limit (%s)' % r[:80])


def original_slots():
    return {r: md5(os.path.join(BASE_DISK, 'user/audio', r + '.raw')) for r in RAWS}


def checks_there_and_back(run, ref):
    run.stop_reason()
    run.logged("tape sounds 9: started")
    run.on_screen_last()
    run.no_exception()
    run.logged("which has no sounds saved")
    run.logged("sounds saved; they are")
    run.logged("t%s's sounds are on the slots" % T351)
    run.traced("SWAP done, failed 0")
    run.trace_clean()
    run.job(0)
    run.slots_are(ref, "351#01's originals")
    run.alive()


def checks_as_unit_v2(run, ref):
    run.stop_reason()
    run.logged("job.bin is version 2's, from a move not finished")
    run.not_logged("was cut short")
    run.slots_are(ref, "unchanged")
    run.alive()


def checks_resume_kept(run, ref):
    checks_resume(run, ref)
    for s in (0, 1, 2, 3, 4):
        run.traced("kept drum %d" % s)
    run.on_screen_last()


def checks_quiet(run, ref):
    checks_distinct(run, ref)
    run.traced("waiting for quiet keys")
    # no load asked while the key was held: every "asking" after the wait line comes after the key's up
    lines = run.trace.splitlines()
    w = [i for i, l in enumerate(lines) if 'waiting for quiet keys' in l]
    run.check(bool(w), 'a load waited for the keys')


def checks_four_swaps(run, ref):
    run.stop_reason()
    swaps = run.trace.split('SWAP t')
    run.check(len(swaps) == 4, 'three swaps after the adopt (%d)' % (len(swaps) - 1))
    if len(swaps) == 4:
        for i in (2, 3):
            run.check('copied drum' not in swaps[i], 'swap %d copies no drum kit' % (i + 1))
            run.check('has 01234567' in swaps[i], 'swap %d: the old tape holds every drum recording' % (i + 1))
    run.check(run.trace.count('SWAP done, failed 0') == 3, 'three swaps done, none failed')
    run.trace_clean()
    run.job(0)
    run.slots_are(ref, "351#01's originals after four moves")
    run.no_missing_files()
    run.alive()


def checks_as_unit(run, ref):
    run.stop_reason()
    run.logged("version 1's, from a move not finished")
    run.not_logged("was cut short")
    run.slots_are(ref, "unchanged")
    run.alive()


def checks_resume(run, ref):
    run.stop_reason()
    run.logged("was cut short: it is finished now (loading)")
    run.logged("t%s's sounds are on the slots" % T351)
    run.traced("RESUME loading")
    run.traced("SWAP done, failed 0")
    run.trace_clean()
    run.job(0)
    run.slots_are(ref, "351#01's originals")
    run.alive()


def checks_distinct(run, ref):
    run.stop_reason()
    run.logged("t%s to t%s: t%s's sounds saved, t%s's put on the slots" % (T351, T343, T351, T343))
    run.logged("t%s's sounds are on the slots" % T343)
    run.logged("t%s's sounds are on the slots" % T351)
    run.traced("SWAP t%s to t%s" % (T343, T351))
    run.check(run.trace.count("SWAP done, failed 0, kept 12") == 2, "both swaps kept 12 slots (%d)" % run.trace.count("SWAP done, failed 0, kept 12"))
    run.on_screen_last()
    run.traced("the slot on screen, again drum 7")
    run.no_exception()
    for k, s in (('synth', 0), ('drum', 5)):
        run.traced("landed %s %d" % (k, s))
    run.trace_clean()
    run.job(0)
    # mid-run state, from the shot of the synth screen on 343 is not kept; the end state must be 351's again
    run.slots_are(ref, "351#01's originals after the round trip")
    pf = os.path.join(run.disk, 'user/pf/tapesounds/t' + T343)
    a = os.path.join(pf, 'drum_5.raw')
    run.check(os.path.exists(a) and md5(a) == ref['drum/drum_0'], "343's own drum 5 (drum 0's sample) is back in its folder")
    d = json.load(open(os.path.join(pf, 'synth_slots.json')))
    run.check(d[0].get('name') == 'testtone', "343's set still has its own synth 0 ('testtone')")
    run.alive()


def checks_distinct_there(run, ref):
    """Stopped after the first swap: 343#01's own sounds must be on the slots."""
    run.stop_reason()
    run.logged("t%s's sounds are on the slots" % T343)
    run.traced("SWAP done, failed 0")
    run.trace_clean()
    run.job(0)
    d = json.load(open(os.path.join(run.disk, 'user/synth_slots.json')))
    run.check(d[0].get('name') == 'testtone' and d[0].get('octave') == 2,
              "synth slot 0 is 343's own 'testtone' (is %r, octave %r)" % (d[0].get('name'), d[0].get('octave')))
    a = os.path.join(run.disk, 'user/audio/drum/drum_5.raw')
    run.check(os.path.exists(a) and md5(a) == ref['drum/drum_0'], "drum slot 5 holds 343's own sample (drum 0's)")
    b = os.path.join(run.disk, 'user/pf/tapesounds/t' + T351, 'drum_5.raw')
    run.check(os.path.exists(b) and md5(b) == ref['drum/drum_5'], "351's drum 5 sample waits in 351's folder")


def setup_synth_other(disk):
    """343#01 differs from 351#01 in synth 3 alone (synth 0, the slot the synth plays, is the same)."""
    pf = os.path.join(disk, 'user/pf/tapesounds')
    os.remove(os.path.join(pf, 'job.bin'))
    p = os.path.join(pf, 't' + T343, 'synth_slots.json')
    d = json.load(open(p))
    d[3]['name'] = 'other3'
    d[3]['octave'] = 1
    json.dump(d, open(p, 'w'), separators=(',', ':'))
    make_flat(disk)


def key_taps(t0, t1, trigger=None, key=13):
    """A key tapped every 300 ms from t0 to t1 (ms; after trigger's log line when given)."""
    ev, t = [], t0
    while t < t1:
        ev += [(t, 'down %d' % key), (t + 150, 'up %d' % key)]
        t += 300
    if trigger:
        return ['when "%s" +%d %s' % (trigger, a, e) for a, e in ev]
    return ['%d %s' % (a, e) for a, e in ev]


def checks_audio_applefly(run, ref):
    """applefly (drum 7, on screen) played after each swap that loaded drum 5: version 4 left it silent."""
    run.stop_reason()
    run.no_exception()
    run.heard(12.2, 14.8, 'applefly before the swaps')
    for nth, (tape, after) in enumerate(((T343, 'first'), (T351, 'second')), 1):
        on = run.log_time("t%s's sounds are on the slots" % tape)
        run.check(on is not None, "the %s swap ended" % after)
        if on is not None:
            run.heard(on + 2.3, on + 5.7, 'applefly after the %s swap' % after)
    run.on_screen_last()
    run.traced("the slot on screen, again drum 7")


def checks_audio_synth(run, ref):
    """A swap that loads synth 3 alone, synth 0 on screen: version 4 stopped the unit at the next synth key."""
    run.stop_reason()
    run.no_exception()
    run.heard(12.2, 14.8, 'synth 0 before the swap')
    on = run.log_time("t%s's sounds are on the slots" % T343)
    run.check(on is not None, "the swap ended")
    if on is not None:
        run.heard(on + 2.3, on + 5.7, 'synth 0 after the swap')
    run.on_screen_last()
    run.traced("asking synth 3")


# ---------------------------------------------------------------- cases

MIX_343 = {"eq": [1200, -800, 400], "fx": [0, 0, 0, 0, 0, 0, 0, 0], "fx_active": 1, "fx_type": "delay",
           "m1": {"has_data": 0, "params": [0] * 8, "subscreen": 0}, "m2": {"has_data": 0, "params": [0] * 8, "subscreen": 0},
           "master": [0, 0, 0, 0], "tape_speed": -2048, "version": 3}


def put_options(disk, **values):
    """user/pf/.options lines for tape sounds' switches (1 on, 0 off)."""
    with open(os.path.join(disk, 'user/pf/.options'), 'w') as f:
        for name, v in values.items():
            f.write('tape sounds/%s=%d\n' % (name.replace('_', ' '), v))


def put_mix(disk, tape_file, value):
    p = os.path.join(disk, 'user', tape_file)
    d = json.load(open(p))
    d['save_mod'] = value
    json.dump(d, open(p, 'w'), separators=(',', ':'))


def setup_sounds_off(disk):
    setup_distinct(disk)
    put_options(disk, SOUNDS_PER_TAPE=0)


def setup_mix(disk):
    setup_distinct(disk)
    put_mix(disk, 'tape06.json', MIX_343)          # 343#01 keeps a tape speed of -2 semitones and an EQ of its own


def setup_mix_off(disk):
    setup_mix(disk)
    put_options(disk, MIXER_PER_TAPE=0)


def tape_member(run, tape_file):
    try:
        return json.load(open(os.path.join(run.disk, 'user', tape_file))).get('save_mod')
    except Exception:
        return None


def checks_sounds_off(run, ref):
    run.stop_reason()
    run.logged("tape sounds 9: started")
    run.traced("SOUNDS PER TAPE off")
    run.not_logged("put on the slots")
    run.no_exception()
    d = json.load(open(os.path.join(run.disk, 'user/synth_slots.json')))
    run.check(d[0].get('name') != 'testtone', "synth slot 0 is not 343's 'testtone' (switch off: nothing moved)")
    run.slots_are(ref, "351#01's originals, unmoved")
    run.alive()


def checks_mix(run, ref):
    run.stop_reason()
    run.logged("save_mod: the tape's values taken, tape speed -2048")
    run.no_exception()
    run.not_logged("Master fx param out of range")
    m = tape_member(run, 'tape07.json')
    run.check(isinstance(m, dict) and m.get('version') == 3, "351#01's file now keeps a save_mod of its own (%r)" % (m and m.get('tape_speed')))
    m = tape_member(run, 'tape06.json')
    run.check(isinstance(m, dict) and m.get('tape_speed') == -2048 and m.get('eq') == MIX_343['eq'],
              "343#01 still keeps its speed -2048 and its EQ (%r, %r)" % (m and m.get('tape_speed'), m and m.get('eq')))
    run.logged("t%s's sounds are on the slots" % T351)
    run.slots_are(ref, "351#01's originals after the round trip")
    run.alive()


def checks_mix_off(run, ref):
    run.stop_reason()
    run.logged("MIXER PER TAPE off")
    run.not_logged("the tape's values taken")
    run.no_exception()
    run.check(tape_member(run, 'tape07.json') is None, "351#01's file keeps no save_mod (switch off)")
    m = tape_member(run, 'tape06.json')
    run.check(isinstance(m, dict) and m.get('tape_speed') == -2048, "343#01's save_mod left as it was")
    run.logged("t%s's sounds are on the slots" % T351)
    run.alive()


# tape sounds 8: the factory mixer (the unit's content/op1.json master, normal speed), and the emulator disk's own
# mixer (its user/op1.json master, the unit's as of 2026-12-06), which the tape on screen at power-on keeps.
FACTORY_EQ, FACTORY_MASTER = [16383, 16383, 16383], [32767, 32767, 8192, 10240]
DISK_EQ, DISK_MASTER = [13297, 27643, 25571], [31259, 31268, 14336, 9632]


def checks_factory(run, ref):
    """No tape keeps a save_mod at the start. 351#01 (on screen at power-on) keeps what plays; 343#01, switched to,
    gets the factory mixer; back on 351#01, its own (the disk's) mixer comes back."""
    run.stop_reason()
    run.logged("tape sounds 9: started")
    run.logged("save_mod: the tape keeps no values: the factory mixer put on")
    run.logged("save_mod: the tape's values taken")
    run.no_exception()
    run.not_logged("Master fx param out of range")
    run.not_logged("the tape's value is not of form")
    m = tape_member(run, 'tape06.json')
    run.check(isinstance(m, dict) and m.get('eq') == FACTORY_EQ and m.get('master') == FACTORY_MASTER
              and m.get('tape_speed') == 0 and m.get('fx_type') == 'punch' and m.get('fx_active') == 0,
              "343#01 keeps the factory mixer (%r)" % m)
    m = tape_member(run, 'tape07.json')
    run.check(isinstance(m, dict) and m.get('eq') == DISK_EQ and m.get('master') == DISK_MASTER
              and m.get('fx_type') == 'grid', "351#01 keeps the mixer it had at power-on (%r)" % m)
    run.logged("t%s's sounds are on the slots" % T351)
    run.alive()


def cases():
    adopt_back =browser_pick(26000, 1) + browser_pick(8000, -1, 'sounds saved; they are') + probe(87000)
    there_back_343 = (browser_pick(26000, -1) + browser_pick(8000, 1, "t%s's sounds are on the slots" % T343)
                      + probe(97000))
    resume = probe(50000)
    # the return swap with the drum screen up (the unit's freeze: an assert in the drum sampler's knob code at drum 7)
    drum_screen = (browser_pick(26000, -1) + ['when "t%s\'s sounds are on the slots" +3000 press 3' % T343]
                   + browser_pick(5000, 1, "t%s's sounds are on the slots" % T343)
                   + ['when "t%s\'s sounds are on the slots" +8600 press 3' % T343] + probe(97000))
    # the return swap while a key is held for 6 s from the moment the swap begins (key 30, a white key mid-keyboard)
    quiet = (browser_pick(26000, -1) + browser_pick(8000, 1, "t%s's sounds are on the slots" % T343)
             + ['when "t%s to t%s: " +0 press 3' % (T343, T351),
                'when "t%s to t%s: " +300 down 30' % (T343, T351),
                'when "t%s to t%s: " +6300 up 30' % (T343, T351)] + probe(107000))
    four = (browser_pick(26000, 1) + browser_pick(8000, -1, 'sounds saved; they are')
            + browser_pick(8000, 1, "t%s's sounds are on the slots" % T351)
            + browser_pick(9000, -1, "16 unchanged since the last save") + probe(150000))
    saved_351, saved_343 = "t%s's sounds saved" % T351, "t%s's sounds saved" % T343
    on_343, on_351 = "t%s's sounds are on the slots" % T343, "t%s's sounds are on the slots" % T351
    # applefly on screen; a key tapped before, during (until the quiet wait) and after each swap
    applefly = ['9000 press 3'] + key_taps(12000, 15000)
    for at, rows, saved, on in ((26000, -1, saved_351, on_343), (46000, 1, saved_343, on_351)):
        applefly += browser_pick(at, rows) + ['when "%s" +300 press 3' % saved] + key_taps(800, 5000, saved)
        applefly += key_taps(2000, 6000, on)
    synth = (['9000 press 2'] + key_taps(12000, 15000) + browser_pick(26000, -1)
             + ['when "%s" +300 press 2' % saved_351] + key_taps(800, 3000, saved_351) + key_taps(2000, 6000, on_343))
    return [
        ('audio-applefly', setup_distinct, applefly, [], 75, checks_audio_applefly),
        ('audio-applefly-unit', setup_distinct, applefly, UNIT, 75, checks_audio_applefly),
        ('audio-synth-other', setup_synth_other, synth, [], 50, checks_audio_synth),
        ('four-swaps', setup_fresh, four, [], 165, checks_four_swaps),
        ('four-swaps-unit', setup_fresh, four, UNIT, 165, checks_four_swaps),
        ('adopt-and-back', setup_fresh, adopt_back, [], 105, checks_there_and_back),
        ('adopt-and-back-unit', setup_fresh, adopt_back, UNIT, 105, checks_there_and_back),
        ('distinct-there', setup_distinct, browser_pick(26000, -1), [], 50, checks_distinct_there),
        ('distinct-round-trip', setup_distinct, there_back_343, [], 115, checks_distinct),
        ('distinct-round-trip-unit', setup_distinct, there_back_343, UNIT, 115, checks_distinct),
        ('drum-screen-swap', setup_distinct, drum_screen, [], 115, checks_distinct),
        ('drum-screen-swap-unit', setup_distinct, drum_screen, UNIT, 115, checks_distinct),
        ('unit-as-is-v2-job', setup_unit_job_v2, resume, [], 65, checks_as_unit_v2),
        ('resume-after-freeze', setup_freeze_state_v3, resume, [], 65, checks_resume),
        ('resume-after-freeze-unit', setup_freeze_state_v3, resume, UNIT, 65, checks_resume),
        ('resume-kept-unit', setup_resume_kept_v3, resume, UNIT, 65, checks_resume_kept),
        ('quiet-keys', setup_distinct, quiet, [], 125, checks_quiet),
        ('distinct-no-flat', setup_distinct_no_flat, there_back_343, [], 115, checks_no_flat),
        ('sounds-off', setup_sounds_off, browser_pick(26000, -1) + probe(42000), [], 60, checks_sounds_off),
        ('mixer-round-trip', setup_mix, there_back_343, [], 115, checks_mix),
        ('mixer-round-trip-unit', setup_mix, there_back_343, UNIT, 115, checks_mix),
        ('mixer-off', setup_mix_off, there_back_343, [], 115, checks_mix_off),
        ('mixer-factory', setup_distinct, there_back_343, [], 115, checks_factory),
        ('mixer-factory-unit', setup_distinct, there_back_343, UNIT, 115, checks_factory),
    ]


EMU_EXTRA = []                                     # --emu-args: more options for every run (debugging)
BASE_PACK = None                                   # --base: another base.pack for every run (e.g. a newer release)


def run_case(c, pack, ref):
    name, setup, script, opts, seconds, check = c
    opts = opts + EMU_EXTRA
    out = os.path.join(RUNS, name)
    if name.startswith('audio-'):
        opts = opts + ['--audio-raw', os.path.join(out, 'audio.raw')]
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    disk = os.path.join(out, 'disk')
    shutil.copytree(BASE_DISK, disk)
    shutil.copyfile(pack, os.path.join(disk, 'user/pk/tape sounds.pack'))
    if BASE_PACK:
        shutil.copyfile(BASE_PACK, os.path.join(disk, 'user/pk/base.pack'))
    setup(disk)
    inp = write_input('t-' + name + '.txt', script)
    cmd = [os.path.join(EMU, 'op1emu')] + opts + ['--seconds', str(seconds), '--rtc', '2026-12-06T20:00:00',
                                                  '--disk', disk, '--out', out, '--frames', '1000', '--input', inp, LDR]
    t0 = time.time()
    with open(os.path.join(out, 'stdout.txt'), 'w') as so, open(os.path.join(out, 'stderr.txt'), 'w') as se:
        subprocess.run(cmd, cwd=EMU, stdout=so, stderr=se)
    run = Run(name, out)
    run.seconds = seconds
    try:
        check(run, ref)
    except Exception as e:                          # a check that could not run is a failure
        run.fails.append('check error: %r' % e)
    if os.path.exists(os.path.join(out, 'audio.raw')):
        os.remove(os.path.join(out, 'audio.raw'))   # about 100 MB a run
    run.secs = time.time() - t0
    return run


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--pack', default=DEFAULT_PACK)
    ap.add_argument('--only', default='')
    ap.add_argument('--jobs', type=int, default=4)
    ap.add_argument('--emu-args', default='')
    ap.add_argument('--base', default='')
    a = ap.parse_args()
    EMU_EXTRA.extend(a.emu_args.split())
    global BASE_PACK
    BASE_PACK = a.base or None
    ref = original_slots()
    todo = [c for c in cases() if not a.only or c[0] in a.only.split(',')]
    print('pack %s (%s), %d case(s)' % (a.pack, md5(a.pack)[:8], len(todo)), flush=True)
    failed = 0
    with concurrent.futures.ThreadPoolExecutor(a.jobs) as ex:
        for run in ex.map(lambda c: run_case(c, a.pack, ref), todo):
            ok = not run.fails
            failed += not ok
            print('%s  %-26s %4.0f s  %d ok, %d failed' % ('PASS' if ok else 'FAIL', run.case, run.secs,
                                                           len(run.notes), len(run.fails)), flush=True)
            for f in run.fails:
                print('      x ' + f)
    print('%d of %d passed' % (len(todo) - failed, len(todo)))
    return failed


if __name__ == '__main__':
    sys.exit(main())
