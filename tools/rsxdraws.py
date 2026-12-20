#!/usr/bin/env python3
"""List the draws of one frame of a capture (KZ_CAPTURE) with their state: rsxdraws.py FILE FRAME [first last]"""
import struct, sys, os
sys.path.insert(0, os.path.dirname(__file__))
from rsxdump import records
F = lambda v: struct.unpack('>f', struct.pack('>I', v & 0xffffffff))[0]
R, n, k = {}, 0, 0; want = int(sys.argv[2]); lo, hi = (int(sys.argv[3]), int(sys.argv[4])) if len(sys.argv) > 4 else (0, 1 << 30)
g = lambda x: R.get(x, 0)
def tex(u):
    b = 0x1A00 + u * 32
    if not g(b + 12) >> 31: return ''
    f, c3 = g(b + 4), g(0x1840 + u * 4)
    return ' t%d[%s%X %dx%d f%02X m%d p%d remap%X addr%X filt%X]' % (u, 'LM'[(f & 3) == 2], g(b), g(b + 24) >> 16, g(b + 24) & 0xffff, f >> 8 & 255, f >> 16 & 15, c3 & 0xfffff, g(b + 16), g(b + 8), g(b + 20))
for t, a, c, p, m in records(sys.argv[1]):
    if t == 3:
        k += 1; n = 0
        if k > want: break
    if t == 4 and k == want: print('     SYNC')
    if t != 1: continue
    if k == want and a == 0x1D94 and lo <= n <= hi: print('     CLEAR %02X colour %08X zs %08X  c%X z%X' % (c, g(0x1D90), g(0x1D8C), g(0x210), g(0x214)))
    if k == want and a == 0x1E94: print('     vp program start', c)
    if a == 0x1808 and c:
        n += 1
        if k == want and lo <= n <= hi:
            print('%4d prim%d %dx%d@%d,%d fmt%X c%X%s z%X vp%d,%d %dx%d fp%X sc%X' % (n, c, g(0x200) >> 16, g(0x204) >> 16, g(0x200) & 0xffff, g(0x204) & 0xffff, g(0x208), g(0x210), '/%X/%X/%X' % (g(0x218), g(0x288), g(0x28C)) if g(0x220) > 1 else '', g(0x214), g(0xA00) & 0xffff, g(0xA04) & 0xffff, g(0xA00) >> 16, g(0xA04) >> 16, g(0x8E4), g(0x1D60)),
                'z[%s %X w%d]' % ('on' if g(0xA74) else 'off', g(0xA6C), g(0xA70)), 'st[%X %d]' % (g(0x334), g(0x338)) if g(0x328) else '', 'bl[%X %X %X]' % (g(0x314), g(0x318), g(0x320)) if g(0x310) else '', 'mask%X' % g(0x324), 'srgb%d' % g(0x1FEC) if g(0x1FEC) else '', 'sci%d,%d %dx%d' % (g(0x8C0) & 0xffff, g(0x8C4) & 0xffff, g(0x8C0) >> 16, g(0x8C4) >> 16), 'cond%X' % g(0x1E98) if g(0x1E98) >> 24 == 2 else '', *[tex(u) for u in range(16)])
    R[a] = c
