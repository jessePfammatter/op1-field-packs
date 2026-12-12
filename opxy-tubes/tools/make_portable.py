"""make_portable.py: the OP-1 tubes core (dcore.h, dweights.h) as plain C++ for an Open-XY extension.

Open-XY extensions may not hold conditional compilation or assembly, so this keeps only the C branch of each
`#ifdef __bfin__` / `#if defined(__bfin__) ...` block and turns DX_SKIP into a constant. The arithmetic is untouched:
the OP-1's C path is bit-exact with its assembly (its self-test), so the OP-XY plays what the OP-1 plays.

    python3 make_portable.py SRC_DIR OUT_DIR      # SRC_DIR = the OP-1 tubes pack's source (dcore.h, dweights.h)
"""
import pathlib, re, shutil, sys

src, out = map(pathlib.Path, sys.argv[1:3])
out.mkdir(parents=True, exist_ok=True)
text = (src / 'dcore.h').read_text()

# DX_SKIP: a constant, 0 (nothing left out).
text, n = re.subn(r'#ifndef DX_SKIP\n#define DX_SKIP 0[^\n]*\n#endif\n', 'enum { DX_SKIP = 0 };\n', text)
assert n == 1, 'DX_SKIP block not found'

# The Mac test build's clip counters (DX_CLIPS): left out, dsatc a plain dsat16.
text, n = re.subn(r'#ifdef DX_CLIPS\n[^#]*#else\n#define dsatc\(k, v\) dsat16\(v\)\n#endif\n',
                  'static inline int dsatc(int, int v) { return dsat16(v); }\n', text)
assert n == 1, 'dsatc block not found'
text, n = re.subn(r'#ifdef DX_CLIPS\n[^#]*#endif\n', '', text)
assert n == 1, 'dmost clip count not found'

# Every platform block: keep what follows #else.
pattern = re.compile(r'^#if(?:def __bfin__| defined\(__bfin__\)[^\n]*)\n(.*?)^#else[^\n]*\n(.*?)^#endif[^\n]*\n', re.S | re.M)
text, n = pattern.subn(lambda m: m.group(2), text)
assert n == 2, f'expected 2 platform blocks, found {n}'

header = ('// dcore_xy.h: written by tools/make_portable.py from the OP-1 tubes pack\'s dcore.h; do not edit by hand.\n'
          '// Only the C branches are kept (Open-XY extensions hold no assembly or #if); the arithmetic is the same.\n')
text = header + text
for bad in (r'^\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b', r'\b(__bfin__|__asm__|asm)\b'):
    code = re.sub(r'/\*.*?\*/|//[^\n]*', '', text, flags=re.S)
    assert not re.search(bad, code, re.M), f'still holds {bad}'
(out / 'dcore_xy.h').write_text(text)
shutil.copyfile(src / 'dweights.h', out / 'dweights.h')
print('wrote', out / 'dcore_xy.h', 'and dweights.h')
