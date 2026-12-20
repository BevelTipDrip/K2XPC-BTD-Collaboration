"""Reference model of the PowerPC/AltiVec instructions used by the game.

Written from the ISA definitions (PowerPC Book I/II, AltiVec PEM, Cell lvlx/stvlx family) in guest terms: bit 0 is
the most significant bit, vector element 0 is the first one in memory. It shares nothing with the C++ side.
"""
import math
from softfp import (DP, SP, pack, unpack, is_nan, f_add, f_mul, f_muladd, f_div, f_sqrt, f_rsqrt, f_neg, f_key, f_cmp, f_to_int,
                    f_rint, f_round, single_to_double, double_to_single)

M64 = (1 << 64) - 1
M32 = (1 << 32) - 1
TIMEBASE = 0x123456789ABCDEF0  # what the harness returns
SYSCALL_PC = 0x5C              # logged by the harness when sc is executed


def sx(v, bits):
    v &= (1 << bits) - 1
    return v - (1 << bits) if v >> (bits - 1) else v


def mem_init(a):  # initial content of every guest byte, also implemented by the harness
    return ((a * 0x9E3779B1 & M32) >> 13) & 0xFF


class Trap(Exception):
    pass


class St:
    def __init__(s):
        s.r, s.f, s.v = [0] * 32, [0] * 32, [bytes(16)] * 32
        s.lr = s.ctr = s.cr = s.fpscr = s.vrsave = 0
        s.ca = s.ov = s.so = 0
        s.res = None      # (address, size, value)
        s.mem = {}        # bytes that differ from mem_init
        s.log = []        # addresses reached after leaving the snippet
        s.tol = {}        # (kind, index) -> comparison class where the ISA allows more than one answer

    def load(s, a, n):
        return int.from_bytes(bytes(s.mem[x] if x in s.mem else mem_init(x) for x in ((a + i) & M32 for i in range(n))), 'big')

    def store(s, a, n, v):
        for i, b in enumerate((v & ((1 << 8 * n) - 1)).to_bytes(n, 'big')):
            s.mem[(a + i) & M32] = b

    def crf(s, f, v):
        sh = 28 - 4 * f
        s.cr = s.cr & ~(15 << sh) | v << sh

    def crb(s, i):
        return s.cr >> (31 - i) & 1

    def setb(s, i, v):
        s.cr = s.cr & ~(1 << (31 - i)) | v << (31 - i)

    def cmp(s, f, a, b):
        s.crf(f, (8 if a < b else 4 if a > b else 2) | s.so)


def ROTL(v, n, w=64):
    v &= (1 << w) - 1
    n %= w
    return (v << n | v >> (w - n)) & ((1 << w) - 1)


def MASK(x, y):  # ones from bit x through bit y, wrapping
    m, i = 0, x
    while True:
        m |= 1 << (63 - i)
        if i == y:
            return m
        i = (i + 1) & 63


class I:  # raw fields, named as in the ISA manuals
    def __init__(s, w, cia):
        s.w, s.cia = w, cia
        s.D = s.S = s.TO = s.BO = w >> 21 & 31
        s.A = s.BI = w >> 16 & 31
        s.B = s.SH = w >> 11 & 31
        s.C = s.MB = w >> 6 & 31
        s.ME = w >> 1 & 31
        s.SI, s.UI = sx(w, 16), w & 0xFFFF
        s.BF, s.L = w >> 23 & 7, w >> 21 & 1
        s.Rc = w & 1
        s.SPR = s.B << 5 | s.A
        # the 6-bit fields of the 64-bit rotates keep their high bit separately
        s.SH6, s.MB6 = s.SH | (w >> 1 & 1) << 5, s.MB | (w >> 5 & 1) << 5


OPS = {}       # decode key -> (name, kind, handler(state, fields))


def op(k, name, kind):
    def d(fn):
        assert k not in OPS, k
        OPS[k] = (name, kind, fn)
        return fn
    return d


def rc(s, i, v):
    if i.Rc:
        s.cmp(0, sx(v, 64), 0)


# ------------------------------------------------------------------ fixed point, D form
def dform(o, name, dest, fn, rec=False):
    @op((o,), name, 'int')
    def h(s, i):
        v = fn(s, i) & M64
        s.r[getattr(i, dest)] = v
        if rec:
            s.cmp(0, sx(v, 64), 0)


def add3(s, a, b, c):  # sum with carry out of bit 0
    t = (a & M64) + (b & M64) + c
    s.ca = t >> 64
    return t & M64


dform(14, 'addi', 'D', lambda s, i: (s.r[i.A] if i.A else 0) + i.SI)
dform(15, 'addis', 'D', lambda s, i: (s.r[i.A] if i.A else 0) + i.SI * 65536)
dform(7, 'mulli', 'D', lambda s, i: sx(s.r[i.A], 64) * i.SI)
dform(24, 'ori', 'A', lambda s, i: s.r[i.S] | i.UI)
dform(25, 'oris', 'A', lambda s, i: s.r[i.S] | (i.UI << 16))
dform(26, 'xori', 'A', lambda s, i: s.r[i.S] ^ i.UI)
dform(27, 'xoris', 'A', lambda s, i: s.r[i.S] ^ (i.UI << 16))
dform(28, 'andi.', 'A', lambda s, i: s.r[i.S] & i.UI, True)
dform(29, 'andis.', 'A', lambda s, i: s.r[i.S] & (i.UI << 16), True)
dform(12, 'addic', 'D', lambda s, i: add3(s, s.r[i.A], i.SI, 0))
dform(13, 'addic.', 'D', lambda s, i: add3(s, s.r[i.A], i.SI, 0), True)
dform(8, 'subfic', 'D', lambda s, i: add3(s, ~s.r[i.A], i.SI, 1))


@op((11,), 'cmpi', 'int')
def _(s, i):
    s.cmp(i.BF, sx(s.r[i.A], 64 if i.L else 32), i.SI)


@op((10,), 'cmpli', 'int')
def _(s, i):
    s.cmp(i.BF, s.r[i.A] & (M64 if i.L else M32), i.UI)


@op((31, 0), 'cmp', 'int')
def _(s, i):
    n = 64 if i.L else 32
    s.cmp(i.BF, sx(s.r[i.A], n), sx(s.r[i.B], n))


@op((31, 32), 'cmpl', 'int')
def _(s, i):
    m = M64 if i.L else M32
    s.cmp(i.BF, s.r[i.A] & m, s.r[i.B] & m)


