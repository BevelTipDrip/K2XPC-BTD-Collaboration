"""Exact IEEE-754 arithmetic on encodings (Python integers), one explicit rounding per operation.

Independent of the host FPU, so it can judge the x86 code. NaN results are the PowerPC default NaN.
"""
from math import isqrt


class Fmt:
    def __init__(s, ebits, mbits):
        s.eb, s.mb = ebits, mbits
        s.bias = (1 << (ebits - 1)) - 1
        s.emin = 1 - s.bias - mbits      # exponent of the least significant bit of a denormal
        s.emax = s.bias
        s.sign = 1 << (ebits + mbits)
        s.inf = ((1 << ebits) - 1) << mbits
        s.qbit = 1 << (mbits - 1)
        s.defnan = s.inf | s.qbit


DP, SP = Fmt(11, 52), Fmt(8, 23)


def unpack(b, F):
    """-> (class, sign, mantissa, exponent) with value = mantissa * 2**exponent"""
    s = 1 if b & F.sign else 0
    e = b >> F.mb & ((1 << F.eb) - 1)
    m = b & ((1 << F.mb) - 1)
    if e == (1 << F.eb) - 1:
        return ('nan' if m else 'inf', s, m, 0)
    if e == 0:
        return ('zero' if not m else 'fin', s, m, F.emin)
    return ('fin', s, m | 1 << F.mb, e - F.bias - F.mb)


def is_nan(b, F):
    return b & (F.sign - 1) > F.inf


def rnd_up(mode, sign, lsb, half, rest):
    """modes are FPSCR[RN]: 0 nearest even, 1 toward zero, 2 toward +inf, 3 toward -inf"""
    if mode == 0:
        return bool(half and (rest or lsb))
    if mode == 1:
        return False
    return bool(half or rest) and bool(sign) == (mode == 3)


def pack(sign, m, e, F, mode=0, sticky=False):
    """correctly rounded encoding of (-1)^sign * m * 2^e (plus a little more when sticky)"""
    sb = F.sign if sign else 0
    if m == 0:
        assert not sticky
        return sb
    up = max(0, F.mb + 4 - m.bit_length())
    m, e = m << up, e - up
    top = m.bit_length() - 1 + e                      # exponent of the leading bit
    lsb_e = max(top - F.mb, F.emin)
    sh = lsb_e - e                                    # always positive: m has spare bits
    q, r = m >> sh, m & ((1 << sh) - 1)
    half = r >> (sh - 1) & 1
    rest = bool(r & ((1 << (sh - 1)) - 1)) or sticky
    if rnd_up(mode, sign, q & 1, half, rest):
        q += 1
    if q.bit_length() > F.mb + 1:
        q >>= 1
        lsb_e += 1
    if q >> F.mb == 0:
        return sb | q
    ex = lsb_e + F.mb
    if ex > F.emax:
        away = mode == 0 or (mode == 2 and not sign) or (mode == 3 and sign)
        return sb | (F.inf if away else F.inf - 1)
    return sb | (ex + F.bias) << F.mb | (q & ((1 << F.mb) - 1))


def f_round(b, Fi, Fo, mode=0):
    c, s, m, e = unpack(b, Fi)
    if c == 'nan':
        return Fo.defnan
    if c == 'inf':
        return (Fo.sign if s else 0) | Fo.inf
    return pack(s, m, e, Fo, mode)


def _sum(ka, sa, ma, ea, kb, sb, mb, eb, Fo, mode):
    if ka == 'inf' or kb == 'inf':
        if ka == kb and sa != sb:
            return Fo.defnan
        return (Fo.sign if (sa if ka == 'inf' else sb) else 0) | Fo.inf
    e = min(ea, eb)
    v = (-1) ** sa * (ma << (ea - e)) + (-1) ** sb * (mb << (eb - e))
    if v == 0:
        if sa == sb:
            return Fo.sign if sa else 0
        return Fo.sign if mode == 3 else 0
    return pack(int(v < 0), abs(v), e, Fo, mode)


def f_add(a, b, F, Fo=None, mode=0, neg_b=False):
    Fo = Fo or F
    if is_nan(a, F) or is_nan(b, F):
        return Fo.defnan
    ka, sa, ma, ea = unpack(a, F)
    kb, sb, mb, eb = unpack(b, F)
    return _sum(ka, sa, ma, ea, kb, sb ^ int(neg_b), mb, eb, Fo, mode)


def f_mul(a, c, F, Fo=None, mode=0):
    Fo = Fo or F
    if is_nan(a, F) or is_nan(c, F):
        return Fo.defnan
    ka, sa, ma, ea = unpack(a, F)
    kc, sc, mc, ec = unpack(c, F)
    if 'inf' in (ka, kc):
        return Fo.defnan if 'zero' in (ka, kc) else (Fo.sign if sa ^ sc else 0) | Fo.inf
    return pack(sa ^ sc, ma * mc, ea + ec, Fo, mode)


