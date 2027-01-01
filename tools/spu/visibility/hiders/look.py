import sys, struct, collections
T = r'<workspace>/captures/tapes/%s.tapes'
def jobs(name, prog='elf13'):
    f = open(T % name, 'rb'); assert f.read(8) == b'K2XTAPE1'; n, npg, hs, cs = struct.unpack('<4I', f.read(16)); pg = [f.read(4096) for _ in range(npg)]
    for i in range(n):
        h = f.read(hs); c = f.read(cs); e = f.read(cs); p = h[:16].split(b'\0')[0].decode(); base, target, ret, back = struct.unpack_from('<4I', h, 16); pages = struct.unpack_from('<64I', h, hs - 256); tl, = struct.unpack_from('<I', h, hs - 260); t = f.read(tl)
        if p == prog: yield dict(i=i, c=c, pages=pages, tape=t, pg=pg, target=target)
class Mem:
    def __init__(s, tape):
        s.d = {}; o = 0; s.ops = []
        while o + 16 <= len(tape):
            k, a, b, n = struct.unpack_from('<4I', tape, o); d = tape[o + 16:o + 16 + n]; o += 16 + n
            s.ops.append((k, a, b, n))
            if k in (1, 6):
                for i in range(0, n): s.d.setdefault(b + i, d[i])
    def b(s, ea, n): return bytes(s.d[ea + i] for i in range(n))
    def w(s, ea): return struct.unpack('>I', s.b(ea, 4))[0]
    def f(s, ea, n=1): return struct.unpack('>%df' % n, s.b(ea, 4 * n))
    def h(s, ea): return struct.unpack('>H', s.b(ea, 2))[0]
def args(c):  # $3: a vector, first word in the highest place
    r3 = c[3 * 16:4 * 16]; w = struct.unpack('<4I', r3); return w[::-1]