def trap_if(i, a, b, bits):
    ua, ub = a & ((1 << bits) - 1), b & ((1 << bits) - 1)
    a, b = sx(a, bits), sx(b, bits)
    if (i.TO & 16 and a < b) or (i.TO & 8 and a > b) or (i.TO & 4 and a == b) or (i.TO & 2 and ua < ub) or (i.TO & 1 and ua > ub):
        raise Trap()


op((2,), 'tdi', 'int')(lambda s, i: trap_if(i, s.r[i.A], i.SI, 64))
op((3,), 'twi', 'int')(lambda s, i: trap_if(i, s.r[i.A], i.SI, 32))
op((31, 4), 'tw', 'int')(lambda s, i: trap_if(i, s.r[i.A], s.r[i.B], 32))
op((31, 68), 'td', 'int')(lambda s, i: trap_if(i, s.r[i.A], s.r[i.B], 64))


# ------------------------------------------------------------------ rotates
def rot(s, i, r, m, insert=False):
    v = r & m | (s.r[i.A] & ~m & M64 if insert else 0)
    s.r[i.A] = v
    rc(s, i, v)


def rot32(s, i, n):
    x = s.r[i.S] & M32
    return ROTL(x << 32 | x, n)


op((20,), 'rlwimi', 'int')(lambda s, i: rot(s, i, rot32(s, i, i.SH), MASK(i.MB + 32, i.ME + 32), True))
op((21,), 'rlwinm', 'int')(lambda s, i: rot(s, i, rot32(s, i, i.SH), MASK(i.MB + 32, i.ME + 32)))
op((23,), 'rlwnm', 'int')(lambda s, i: rot(s, i, rot32(s, i, s.r[i.B] & 31), MASK(i.MB + 32, i.ME + 32)))
op((30, 0), 'rldicl', 'int')(lambda s, i: rot(s, i, ROTL(s.r[i.S], i.SH6), MASK(i.MB6, 63)))
op((30, 1), 'rldicr', 'int')(lambda s, i: rot(s, i, ROTL(s.r[i.S], i.SH6), MASK(0, i.MB6)))
op((30, 2), 'rldic', 'int')(lambda s, i: rot(s, i, ROTL(s.r[i.S], i.SH6), MASK(i.MB6, 63 - i.SH6)))
op((30, 3), 'rldimi', 'int')(lambda s, i: rot(s, i, ROTL(s.r[i.S], i.SH6), MASK(i.MB6, 63 - i.SH6), True))
op((30, 8), 'rldcl', 'int')(lambda s, i: rot(s, i, ROTL(s.r[i.S], s.r[i.B] & 63), MASK(i.MB6, 63)))
op((30, 9), 'rldcr', 'int')(lambda s, i: rot(s, i, ROTL(s.r[i.S], s.r[i.B] & 63), MASK(0, i.MB6)))


# ------------------------------------------------------------------ fixed point, X and XO form
def xo(x, name, fn, dest='D', mask=M64):
    """mask: the result bits the ISA defines. fn returns None when the whole result is undefined."""
    @op((31, x), name, 'int')
    def h(s, i):
        d = getattr(i, dest)
        v = fn(s, i)
        if v is None:
            s.tol['r', d] = ('mask', 0)
            if i.Rc:
                s.tol['cr', 0] = ('mask', 0x0FFFFFFF)
            return
        s.r[d] = v & M64
        if mask != M64:                    # CR0 reflects 64 bits, so it is undefined along with the upper half
            s.tol['r', d] = ('mask', mask)
            if i.Rc:
                s.tol['cr', 0] = ('mask', 0x1FFFFFFF)
        rc(s, i, v & M64)


xo(266, 'add', lambda s, i: s.r[i.A] + s.r[i.B])
xo(40, 'subf', lambda s, i: s.r[i.B] - s.r[i.A])
xo(104, 'neg', lambda s, i: -s.r[i.A])
xo(10, 'addc', lambda s, i: add3(s, s.r[i.A], s.r[i.B], 0))
xo(8, 'subfc', lambda s, i: add3(s, ~s.r[i.A], s.r[i.B], 1))
xo(138, 'adde', lambda s, i: add3(s, s.r[i.A], s.r[i.B], s.ca))
xo(136, 'subfe', lambda s, i: add3(s, ~s.r[i.A], s.r[i.B], s.ca))
xo(234, 'addme', lambda s, i: add3(s, s.r[i.A], -1, s.ca))
xo(232, 'subfme', lambda s, i: add3(s, ~s.r[i.A], -1, s.ca))
xo(202, 'addze', lambda s, i: add3(s, s.r[i.A], 0, s.ca))
xo(200, 'subfze', lambda s, i: add3(s, ~s.r[i.A], 0, s.ca))
xo(233, 'mulld', lambda s, i: sx(s.r[i.A], 64) * sx(s.r[i.B], 64))
xo(73, 'mulhd', lambda s, i: sx(s.r[i.A], 64) * sx(s.r[i.B], 64) >> 64)
xo(9, 'mulhdu', lambda s, i: s.r[i.A] * s.r[i.B] >> 64)
xo(235, 'mullw', lambda s, i: sx(s.r[i.A], 32) * sx(s.r[i.B], 32))
xo(75, 'mulhw', lambda s, i: sx(s.r[i.A], 32) * sx(s.r[i.B], 32) >> 32, mask=M32)
xo(11, 'mulhwu', lambda s, i: (s.r[i.A] & M32) * (s.r[i.B] & M32) >> 32, mask=M32)


def quot(a, b, bits, signed):
    if signed:
        a, b = sx(a, bits), sx(b, bits)
    else:
        a, b = a & ((1 << bits) - 1), b & ((1 << bits) - 1)
    if b == 0 or (signed and a == -(1 << (bits - 1)) and b == -1):
        return None
    q = abs(a) // abs(b)
    return -q if (a < 0) != (b < 0) else q


xo(489, 'divd', lambda s, i: quot(s.r[i.A], s.r[i.B], 64, True))
xo(457, 'divdu', lambda s, i: quot(s.r[i.A], s.r[i.B], 64, False))
xo(491, 'divw', lambda s, i: quot(s.r[i.A], s.r[i.B], 32, True), mask=M32)
xo(459, 'divwu', lambda s, i: quot(s.r[i.A], s.r[i.B], 32, False), mask=M32)
LOGIC = [('and', lambda a, b: a & b), ('andc', lambda a, b: a & ~b), ('or', lambda a, b: a | b), ('orc', lambda a, b: a | ~b),
         ('xor', lambda a, b: a ^ b), ('eqv', lambda a, b: ~(a ^ b)), ('nand', lambda a, b: ~(a & b)), ('nor', lambda a, b: ~(a | b))]
