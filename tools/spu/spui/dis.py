import sys, struct; sys.path.insert(0, r'<workspace>/spu-work/sound/tools/spurecomp'); sys.dont_write_bytecode = True
from spu_isa import *
def load(dump, cnt):
    ls = open(dump, 'rb').read()[:0x40000]; c = {}
    for l in open(cnt): a, n, j = l.split(); c[int(a, 16)] = (int(n), int(j))
    return ls, c
def blocks(ls, c):
    out = []; cur = None
    for a in sorted(c):
        n = c[a][0]
        if cur and cur[1] == a and cur[2] == n: cur[1] = a + 4
        else:
            cur = [a, a + 4, n, c[a][1]]; out.append(cur)
    return out
if __name__ == '__main__':
    ls, c = load(sys.argv[1], sys.argv[2]); m = sys.argv[3]
    if m == 'hot':
        tot = sum(n for n, j in c.values()); b = [x for x in blocks(ls, c)]
        for x in sorted(b, key=lambda x: -(x[1] - x[0]) // 4 * x[2])[:int(sys.argv[4])]: print(f"{x[0]:05X}-{x[1]:05X} {(x[1]-x[0])//4:4d} insns x {x[2]:8d} in {x[3]} jobs: {100*(x[1]-x[0])//4*x[2]/tot:.1f}%")
    elif m == 'list':
        a, e = int(sys.argv[4], 16), int(sys.argv[5], 16); last = None
        for pc in range(a, e, 4):
            i = decode(struct.unpack_from('>I', ls, pc)[0], pc); n = c.get(pc, (0, 0))
            if len(sys.argv) > 6 and not n[0]: 
                if last != 0: print('  ...')
                last = 0; continue
            t = text(i) if i else '%08X' % struct.unpack_from('>I', ls, pc)[0]
            if t in ('nop', 'lnop') or t.startswith('hbr'): continue
            print(f"{pc:05X} {n[0] if n[0] != last else '':>8} {t}"); last = n[0]
