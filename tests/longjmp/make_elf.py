"""Builds a tiny PPC64 ELF around the game's own setjmp/longjmp bodies (read from the user's EBOOT, never stored).

entry(r3 = jump buffer, r4 = value): r3 = setjmp(buf); if 0: r30 = 7, dive(3 levels) -> longjmp(buf, value)
returns r3 = setjmp's second result, r5 = r31 (callee-saved, must survive), r6 = number of times setjmp returned
usage: make_elf.py <EBOOT.elf> <out.elf>
"""
import struct
import sys

d = open(sys.argv[1], "rb").read()


def grab(sig):
    i = d.index(struct.pack(">4I", *sig))
    j = d.index(struct.pack(">I", 0x4E800020), i)
    return list(struct.unpack(">%dI" % ((j - i) // 4 + 1), d[i:j + 4]))


sj = grab((0x3863000F, 0x786306E4, 0xF8230000, 0xF8430008))
lj = grab((0x3863000F, 0x786306E4, 0xE8230000, 0xE8430008))
T = 0x10200
D = lambda op, a, b, i: op << 26 | a << 21 | b << 16 | (i & 0xFFFF)
bl = lambda frm, to: 0x48000001 | ((to - frm) & 0x3FFFFFC)
mr = lambda a, s: 0x7C000378 | s << 21 | a << 16 | s << 11
MFLR, MTLR, BLR = 0x7C0802A6, 0x7C0803A6, 0x4E800020
E_LEN, V_LEN = 25, 14
dive = T + E_LEN * 4
sjat = dive + V_LEN * 4
ljat = sjat + len(sj) * 4
at = lambda base, k: base + k * 4
std = lambda r, o: D(62, r, 1, o)
ld = lambda r, o: D(58, r, 1, o)
entry = [
    D(62, 1, 1, -0x80 | 1), MFLR, std(0, 0x90), std(31, 0x70), std(30, 0x68), std(3, 0x60), std(4, 0x58),
    D(14, 31, 0, 0x1234), D(14, 0, 0, 0), std(0, 0x50),
    bl(at(T, 10), sjat),                        # setjmp(buf)
    ld(6, 0x50), D(14, 6, 6, 1), std(6, 0x50),  # count returns in memory
    D(11, 0, 3, 0), 0x40820000 | 5 * 4,         # cmpwi r3,0 ; bne +5
    D(14, 31, 31, 0), D(14, 5, 0, 3), ld(3, 0x60), bl(at(T, 19), dive),
    mr(5, 31), ld(0, 0x90), MTLR, D(14, 1, 1, 0x80), BLR]
# dive(r3 = buf, r5 = depth, value in the caller's frame): clobbers r31, then recurses or jumps
dv = [
    D(62, 1, 1, -0x80 | 1), MFLR, std(0, 0x90), D(14, 31, 0, 0x666), D(14, 5, 5, -1), D(11, 0, 5, 0),
    0x41820000 | 2 * 4, bl(at(dive, 7), dive),
    D(14, 4, 0, 42), bl(at(dive, 9), ljat),
    D(14, 3, 0, -1), ld(0, 0x90), MTLR, BLR]    # only reached if longjmp returned
assert len(entry) == E_LEN and len(dv) == V_LEN
text = struct.pack(">%dI" % (E_LEN + V_LEN + len(sj) + len(lj)), *entry, *dv, *sj, *lj)
opd_va = 0x20000
data = struct.pack(">8I", T, 0x30000, dive, 0x30000, sjat, 0x30000, ljat, 0x30000)
toff, doff = 0x200, 0x200 + len(text)
shoff = doff + len(data)
eh = b"\x7fELF\x02\x02\x01\x66" + bytes(8) + struct.pack(">HHIQQQIHHHHHH", 2, 21, 1, opd_va, 64, shoff, 0, 64, 56, 2, 64, 3, 0)
ph = lambda f, o, v, n: struct.pack(">IIQQQQQQ", 1, f, o, v, v, n, n, 16)
sh = lambda t, f, v, o, n: struct.pack(">IIQQQQIIQQ", 0, t, f, v, o, n, 0, 0, 4, 0)
head = eh + ph(5, toff, T, len(text)) + ph(6, doff, opd_va, len(data))
open(sys.argv[2], "wb").write(head.ljust(0x200, b"\0") + text + data + sh(0, 0, 0, 0, 0) + sh(1, 6, T, toff, len(text)) + sh(1, 3, opd_va, doff, len(data)))