def f_muladd(a, c, b, F, Fo=None, mode=0, neg_b=False):
    """a * c + b with one rounding"""
    Fo = Fo or F
    if is_nan(a, F) or is_nan(b, F) or is_nan(c, F):
        return Fo.defnan
    ka, sa, ma, ea = unpack(a, F)
    kc, sc, mc, ec = unpack(c, F)
    kb, sb, mb, eb = unpack(b, F)
    kp = 'fin'
    if 'inf' in (ka, kc):
        if 'zero' in (ka, kc):
            return Fo.defnan
        kp = 'inf'
    return _sum(kp, sa ^ sc, ma * mc, ea + ec, kb, sb ^ int(neg_b), mb, eb, Fo, mode)


def f_div(a, b, F, Fo=None, mode=0):
    Fo = Fo or F
    if is_nan(a, F) or is_nan(b, F):
        return Fo.defnan
    ka, sa, ma, ea = unpack(a, F)
    kb, sb, mb, eb = unpack(b, F)
    s = sa ^ sb
    sg = Fo.sign if s else 0
    if ka == kb and ka in ('inf', 'zero'):
        return Fo.defnan
    if ka == 'inf' or kb == 'zero':
        return sg | Fo.inf
    if kb == 'inf' or ka == 'zero':
        return sg
    k = 200
    q, r = divmod(ma << k, mb)
    return pack(s, q, ea - eb - k, Fo, mode, r != 0)


def f_sqrt(b, F, Fo=None, mode=0):
    Fo = Fo or F
    k, s, m, e = unpack(b, F)
    if k == 'nan':
        return Fo.defnan
    if k == 'zero':
        return Fo.sign if s else 0
    if s:
        return Fo.defnan
    if k == 'inf':
        return Fo.inf
    if e & 1:
        m, e = m << 1, e - 1
    m, e = m << 240, e - 240
    r = isqrt(m)
    return pack(0, r, e // 2, Fo, mode, r * r != m)


def f_rsqrt(b, F, Fo=None):
    Fo = Fo or F
    k, s, m, e = unpack(b, F)
    if k == 'zero':
        return (Fo.sign if s else 0) | Fo.inf
    if k == 'nan' or s:
        return Fo.defnan
    if k == 'inf':
        return 0
    if e & 1:
        m, e = m << 1, e - 1
    return pack(0, isqrt((1 << 400) // m), -200 - e // 2, Fo, 0, True)


def f_neg(b, F):
    return b if is_nan(b, F) else b ^ F.sign


def f_key(b, F):
    """ordering key for non-NaN values; both zeros give 0"""
    v = b & (F.sign - 1)
    return -v if b & F.sign else v


def f_cmp(a, b, F):
    if is_nan(a, F) or is_nan(b, F):
        return 'un'
    x, y = f_key(a, F), f_key(b, F)
    return 'lt' if x < y else 'gt' if x > y else 'eq'


def f_to_int(b, F, lo, hi, mode, nan, scale=0):
    """value * 2^scale rounded to an integer and saturated"""
    k, s, m, e = unpack(b, F)
    if k == 'nan':
        return nan
    if k == 'inf':
        return lo if s else hi
    e += scale
    if e >= 0:
        q = m << min(e, 200)
    else:
        sh = -e
        q, r = m >> sh, m & ((1 << sh) - 1)
        if rnd_up(mode, s, q & 1, r >> (sh - 1) & 1, bool(r & ((1 << (sh - 1)) - 1))):
            q += 1
    v = -q if s else q
    return max(lo, min(hi, v))


def f_rint(b, F, mode):
    k, s, m, e = unpack(b, F)
    if k == 'nan':
        return b | F.qbit
    if k != 'fin' or e >= 0:
        return b
    big = 1 << 2000
    return pack(s, abs(f_to_int(b, F, -big, big, mode, 0)), 0, F)


# The load/store conversions are not arithmetic: bits are rearranged, nothing is rounded or quieted.
def single_to_double(w):
    s, e, m = w >> 31, w >> 23 & 255, w & 0x7FFFFF
    if e == 255:
        return s << 63 | 2047 << 52 | m << 29
    if e == 0:
        return pack(s, m, -149, DP)
    return s << 63 | (e + 896) << 52 | m << 29


def double_to_single(d):
    """None where the ISA leaves the result undefined"""
    e = d >> 52 & 2047
    if e > 896 or d & ((1 << 63) - 1) == 0:
        return (d >> 62 & 3) << 30 | (d >> 29 & 0x3FFFFFFF)
    if e >= 874:
        frac = ((d & ((1 << 52) - 1)) | 1 << 52) >> (897 - e)
        return (d >> 63) << 31 | (frac >> 29 & 0x7FFFFF)
    return None