for _x, (_n, _f) in zip((28, 60, 444, 412, 316, 284, 476, 124), LOGIC):
    xo(_x, _n, (lambda f: lambda s, i: f(s.r[i.S], s.r[i.B]))(_f), 'A')
xo(26, 'cntlzw', lambda s, i: 32 - (s.r[i.S] & M32).bit_length(), 'A')
xo(58, 'cntlzd', lambda s, i: 64 - s.r[i.S].bit_length(), 'A')
xo(954, 'extsb', lambda s, i: sx(s.r[i.S], 8), 'A')
xo(922, 'extsh', lambda s, i: sx(s.r[i.S], 16), 'A')
xo(986, 'extsw', lambda s, i: sx(s.r[i.S], 32), 'A')
xo(24, 'slw', lambda s, i: (s.r[i.S] << (s.r[i.B] & 63)) & M32, 'A')
xo(536, 'srw', lambda s, i: (s.r[i.S] & M32) >> (s.r[i.B] & 63), 'A')
xo(27, 'sld', lambda s, i: s.r[i.S] << (s.r[i.B] & 127), 'A')
xo(539, 'srd', lambda s, i: s.r[i.S] >> (s.r[i.B] & 127), 'A')


def sra(s, v, n, w):
    v = sx(v, w)
    s.ca = int(v < 0 and v & ((1 << n) - 1) != 0)
    return v >> n


xo(792, 'sraw', lambda s, i: sra(s, s.r[i.S], s.r[i.B] & 63, 32), 'A')
xo(794, 'srad', lambda s, i: sra(s, s.r[i.S], s.r[i.B] & 127, 64), 'A')
xo(824, 'srawi', lambda s, i: sra(s, s.r[i.S], i.SH, 32), 'A')
xo(826, 'sradi', lambda s, i: sra(s, s.r[i.S], i.SH6, 64), 'A')
OPS[(31, 827)] = OPS[(31, 826)]


# ------------------------------------------------------------------ special registers, condition register
def xer(s):
    return s.so << 31 | s.ov << 30 | s.ca << 29


def fxm(i):
    m = i.w >> 12 & 255
    return sum(15 << 4 * k for k in range(8) if m >> k & 1)


@op((31, 19), 'mfcr', 'int')
def _(s, i):
    s.r[i.D] = s.cr
    if i.w >> 20 & 1:
        s.tol['r', i.D] = ('mask', fxm(i))     # mfocrf: only the named field is defined


@op((31, 144), 'mtcrf', 'int')
def _(s, i):
    s.cr = s.cr & ~fxm(i) | s.r[i.S] & fxm(i)


@op((31, 339), 'mfspr', 'int')
def _(s, i):
    s.r[i.D] = {1: xer(s), 8: s.lr, 9: s.ctr, 256: s.vrsave}[i.SPR]


@op((31, 467), 'mtspr', 'int')
def _(s, i):
    v = s.r[i.S]
    if i.SPR == 1:
        s.so, s.ov, s.ca = v >> 31 & 1, v >> 30 & 1, v >> 29 & 1
    else:
        a, m = {8: ('lr', M64), 9: ('ctr', M64), 256: ('vrsave', M32)}[i.SPR]
        setattr(s, a, v & m)


@op((31, 371), 'mftb', 'int')
def _(s, i):
    s.r[i.D] = {268: TIMEBASE, 269: TIMEBASE >> 32}[i.SPR]


CRL = dict(LOGIC)
for _x, _n in [(257, 'and'), (449, 'or'), (193, 'xor'), (225, 'nand'), (33, 'nor'), (289, 'eqv'), (129, 'andc'), (417, 'orc')]:
    op((19, _x), 'cr' + _n, 'int')((lambda f: lambda s, i: s.setb(i.D, f(s.crb(i.A), s.crb(i.B)) & 1))(CRL[_n]))
op((19, 0), 'mcrf', 'int')(lambda s, i: s.crf(i.BF, s.cr >> (28 - 4 * (i.A >> 2)) & 15))
for _k, _n in {(19, 150): 'isync', (31, 598): 'sync', (31, 854): 'eieio', (31, 54): 'dcbst', (31, 86): 'dcbf', (31, 246): 'dcbtst',
               (31, 278): 'dcbt', (31, 982): 'icbi'}.items():
    op(_k, _n, 'nop')(lambda s, i: None)


# ------------------------------------------------------------------ branches; a handler returns True when control left for good
def branch(s, i, target, cond):
    if i.Rc:
        s.lr = i.cia + 4
    if not cond:
        return False
    if target is not None:
        s.log.append(target & M64 & ~3)
    return not i.Rc


def bocond(s, i):
    if not i.BO & 4:
        s.ctr = (s.ctr - 1) & M64
    ctr_ok = i.BO & 4 or (s.ctr != 0) != bool(i.BO & 2)
    return bool(ctr_ok and (i.BO & 16 or s.crb(i.BI) == i.BO >> 3 & 1))


op((18,), 'b', 'br')(lambda s, i: branch(s, i, sx(i.w & 0x3FFFFFC, 26) + (0 if i.w & 2 else i.cia), True))


@op((16,), 'bc', 'br')
def _(s, i):
    t = sx(i.w & 0xFFFC, 16) + (0 if i.w & 2 else i.cia)
    return branch(s, i, None if i.Rc and t == i.cia + 4 else t, bocond(s, i))


@op((19, 16), 'bclr', 'br')
def _(s, i):
    t = s.lr if i.Rc else None             # a plain blr is a C++ return and logs nothing
    return branch(s, i, t, bocond(s, i))


op((19, 528), 'bcctr', 'br')(lambda s, i: branch(s, i, s.ctr, bocond(s, i)))
op((17,), 'sc', 'br')(lambda s, i: s.log.append(SYSCALL_PC))


# ------------------------------------------------------------------ memory. kind = (class, address form, size, alignment, update)
def eff(s, i, f):
    b = s.r[i.A] if i.A else 0
    return (b + {'D': lambda: i.SI, 'DS': lambda: i.SI & ~3, 'S': lambda: 0, 'X': lambda: s.r[i.B]}[f]()) & M64


def memop(k, name, f, size, fn, upd=False, align=1, cls='mem'):
    @op(k, name, (cls, f, size, align, upd))
    def h(s, i):
        ea = eff(s, i, f)
        assert ea <= M32, 'test set up an address above 4 GB'
        fn(s, i, ea)
        if upd:
            s.r[i.A] = ea


def ldz(n):
    return lambda s, i, ea: s.r.__setitem__(i.D, s.load(ea, n))


