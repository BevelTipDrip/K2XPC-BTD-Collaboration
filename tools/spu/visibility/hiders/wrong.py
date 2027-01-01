# each of these made wrong on purpose: do the changed runs notice, and does the tape?
import subprocess, os, re, sys
S = '<scratch>'; good = open(S + '/src/fuzz/visibility.cpp', encoding='utf-8').read(); sh = r'C:\Program Files\Git\bin\bash.exe'
W = [('sun: partly before the view', '(walk.sun ? some & 1 : 0)', '0'), ('portal without corners', '(corners <= 0 || hiders->hide(', '(hiders->hide('), ('parts of the tree', 'near_)) return;', 'near_)) {}'), ('portals', 'if (hiders && (corners <= 0 || hiders->hide(l.at + points, (u32)corners))) continue;', ''),
 ('how large', 'number(0.00999999978f), spu::fm(spu::fm(spu::fm(', 'number(0.0120000000f), spu::fm(spu::fm(spu::fm('), ('behind one before it', 'if (all.hide(d.at + at, corners)) continue;', ''), ('nearest first', 'd.to(p + (back ? 0x1C : 0x18)), depth + 1);', 'd.to(p + (back ? 0x18 : 0x1C)), depth + 1);'), ('nothing of the view there', 'if (d.odd || !over(walk.sine, back ? spu::fneg(slope) : slope)) return;', 'if (d.odd) return;'),
 ('a piece in several places', 'if (!(known[k / 64] >> (k & 63) & 1))', 'if (true)'), ('the eye at its middle', 'number(0.0999999940f)', 'number(0.2f)'), ('beside the view', 'if (out[0] | out[1] | (walk', 'if (0 | (walk'), ('from the eye only', ' && !w(block + 0xE4)) { if (!hides', ') { if (!hides'), ('the number of pieces', 'const u32 most = std::min(pieces_, Hiders::MOST);', 'const u32 most = Hiders::MOST;'), ('above 400', '(s32)pieces_ > 1024', '(s32)pieces_ > 1025'),
 ('boxes', ' if (hiders.n && hiders.hide(box)) continue; /* (last', ' /* (last'), ('lamps', '{ if (hiders.n && hiders.hide(box)) continue; u8 b[16];', '{ u8 b[16];')]
os.makedirs(S + '/src/wrong', exist_ok=True)
for f in ('job_tapes.cpp', 'spurs.cpp'): open(S + '/src/wrong/' + f, 'w', encoding='utf-8', newline='\n').write(open(S + '/src/fuzz/' + f, encoding='utf-8').read())
if len(sys.argv) > 1: W = [x for x in W if any(a in x[0] for a in sys.argv[1:])]
for name, a, b in W:
    assert good.count(a) == 1, (name, good.count(a)); open(S + '/src/wrong/visibility.cpp', 'w', encoding='utf-8', newline='\n').write(good.replace(a, b))
    m = subprocess.run([sh, S + '/mk.sh', 'wrong'], capture_output=True, text=True).stdout
    if 'link 0' not in m: print(name, m[:500]); continue
    o = subprocess.run([sh, S + '/run.sh', 'wrong', 'blood-visibility', 'KZ_VISIBLE=0', 'KZ_ROUNDS=1', 'TAPE_FUZZ=8', 'FZ_WHAT=0x7bff'], capture_output=True, text=True).stdout; t = subprocess.run([sh, S + '/run.sh', 'wrong', 'blood-visibility', 'KZ_ROUNDS=1'], capture_output=True, text=True).stdout
    r = re.search(r'(\d+) runs, (\d+) different', o); q = re.search(r'(\d+) of 300', t); print('%-32s changed: %s of %s differ; tape: %s of 300 right' % (name, r and r[2], r and r[1], q and q[1]), flush=True)
