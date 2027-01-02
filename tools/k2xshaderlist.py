"""k2xshaderlist.py LIST.k2x PROGRAMS.bin OUT.k2x PIPELINES.bin [..]: our longer list of the pipelines the launcher prepares (work item first-time-shaders).
LIST: upstream's (runtime/game/shaders/pipelines.k2x), kept as it is, in front. PIPELINES.bin: what sessions of ours have gathered (userdata/gpu of the PC and of the Deck). PROGRAMS.bin: game/shaders of the same copy of the game.
Programs are named by checksum only, nothing of the game goes into OUT. In kb; copies lie in <captures>/shaders. Made 2027-01-02.

Why not tools/shaders/pipeline_list.py --add: a key begins with two numbers that the session gave its programs (vprog, fprog), and it compares them, too, so the same pipeline of another session counts as new.
Here they are left out of the comparison, and a new entry gets numbers that no session gives: prepare.py takes an entry for known when the whole key is there already."""
import collections, hashlib, struct, sys
RECORD = 0x324B505A; h16 = lambda b: hashlib.sha256(b).digest()[:16]
def programs(path):
    sys.argv, keep = ['x', '', path, ''], sys.argv
    src = open(__import__('os').path.join(__import__('os').path.dirname(__file__), '..', '..', 'K2XPC-line', 'tools', 'shaders', 'pipeline_list.py'), encoding='utf-8').read().rsplit('\nmain()', 1)[0]; g = {}; exec(compile(src, 'pipeline_list.py', 'exec'), g); sys.argv = keep; return g['pack_programs'](path)
base, progs, out, *bins = sys.argv[1:]; d = open(base, 'rb').read(); v, n = struct.unpack_from('<II', d, 4); ks = v & 0xFFFF; size = 36 + ks; assert d[:4] == b'K2PL' and len(d) == 12 + n * size
recs = [d[12 + i * size:12 + (i + 1) * size] for i in range(n)]; same = lambda flags, a, b, key: (flags, a, b, key[8:]); seen = {same(x[:4], x[4:20], x[20:36], x[36:]) for x in recs}; vp, fp = programs(progs); print('%d in the list, %d different' % (n, len(seen)))
for path in bins:
    p = open(path, 'rb').read(); assert struct.unpack_from('<I', p, 0)[0] == v, path + ': another version of the key'; at = 4; new = other = total = 0; kinds = collections.Counter()
    while at + 20 + ks <= len(p):
        h = struct.unpack_from('<5I', p, at)
        if h[0] != RECORD: at += 1; continue
        key = p[at + 20:at + 20 + ks]; c = at + 20 + ks; a, b = h16(p[c:c + h[1]]), h16(p[c + h[1]:c + h[1] + h[2]]); at = c + h[1] + h[2] + (h[3] & 0xFFFF) * 2; total += 1; s = same(struct.pack('<I', h[3]), a, b, key)
        if s in seen: continue
        if a not in vp or b not in fp or not h[3] >> 31: other += 1; continue
        seen.add(s); new += 1; recs.append(struct.pack('<I', h[3]) + a + b + struct.pack('<II', 0x40000000 + len(recs), 0x40000000 + len(recs)) + key[8:])
    print('%s: %d gathered, %d new, %d not from the game\'s files (left out)' % (path, total, new, other))
open(out, 'wb').write(b'K2PL' + struct.pack('<II', v, len(recs)) + b''.join(recs)); print('%s: %d pipelines' % (out, len(recs)))