def lda(n):
    return lambda s, i, ea: s.r.__setitem__(i.D, sx(s.load(ea, n), 8 * n) & M64)


def sto(n):
    return lambda s, i, ea: s.store(ea, n, s.r[i.S])


for _o, _n, _sz, _g in [(32, 'lwz', 4, ldz), (34, 'lbz', 1, ldz), (40, 'lhz', 2, ldz), (42, 'lha', 2, lda), (36, 'stw', 4, sto), (38, 'stb', 1, sto),
                        (44, 'sth', 2, sto)]:
    memop((_o,), _n, 'D', _sz, _g(_sz))
    memop((_o + 1,), _n + 'u', 'D', _sz, _g(_sz), True)
memop((58, 0), 'ld', 'DS', 8, ldz(8))
memop((58, 1), 'ldu', 'DS', 8, ldz(8), True)
memop((58, 2), 'lwa', 'DS', 4, lda(4))
memop((62, 0), 'std', 'DS', 8, sto(8))
memop((62, 1), 'stdu', 'DS', 8, sto(8), True)
for _x, _n, _sz, _g in [(23, 'lwz', 4, ldz), (87, 'lbz', 1, ldz), (279, 'lhz', 2, ldz), (343, 'lha', 2, lda), (341, 'lwa', 4, lda), (21, 'ld', 8, ldz),
                        (151, 'stw', 4, sto), (215, 'stb', 1, sto), (407, 'sth', 2, sto), (149, 'std', 8, sto)]:
    memop((31, _x), _n + 'x', 'X', _sz, _g(_sz))
    memop((31, _x + 32), _n + 'ux', 'X', _sz, _g(_sz), True)


def rev(v, n):
    return int.from_bytes((v & ((1 << 8 * n) - 1)).to_bytes(n, 'big'), 'little')


for _x, _n, _sz in [(534, 'lwbrx', 4), (790, 'lhbrx', 2), (532, 'ldbrx', 8)]:
    memop((31, _x), _n, 'X', _sz, (lambda n: lambda s, i, ea: s.r.__setitem__(i.D, rev(s.load(ea, n), n)))(_sz))
for _x, _n, _sz in [(662, 'stwbrx', 4), (918, 'sthbrx', 2), (660, 'stdbrx', 8)]:
    memop((31, _x), _n, 'X', _sz, (lambda n: lambda s, i, ea: s.store(ea, n, rev(s.r[i.S], n)))(_sz))


def _lmw(s, i, ea):
    for k in range(i.D, 32):
        s.r[k] = s.load(ea + 4 * (k - i.D), 4)


def _stmw(s, i, ea):
    for k in range(i.S, 32):
        s.store(ea + 4 * (k - i.S), 4, s.r[k])


def _lswi(s, i, ea):
    n, r = i.B or 32, i.D
    for k in range(0, n, 4):
        c = min(4, n - k)
        s.r[r] = s.load(ea + k, c) << 8 * (4 - c)
        r = (r + 1) % 32


def _stswi(s, i, ea):
    data = b''.join((s.r[(i.S + k) % 32] & M32).to_bytes(4, 'big') for k in range(8))
    for k in range(i.B or 32):
        s.store(ea + k, 1, data[k])


memop((46,), 'lmw', 'D', 128, _lmw, align=4)
memop((47,), 'stmw', 'D', 128, _stmw, align=4)
memop((31, 597), 'lswi', 'S', 32, _lswi)
memop((31, 725), 'stswi', 'S', 32, _stswi)
memop((31, 1014), 'dcbz', 'X', 1, lambda s, i, ea: s.store(ea & ~127, 128, 0))


def reserve(n):
    def f(s, i, ea):
        s.r[i.D] = s.load(ea, n)
        s.res = (ea, n, s.r[i.D])
    return f


def conditional(n):
    def f(s, i, ea):
        # a memory value that differs from the reserved one stands for a store by another processor
        ok = s.res is not None and s.res[0] == ea and s.load(ea, n) == s.res[2]
        if ok:
            s.store(ea, n, s.r[i.S])
        s.res = None
        s.crf(0, 2 * ok | s.so)
    return f


memop((31, 20), 'lwarx', 'X', 4, reserve(4), align=4, cls='res')
memop((31, 84), 'ldarx', 'X', 8, reserve(8), align=8, cls='res')
memop((31, 150), 'stwcx.', 'X', 4, conditional(4), align=4, cls='res')
memop((31, 214), 'stdcx.', 'X', 8, conditional(8), align=8, cls='res')


def _stfs(s, i, ea):
    v = double_to_single(s.f[i.S])
    assert v is not None, 'undefined stfs operand in a test'
    s.store(ea, 4, v)


for _o, _x, _n, _sz, _f in [(48, 535, 'lfs', 4, lambda s, i, ea: s.f.__setitem__(i.D, single_to_double(s.load(ea, 4)))),
                            (50, 599, 'lfd', 8, lambda s, i, ea: s.f.__setitem__(i.D, s.load(ea, 8))),
                            (52, 663, 'stfs', 4, _stfs), (54, 727, 'stfd', 8, lambda s, i, ea: s.store(ea, 8, s.f[i.S]))]:
    _c = 'fmem%d' % _sz
    memop((_o,), _n, 'D', _sz, _f, cls=_c)
    memop((_o + 1,), _n + 'u', 'D', _sz, _f, True, cls=_c)
    memop((31, _x), _n + 'x', 'X', _sz, _f, cls=_c)
    memop((31, _x + 32), _n + 'ux', 'X', _sz, _f, True, cls=_c)
memop((31, 983), 'stfiwx', 'X', 4, lambda s, i, ea: s.store(ea, 4, s.f[i.S]), cls='fmem8')


# ------------------------------------------------------------------ scalar floating point
def fpop(k, name, kind, fn, tol=None):
    @op(k, name, kind)
    def h(s, i):
        v = s.f[i.D] = fn(s, i)
        if tol:
            s.tol['f', i.D] = tol
        elif is_nan(v, DP):
            s.tol['f', i.D] = ('nan', 0)


def arith(x, name, fn):  # fn(s, i, output format, rounding mode) -> encoding in the output format
    fpop((63, x), name, 'fp64', lambda s, i: fn(s, i, DP, s.fpscr & 3))
    fpop((59, x), name + 's', 'fp32', lambda s, i: single_to_double(fn(s, i, SP, s.fpscr & 3)))


