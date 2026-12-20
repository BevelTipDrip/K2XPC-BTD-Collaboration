"""Proves that the test can fail: breaks one thing at a time in a copy of the recompiler or its headers and expects run.sh to notice.

usage: mutate.py            run tests/ppu/run.sh once before, its cases are reused
"""
import os
import shutil
import subprocess
import sys

OPS, EMIT = 'include/kz/ppu_ops.h', 'ppurecomp/emit.cpp'
MUTATIONS = [
    (OPS, 'c.xer_ca = s < 0 && ((u32)s & ((1u << n) - 1))', 'c.xer_ca = s < 0'),
    (OPS, 'return n > 31 ? 0 : (u32)((u32)a << n)', 'return n > 32 ? 0 : (u32)((u32)a << (n & 31))'),
    (OPS, 'c.xer_ca = (t < a) | (r < t)', 'c.xer_ca = (t < a)'),
    (OPS, 'c.cr[f * 4 + 3] = a != a || b != b', 'c.cr[f * 4 + 3] = 0'),
    (OPS, 'if (f != f) [[unlikely]] return', 'if (false) return'),
    (OPS, '(u & 0x1FFFFFFF) == 0x10000000 || below_single(u)', 'false'),
    (OPS, 'u32 n = ea & 15; for', 'u32 n = ea & 14; for'),
    (OPS, '_mm_set1_epi8((char)(31 - (ea & 15)))', '_mm_set1_epi8((char)(30 - (ea & 15)))'),
    (OPS, 'return _mm_and_si128(r, vi(_mm_cmpord_ps(x, x)));', 'return r;'),
    (OPS, 'c.cr[26] = k == 0;', 'c.cr[26] = k != 0xFFFF;'),
    (OPS, 'c.res_addr == ea && ea', 'ea'),
    (OPS, '<< (24 - 8 * (i & 3));\n    }', '<< (8 * (i & 3));\n    }'),
    (EMIT, 'mb <= me ? a & b : a | b', 'a & b'),
    (EMIT, 'case 3: e = "(" + A + " & ~" + mask64(m, 63 - sh)', 'case 3: e = "(" + A + " & ~" + mask64(m, 63)'),
    (EMIT, 'bo & 2 ? "ctx.ctr == 0" : "ctx.ctr != 0"', 'bo & 2 ? "ctx.ctr != 0" : "ctx.ctr == 0"'),
    (EMIT, 'bo & 8 ? "ctx.cr[%u]" : "!ctx.cr[%u]"', 'bo & 4 ? "ctx.cr[%u]" : "!ctx.cr[%u]"'),
    (EMIT, 'if (lk) pre += F("ctx.lr = 0x%X; ", cur + 4);', 'if (lk) pre += F("ctx.lr = 0x%X; ", cur);'),
    (EMIT, 'case 24: return logic("|", ui);', 'case 24: return logic("|", (u32)si);'),
    (EMIT, 'B.c_str(), 16 - (c & 15)', 'B.c_str(), c & 15'),
    (EMIT, '(w & 4 ? "-" : "")', '(w & 2 ? "-" : "")'),
    (EMIT, 'auto upd = [&](const S& x) { return "{ u32 ea = " + ea + "; " + x + " " + A + " = ea; }"; };', 'auto upd = [&](const S& x) { return "{ u32 ea = " + ea + "; " + x + " }"; };'),
    (EMIT, '{12,"_mm_unpackhi_epi8"}', '{12,"_mm_unpacklo_epi8"}'),
]

root = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
work = os.path.join(root, 'build/tests/mutate')
shutil.rmtree(work, ignore_errors=True)
os.makedirs(work + '/w')
for f in ('snippets.txt', 'cases.bin', 'part00', 'part01', 'part02', 'part03'):
    shutil.copy(os.path.join(root, 'build/tests/ppu', f), work + '/w')
env = dict(os.environ, TOOL='build/tests/mutate/ppurecomp', INC='build/tests/mutate/include', WORK='build/tests/mutate/w', REUSE='1')
missed = 0
for file, old, new in MUTATIONS:
    for src, dst in (('tools/ppurecomp', 'ppurecomp'), ('runtime/include', 'include')):
        shutil.rmtree(f'{work}/{dst}', ignore_errors=True)
        shutil.copytree(os.path.join(root, src), f'{work}/{dst}')
    text = open(f'{work}/{file}').read()
    assert text.count(old) >= 1, 'stale mutation: ' + old
    open(f'{work}/{file}', 'w', newline='\n').write(text.replace(old, new))
    r = subprocess.run(['sh', 'tests/ppu/run.sh'], cwd=root, env=env, capture_output=True, text=True)
    forms = [x.split(':')[0] for x in r.stdout.splitlines() if x.endswith(' mismatches')]
    ran = r.stdout.strip().splitlines()[-1:] or ['']
    ok = r.returncode != 0 and ran[0].startswith('ran ')     # a build error does not count
    missed += not ok
    print('caught' if ok else 'MISSED', '|', new.strip()[:70], '|', ', '.join(forms)[:110] or (r.stdout + r.stderr)[-300:], flush=True)
print(f'{len(MUTATIONS) - missed} of {len(MUTATIONS)} caught')
sys.exit(missed != 0)