arith(18, 'fdiv', lambda s, i, F, m: f_div(s.f[i.A], s.f[i.B], DP, F, m))
arith(20, 'fsub', lambda s, i, F, m: f_add(s.f[i.A], s.f[i.B], DP, F, m, True))
arith(21, 'fadd', lambda s, i, F, m: f_add(s.f[i.A], s.f[i.B], DP, F, m))
arith(22, 'fsqrt', lambda s, i, F, m: f_sqrt(s.f[i.B], DP, F, m))
arith(25, 'fmul', lambda s, i, F, m: f_mul(s.f[i.A], s.f[i.C], DP, F, m))
arith(28, 'fmsub', lambda s, i, F, m: f_muladd(s.f[i.A], s.f[i.C], s.f[i.B], DP, F, m, True))
arith(29, 'fmadd', lambda s, i, F, m: f_muladd(s.f[i.A], s.f[i.C], s.f[i.B], DP, F, m))
arith(30, 'fnmsub', lambda s, i, F, m: f_neg(f_muladd(s.f[i.A], s.f[i.C], s.f[i.B], DP, F, m, True), F))
arith(31, 'fnmadd', lambda s, i, F, m: f_neg(f_muladd(s.f[i.A], s.f[i.C], s.f[i.B], DP, F, m), F))
# estimates: the ISA bounds the relative error (fres 1/256, frsqrte 1/32)
fpop((59, 24), 'fres', 'fp32', lambda s, i: single_to_double(f_div(0x3FF0000000000000, s.f[i.B], DP, SP)), ('rel', 8))
fpop((63, 26), 'frsqrte', 'fp64', lambda s, i: f_rsqrt(s.f[i.B], DP), ('rel', 5))
fpop((59, 26), 'frsqrtes', 'fp32', lambda s, i: single_to_double(f_rsqrt(s.f[i.B], DP, SP)), ('rel', 5))
fpop((63, 12), 'frsp', 'fp64', lambda s, i: single_to_double(f_round(s.f[i.B], DP, SP, s.fpscr & 3)))


@op((63, 23), 'fsel', 'fp64')
def _(s, i):
    ge = not is_nan(s.f[i.A], DP) and f_key(s.f[i.A], DP) >= 0
    s.f[i.D] = s.f[i.C] if ge else s.f[i.B]


def _fcmp(s, i):
    s.crf(i.BF, {'lt': 8, 'gt': 4, 'eq': 2, 'un': 1}[f_cmp(s.f[i.A], s.f[i.B], DP)])


op((63, 0), 'fcmpu', 'fp64')(_fcmp)
op((63, 32), 'fcmpo', 'fp64')(_fcmp)
S63 = 1 << 63
for _x, _n, _f in [(72, 'fmr', lambda b: b), (40, 'fneg', lambda b: b ^ S63), (264, 'fabs', lambda b: b & ~S63), (136, 'fnabs', lambda b: b | S63)]:
    op((63, _x), _n, 'fp64')((lambda f: lambda s, i: s.f.__setitem__(i.D, f(s.f[i.B])))(_f))


def fti(x, name, bits, trunc):
    lo, hi = -(1 << (bits - 1)), (1 << (bits - 1)) - 1

    @op((63, x), name, 'cvt')
    def h(s, i):
        s.f[i.D] = f_to_int(s.f[i.B], DP, lo, hi, 1 if trunc else s.fpscr & 3, lo) & ((1 << bits) - 1)
        if bits == 32:
            s.tol['f', i.D] = ('mask', M32)          # FRT[0:31] is undefined


fti(14, 'fctiw', 32, False)
fti(15, 'fctiwz', 32, True)
fti(814, 'fctid', 64, False)
fti(815, 'fctidz', 64, True)


@op((63, 846), 'fcfid', 'cvt')
def _(s, i):
    v = sx(s.f[i.B], 64)
    s.f[i.D] = pack(int(v < 0), abs(v), 0, DP, s.fpscr & 3)


# The port does not produce FPSCR status bits, so only what mtfs* writes is compared. FEX and VX (bits 1, 2) are
# summaries that cannot be written directly.
FPS = M32 & ~0x60000000


@op((63, 583), 'mffs', 'fps')
def _(s, i):
    s.f[i.D] = s.fpscr
    s.tol['f', i.D] = ('mask', FPS)


def fps(s, v, m):
    s.fpscr = s.fpscr & ~m | v & m
    s.tol['fpscr', 0] = ('mask', FPS)


@op((63, 711), 'mtfsf', 'fps')
def _(s, i):
    fm = i.w >> 17 & 255
    fps(s, s.f[i.B], sum(15 << 4 * k for k in range(8) if fm >> k & 1))


op((63, 134), 'mtfsfi', 'fps')(lambda s, i: fps(s, (i.w >> 12 & 15) << (28 - 4 * i.BF), 15 << (28 - 4 * i.BF)))
op((63, 38), 'mtfsb1', 'fps')(lambda s, i: fps(s, M32, 1 << (31 - i.D)))
op((63, 70), 'mtfsb0', 'fps')(lambda s, i: fps(s, 0, 1 << (31 - i.D)))


# ------------------------------------------------------------------ AltiVec, integer
def el(v, n):
    return [int.from_bytes(v[i:i + n], 'big') for i in range(0, 16, n)]


def els(v, n):
    return [sx(x, 8 * n) for x in el(v, n)]


def un(xs, n):
    m = (1 << 8 * n) - 1
    return b''.join((x & m).to_bytes(n, 'big') for x in xs)


def usat(v, n):
    return max(0, min((1 << 8 * n) - 1, v))


def ssat(v, n):
    return max(-(1 << (8 * n - 1)), min((1 << (8 * n - 1)) - 1, v))


def Q(v):
    return int.from_bytes(v, 'big')


def U(v):
    return (v & ((1 << 128) - 1)).to_bytes(16, 'big')


def vop(x, name, kind, fn):
    @op(('vx', x), name, kind)
    def h(s, i):
        s.v[i.D] = fn(s, i)
        assert len(s.v[i.D]) == 16, name


def elem2(x, name, n, signed, fn):
    e = els if signed else el
    vop(x, name, 'vi', lambda s, i: un([fn(a, b) for a, b in zip(e(s.v[i.A], n), e(s.v[i.B], n))], n))


def sized(o, c, n):
    w = 8 * n
    elem2(0 + o, f'vaddu{c}m', n, False, lambda a, b: a + b)
    elem2(1024 + o, f'vsubu{c}m', n, False, lambda a, b: a - b)
    elem2(512 + o, f'vaddu{c}s', n, False, lambda a, b: usat(a + b, n))
    elem2(768 + o, f'vadds{c}s', n, True, lambda a, b: ssat(a + b, n))
    elem2(1536 + o, f'vsubu{c}s', n, False, lambda a, b: usat(a - b, n))
    elem2(1792 + o, f'vsubs{c}s', n, True, lambda a, b: ssat(a - b, n))
    elem2(2 + o, f'vmaxu{c}', n, False, max)
    elem2(258 + o, f'vmaxs{c}', n, True, max)
    elem2(514 + o, f'vminu{c}', n, False, min)
    elem2(770 + o, f'vmins{c}', n, True, min)
    elem2(1026 + o, f'vavgu{c}', n, False, lambda a, b: (a + b + 1) >> 1)
    elem2(1282 + o, f'vavgs{c}', n, True, lambda a, b: (a + b + 1) >> 1)
    elem2(4 + o, f'vrl{c}', n, False, lambda a, b: ROTL(a, b % w, w))
    elem2(260 + o, f'vsl{c}', n, False, lambda a, b: a << b % w)
    elem2(516 + o, f'vsr{c}', n, False, lambda a, b: a >> b % w)
    elem2(772 + o, f'vsra{c}', n, True, lambda a, b: a >> b % w)

    def merge(first):
        def f(s, i):
            a, b = el(s.v[i.A], n)[first:], el(s.v[i.B], n)[first:]
            return un([x for p in zip(a, b) for x in p][:16 // n], n)
        return f
    vop(12 + o, f'vmrgh{c}', 'vi', merge(0))
    vop(268 + o, f'vmrgl{c}', 'vi', merge(8 // n))
    vop(524 + o, f'vsplt{c}', 'vi', lambda s, i: un([el(s.v[i.B], n)[i.A % (16 // n)]] * (16 // n), n))
    vop(780 + o, f'vspltis{c}', 'vi', lambda s, i: un([sx(i.A, 5)] * (16 // n), n))
    if n < 4:
        def mul(first, e):
            return lambda s, i: un([a * b for a, b in zip(e(s.v[i.A], n)[first::2], e(s.v[i.B], n)[first::2])], 2 * n)
        vop(8 + o, f'vmulou{c}', 'vi', mul(1, el))
        vop(264 + o, f'vmulos{c}', 'vi', mul(1, els))
        vop(520 + o, f'vmuleu{c}', 'vi', mul(0, el))
        vop(776 + o, f'vmules{c}', 'vi', mul(0, els))


sized(0, 'b', 1)
sized(64, 'h', 2)
sized(128, 'w', 4)
elem2(384, 'vaddcuw', 4, False, lambda a, b: (a + b) >> 32)
elem2(1408, 'vsubcuw', 4, False, lambda a, b: int(a >= b))
VLOG = dict(LOGIC)
for _x, _n, _f in [(1028, 'vand', VLOG['and']), (1092, 'vandc', VLOG['andc']), (1156, 'vor', VLOG['or']), (1220, 'vxor', VLOG['xor']), (1284, 'vnor', VLOG['nor']),
                   (1036, 'vslo', lambda a, b: a << 8 * (b >> 3 & 15)), (1100, 'vsro', lambda a, b: a >> 8 * (b >> 3 & 15))]:
    vop(_x, _n, 'vi', (lambda f: lambda s, i: U(f(Q(s.v[i.A]), Q(s.v[i.B]))))(_f))
# vsl/vsr are defined only when every byte of vB holds the same low three bits; the generator provides that
vop(452, 'vsl', 'vbits', lambda s, i: U(Q(s.v[i.A]) << (s.v[i.B][15] & 7)))
vop(708, 'vsr', 'vbits', lambda s, i: U(Q(s.v[i.A]) >> (s.v[i.B][15] & 7)))


def sumx(x, name, n, signed, words):
    def f(s, i):
        e, st = (els, ssat) if signed else (el, usat)
        a, b = e(s.v[i.A], n), e(s.v[i.B], 4)
        step, k, out = 4 // words, len(a) // words, [0] * 4     # sums land in the last word of each group
        for w in range(words):
            at = w * step + step - 1
            out[at] = st(sum(a[w * k:(w + 1) * k]) + b[at], 4)
        return un(out, 4)
    vop(x, name, 'vi', f)


sumx(1544, 'vsum4ubs', 1, False, 4)
sumx(1608, 'vsum4shs', 2, True, 4)
sumx(1800, 'vsum4sbs', 1, True, 4)
sumx(1672, 'vsum2sws', 4, True, 2)
sumx(1928, 'vsumsws', 4, True, 1)


def packx(x, name, n, e, fn):
    vop(x, name, 'vi', lambda s, i: un([fn(a) for a in e(s.v[i.A], n) + e(s.v[i.B], n)], n // 2))


packx(14, 'vpkuhum', 2, el, lambda a: a)
packx(78, 'vpkuwum', 4, el, lambda a: a)
packx(142, 'vpkuhus', 2, el, lambda a: usat(a, 1))
packx(206, 'vpkuwus', 4, el, lambda a: usat(a, 2))
packx(270, 'vpkshus', 2, els, lambda a: usat(a, 1))
packx(334, 'vpkswus', 4, els, lambda a: usat(a, 2))
packx(398, 'vpkshss', 2, els, lambda a: ssat(a, 1))
packx(462, 'vpkswss', 4, els, lambda a: ssat(a, 2))
packx(782, 'vpkpx', 4, el, lambda a: (a >> 24 & 1) << 15 | (a >> 19 & 31) << 10 | (a >> 11 & 31) << 5 | (a >> 3 & 31))


def upk(x, name, n, half, e, fn):
    def f(s, i):
        a = e(s.v[i.B], n)
        h = len(a) // 2
        return un([fn(v) for v in a[half * h:(half + 1) * h]], 2 * n)
    vop(x, name, 'vi', f)


def px(h):
    return (0xFF if h >> 15 else 0) << 24 | (h >> 10 & 31) << 16 | (h >> 5 & 31) << 8 | (h & 31)


for _h, _d in [('h', 0), ('l', 128)]:
    upk(526 + _d, f'vupk{_h}sb', 1, _d // 128, els, lambda a: a)
    upk(590 + _d, f'vupk{_h}sh', 2, _d // 128, els, lambda a: a)
    upk(846 + _d, f'vupk{_h}px', 2, _d // 128, el, px)


def vaop(x, name, fn):
    @op(('va', x), name, 'vi')
    def h(s, i):
        s.v[i.D] = fn(s.v[i.A], s.v[i.B], s.v[i.C], i)
        assert len(s.v[i.D]) == 16, name


def half3(f):
    return lambda a, b, c, i: un([f(x, y, z) for x, y, z in zip(els(a, 2), els(b, 2), els(c, 2))], 2)


def msum(n, ea, eb, ec, fin):
    def f(a, b, c, i):
        p, k = [x * y for x, y in zip(ea(a, n), eb(b, n))], 4 // n
        return un([fin(sum(p[w * k:(w + 1) * k]) + z) for w, z in enumerate(ec(c, 4))], 4)
    return f


vaop(32, 'vmhaddshs', half3(lambda a, b, c: ssat((a * b >> 15) + c, 2)))
vaop(33, 'vmhraddshs', half3(lambda a, b, c: ssat((a * b + 0x4000 >> 15) + c, 2)))
vaop(34, 'vmladduhm', half3(lambda a, b, c: a * b + c))
vaop(36, 'vmsumubm', msum(1, el, el, el, lambda x: x))
vaop(37, 'vmsummbm', msum(1, els, el, els, lambda x: x))
vaop(38, 'vmsumuhm', msum(2, el, el, el, lambda x: x))
vaop(39, 'vmsumuhs', msum(2, el, el, el, lambda x: usat(x, 4)))
vaop(40, 'vmsumshm', msum(2, els, els, els, lambda x: x))
vaop(41, 'vmsumshs', msum(2, els, els, els, lambda x: ssat(x, 4)))
vaop(42, 'vsel', lambda a, b, c, i: U(Q(a) & ~Q(c) | Q(b) & Q(c)))
vaop(43, 'vperm', lambda a, b, c, i: bytes((a + b)[x & 31] for x in c))
vaop(44, 'vsldoi', lambda a, b, c, i: (a + b)[i.C & 15:(i.C & 15) + 16])


# ------------------------------------------------------------------ AltiVec, single precision: always round to nearest.
# NJ = 0 is Java mode, which keeps denormals and is what the port implements. 1 turns denormal results into zeros of the
# same sign, as QEMU does after reset; only qemu_check.py uses it. `tol` holds the error bounds the manual gives.
NJ = 0


def fz(x):
    return x & SP.sign if NJ and not x & SP.inf else x


def vfop(k, name, fn, tol=('nan', 0), kind='vf'):
    @op(k, name, kind)
    def h(s, i):
        a, b, c = el(s.v[i.A], 4), el(s.v[i.B], 4), el(s.v[i.C], 4)
        s.v[i.D] = un([fz(fn(a[k], b[k], c[k])) for k in range(4)], 4)
        s.tol['v', i.D] = tol


vfop(('va', 46), 'vmaddfp', lambda a, b, c: f_muladd(a, c, b, SP))
vfop(('va', 47), 'vnmsubfp', lambda a, b, c: f_neg(f_muladd(a, c, b, SP, neg_b=True), SP))
vfop(('vx', 10), 'vaddfp', lambda a, b, c: f_add(a, b, SP))
vfop(('vx', 74), 'vsubfp', lambda a, b, c: f_add(a, b, SP, neg_b=True))


def pick(a, b, sign):  # a NaN operand gives a NaN; +0 counts as larger than -0
    if is_nan(a, SP) or is_nan(b, SP):
        return SP.defnan
    return max(a, b, key=lambda x: (sign * f_key(x, SP), sign * -(x >> 31)))


vfop(('vx', 1034), 'vmaxfp', lambda a, b, c: pick(a, b, 1))
vfop(('vx', 1098), 'vminfp', lambda a, b, c: pick(a, b, -1))
for _x, _n, _m in [(522, 'vrfin', 0), (586, 'vrfiz', 1), (650, 'vrfip', 2), (714, 'vrfim', 3)]:
    vfop(('vx', _x), _n, (lambda m: lambda a, b, c: f_rint(b, SP, m))(_m))
vfop(('vx', 266), 'vrefp', lambda a, b, c: f_div(0x3F800000, b, SP), ('rel', 12))
vfop(('vx', 330), 'vrsqrtefp', lambda a, b, c: f_rsqrt(b, SP), ('rel', 12))


def of_float(x):
    n, d = abs(x).as_integer_ratio()
    return pack(int(x < 0), n, 1 - d.bit_length(), SP)


def exp2(b):
    k, s, m, e = unpack(b, SP)
    if k == 'nan':
        return SP.defnan
    if k == 'zero':
        return 0x3F800000
    x = (-1.0 if s else 1.0) * (math.inf if k == 'inf' else math.ldexp(m, e))
    return SP.inf if x >= 128 else 0 if x < -160 else of_float(2.0 ** x)


def log2(b):
    k, s, m, e = unpack(b, SP)
    if k == 'zero':
        return SP.sign | SP.inf
    if k == 'nan' or s:
        return SP.defnan
    return SP.inf if k == 'inf' else of_float(math.log2(m) + e)


vfop(('vx', 394), 'vexptefp', lambda a, b, c: exp2(b), ('rel', 4), 'vexp')
vfop(('vx', 458), 'vlogefp', lambda a, b, c: log2(b), ('abs', 5))


def vcvt(x, name, fn, kind):
    vop(x, name, kind, lambda s, i: un([fn(b, i.A) for b in el(s.v[i.B], 4)], 4))


vcvt(778, 'vcfux', lambda b, n: pack(0, b, -n, SP), 'vi')
vcvt(842, 'vcfsx', lambda b, n: pack(b >> 31, abs(sx(b, 32)), -n, SP), 'vi')
vcvt(906, 'vctuxs', lambda b, n: f_to_int(b, SP, 0, M32, 1, 0, n), 'vcvt')
vcvt(970, 'vctsxs', lambda b, n: f_to_int(b, SP, -(1 << 31), (1 << 31) - 1, 1, 0, n), 'vcvt')


def vcmp(x, name, n, e, fn, kind='vi'):
    @op(('vc', x), name, kind)
    def h(s, i):
        t = [fn(a, b) for a, b in zip(e(s.v[i.A], n), e(s.v[i.B], n))]
        s.v[i.D] = un([-1 if c else 0 for c in t], n)
        if i.w >> 10 & 1:
            s.crf(6, 8 * all(t) | 2 * (not any(t)))


for _o, _c, _n in [(0, 'b', 1), (64, 'h', 2), (128, 'w', 4)]:
    vcmp(6 + _o, f'vcmpequ{_c}', _n, el, lambda a, b: a == b)
    vcmp(518 + _o, f'vcmpgtu{_c}', _n, el, lambda a, b: a > b)
    vcmp(774 + _o, f'vcmpgts{_c}', _n, els, lambda a, b: a > b)
vcmp(198, 'vcmpeqfp', 4, el, lambda a, b: f_cmp(a, b, SP) == 'eq', 'vf')
vcmp(454, 'vcmpgefp', 4, el, lambda a, b: f_cmp(a, b, SP) in ('eq', 'gt'), 'vf')
vcmp(710, 'vcmpgtfp', 4, el, lambda a, b: f_cmp(a, b, SP) == 'gt', 'vf')


@op(('vc', 966), 'vcmpbfp', 'vf')
def _(s, i):
    t = []
    for a, b in zip(el(s.v[i.A], 4), el(s.v[i.B], 4)):
        le = f_cmp(a, b, SP) in ('lt', 'eq')
        ge = f_cmp(a, b ^ SP.sign, SP) in ('gt', 'eq')
        t.append((not le) << 31 | (not ge) << 30)
    s.v[i.D] = un(t, 4)
    if i.w >> 10 & 1:
        s.crf(6, 2 * (not any(t)))


# ------------------------------------------------------------------ vector memory
def lve(n):
    def f(s, i, ea):
        ea &= ~(n - 1)
        o = ea & 15
        s.v[i.D] = bytes(o) + s.load(ea, n).to_bytes(n, 'big') + bytes(16 - n - o)
        s.tol['v', i.D] = ('bytes', sum(1 << (15 - k) for k in range(o, o + n)))    # the other elements are undefined
    return f


def stve(n):
    def f(s, i, ea):
        ea &= ~(n - 1)
        s.store(ea, n, Q(s.v[i.S][ea & 15:(ea & 15) + n]))
    return f


def _lvx(s, i, ea):
    s.v[i.D] = U(s.load(ea & ~15, 16))


def _stvx(s, i, ea):
    s.store(ea & ~15, 16, Q(s.v[i.S]))


def _lvlx(s, i, ea):      # the bytes from ea up to the next quadword boundary, left justified
    n = 16 - (ea & 15)
    s.v[i.D] = s.load(ea, n).to_bytes(n, 'big') + bytes(16 - n)


def _lvrx(s, i, ea):      # the bytes from the quadword boundary up to ea, right justified
    n = ea & 15
    s.v[i.D] = U(s.load(ea - n, n) if n else 0)


def _stvlx(s, i, ea):
    for k in range(16 - (ea & 15)):
        s.store(ea + k, 1, s.v[i.S][k])


def _stvrx(s, i, ea):
    n = ea & 15
    for k in range(n):
        s.store(ea - n + k, 1, s.v[i.S][16 - n + k])


for _x, _n, _f in [(103, 'lvx', _lvx), (359, 'lvxl', _lvx), (7, 'lvebx', lve(1)), (39, 'lvehx', lve(2)), (71, 'lvewx', lve(4)),
                   (231, 'stvx', _stvx), (487, 'stvxl', _stvx), (135, 'stvebx', stve(1)), (167, 'stvehx', stve(2)), (199, 'stvewx', stve(4)),
                   (519, 'lvlx', _lvlx), (775, 'lvlxl', _lvlx), (551, 'lvrx', _lvrx), (807, 'lvrxl', _lvrx),
                   (647, 'stvlx', _stvlx), (903, 'stvlxl', _stvlx), (679, 'stvrx', _stvrx), (935, 'stvrxl', _stvrx),
                   (6, 'lvsl', lambda s, i, ea: s.v.__setitem__(i.D, bytes((ea & 15) + k for k in range(16)))),
                   (38, 'lvsr', lambda s, i, ea: s.v.__setitem__(i.D, bytes(16 - (ea & 15) + k for k in range(16))))]:
    memop((31, _x), _n, 'X', 16, _f, cls='vmem')


# ------------------------------------------------------------------ decoding
A_FORM = {18, 20, 21, 22, 23, 24, 25, 26, 28, 29, 30, 31}


def key(w):
    o = w >> 26
    if o in (19, 31):
        return (o, w >> 1 & 1023)
    if o == 30:
        return (o, w >> 1 & 15) if w >> 4 & 1 else (o, w >> 2 & 7)
    if o in (58, 62):
        return (o, w & 3)
    if o in (59, 63):
        a = w >> 1 & 31
        return (o, a) if a in A_FORM else (o, w >> 1 & 1023)
    if o == 4:
        if w & 32:
            return ('va', w & 63)
        return ('vc', w & 1023) if ('vc', w & 1023) in OPS else ('vx', w & 2047)
    return (o,)


def form(w):
    """name of the distinct instruction form, or None when the model does not know the word"""
    k = key(w)
    if k not in OPS or (w >> 26 in (59, 63) and w & 1):
        return None
    name, kind, _ = OPS[k]
    i, o = I(w, 0), w >> 26
    if o in (20, 21, 23, 30) or (o == 31 and kind == 'int' and (30 & ~k[1] or k[1] in RECORD)):
        name += '.' * (i.Rc if o != 31 or k[1] in RECORD else 0)
    if k[0] == 'vc':
        name += '.' * (w >> 10 & 1)
    if o in (20, 21, 23) and i.MB > i.ME:
        name += ' wrapped'
    if name in ('cmp', 'cmpl', 'cmpi', 'cmpli'):
        name += ' L=%d' % i.L
    if name in ('mfspr', 'mtspr', 'mftb'):
        name += ' %d' % i.SPR
    if name in ('mfcr', 'mtcrf') and w >> 20 & 1:
        name = {'mfcr': 'mfocrf', 'mtcrf': 'mtocrf'}[name]
    if name in ('tdi', 'twi', 'tw', 'td'):
        name += ' TO=%d' % i.TO
    if kind == 'br' and o != 17:
        name += (' BO=%d' % i.BO if o != 18 else '') + (' LK' if i.Rc else '') + (' AA' if o in (16, 18) and w & 2 else '')
    if (isinstance(kind, tuple) or name in ('addi', 'addis')) and i.A == 0:
        name += ' RA=0'
    return name


# opcode 31 instructions whose last bit is the record bit
RECORD = {266, 40, 104, 10, 8, 138, 136, 234, 232, 202, 200, 233, 73, 9, 235, 75, 11, 489, 457, 491, 459, 28, 60, 444, 412, 316, 284, 476, 124,
          26, 58, 954, 922, 986, 24, 536, 27, 539, 792, 794, 824, 826, 827}


def run(s, words, cia):
    """execute a straight sequence starting at cia"""
    for n, w in enumerate(words):
        i = I(w, cia + 4 * n)
        try:
            if OPS[key(w)][2](s, i):
                return s
        except Trap:
            s.log.append(-i.cia)           # negative: trapped at this address
            return s
    s.log.append(cia + 4 * len(words))
    return s
