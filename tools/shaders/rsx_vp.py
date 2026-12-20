"""RSX (NV40 family) vertex program: decode, disassemble, translate to GLSL 4.50.

One instruction is 128 bits, four big-endian words, and can issue a vector and a scalar operation together.
"""
import struct

VEC = ['NOP', 'MOV', 'MUL', 'ADD', 'MAD', 'DP3', 'DPH', 'DP4', 'DST', 'MIN', 'MAX', 'SLT', 'SGE', 'ARL', 'FRC', 'FLR',
       'SEQ', 'SFL', 'SGT', 'SLE', 'SNE', 'STR', 'SSG', 'ARR', 'ARA', 'TXL']
SCA = ['NOP', 'MOV', 'RCP', 'RCC', 'RSQ', 'EXP', 'LOG', 'LIT', 'BRA', 'BRI', 'CAL', 'CLI', 'RET', 'LG2', 'EX2', 'SIN',
       'COS', 'BRB', 'CLB', 'PSH', 'POP']
# operands consumed by each vector operation
VSRC = {'MOV': (0,), 'MUL': (0, 1), 'ADD': (0, 2), 'MAD': (0, 1, 2), 'DP3': (0, 1), 'DPH': (0, 1), 'DP4': (0, 1),
        'DST': (0, 1), 'MIN': (0, 1), 'MAX': (0, 1), 'SLT': (0, 1), 'SGE': (0, 1), 'ARL': (0,), 'FRC': (0,),
        'FLR': (0,), 'SEQ': (0, 1), 'SFL': (), 'SGT': (0, 1), 'SLE': (0, 1), 'SNE': (0, 1), 'STR': (), 'SSG': (0,),
        'ARR': (0,), 'ARA': (), 'TXL': (0,)}
# TEX9 shares output 6 with the point size: shown by 11 shipped program pairs and their SHO output masks.
OUTS = ['HPOS', 'COL0', 'COL1', 'BFC0', 'BFC1', 'FOGC', 'TEX9'] + ['TEX%d' % i for i in range(9)]
CC = ['FL', 'LT', 'EQ', 'LE', 'GT', 'NE', 'GE', 'TR']
XYZW = 'xyzw'


class Unhandled(Exception):
    pass


def bits(v, lo, n):
    return v >> lo & ((1 << n) - 1)


class Src:
    def __init__(self, v, absolute):
        self.type = bits(v, 0, 2)              # 1 temporary, 2 input, 3 constant
        self.tmp = bits(v, 2, 6)
        self.swz = [bits(v, 14, 2), bits(v, 12, 2), bits(v, 10, 2), bits(v, 8, 2)]
        self.neg = bits(v, 16, 1)
        self.abs = absolute


class Inst:
    def __init__(self, w):
        a, b, c, d = w
        self.addr_swz = bits(a, 0, 2)
        self.cc_swz = [bits(a, 8, 2), bits(a, 6, 2), bits(a, 4, 2), bits(a, 2, 2)]
        self.cc = bits(a, 10, 3)
        self.cc_test = bits(a, 13, 1)
        self.cc_set = bits(a, 14, 1) | bits(a, 29, 1)
        self.vtmp = bits(a, 15, 6)
        self.addr_reg = bits(a, 24, 1)
        self.cc_reg = bits(a, 25, 1)
        self.sat = bits(a, 26, 1)
        self.index_input = bits(a, 27, 1)
        self.vec_out = bits(a, 30, 1)
        self.unk = bits(a, 28, 1) << 1 | bits(a, 31, 1)
        self.input = bits(b, 8, 4)
        self.const = bits(b, 12, 10)
        v, s = bits(b, 22, 5), bits(b, 27, 5)
        self.vec = VEC[v] if v < len(VEC) else 'V%02X' % v
        self.sca = SCA[s] if s < len(SCA) else 'S%02X' % s
        self.end = bits(d, 0, 1)
        self.index_const = bits(d, 1, 1)
        self.dst = bits(d, 2, 5)
        self.stmp = bits(d, 7, 6)
        self.vmask = [bits(d, 16, 1), bits(d, 15, 1), bits(d, 14, 1), bits(d, 13, 1)]
        self.smask = [bits(d, 20, 1), bits(d, 19, 1), bits(d, 18, 1), bits(d, 17, 1)]
        self.src = [Src(bits(b, 0, 8) << 9 | bits(c, 23, 9), bits(a, 21, 1)),
                    Src(bits(c, 6, 17), bits(a, 22, 1)),
                    Src(bits(c, 0, 6) << 11 | bits(d, 21, 11), bits(a, 23, 1))]
        self.target = bits(c, 0, 6) << 3 | bits(d, 29, 3)


def decode(code):
    return [Inst(struct.unpack_from('>4I', code, i)) for i in range(0, len(code), 16)]


def mask_s(m):
    return ''.join(XYZW[i] for i in range(4) if m[i])


def disasm(code):
    out = []
    for n, i in enumerate(decode(code)):
        def src(k):
            s = i.src[k]
            idx = '+A%d.%s' % (i.addr_reg, XYZW[i.addr_swz])
            r = {1: 'R%d' % s.tmp, 2: 'v[%d%s]' % (i.input, idx if i.index_input else ''),
                 3: 'c[%d%s]' % (i.const, idx if i.index_const else '')}.get(s.type, '?')
            z = ''.join(XYZW[c] for c in s.swz)
            r += '' if z == 'xyzw' else '.' + (z[0] if len(set(z)) == 1 else z)
            return ('-' if s.neg else '') + ('|%s|' % r if s.abs else r)
        cc = '' if i.cc == 7 and not i.cc_test else '(%s%d.%s)' % (CC[i.cc], i.cc_reg, ''.join(XYZW[c] for c in i.cc_swz))
        suf = ('C%d' % i.cc_reg if i.cc_set else '') + ('_SAT' if i.sat else '')
        o = 'o[%s]' % (OUTS[i.dst] if i.dst < len(OUTS) else i.dst)
        if i.vec != 'NOP':
            d = []
            if i.vec_out and i.dst != 31:
                d.append(o)
            if i.vtmp != 63:
                d.append(('A%d' if i.vec in ('ARL', 'ARR', 'ARA') else 'R%d') % i.vtmp)
            out.append('%3d  %s%s %s%s.%s%s' % (n, i.vec, suf, cc, '+'.join(d) or 'RC', mask_s(i.vmask),
                                               ''.join(', ' + src(k) for k in VSRC.get(i.vec, (0, 1, 2)))))
        if i.sca != 'NOP':
            if i.sca in ('BRA', 'BRI', 'CAL', 'CLI', 'RET', 'BRB', 'CLB'):
                out.append('%3d  %s %s %d' % (n, i.sca, cc, i.target))
            else:
                d = [] if i.stmp == 63 else ['R%d' % i.stmp]
                if not i.vec_out and i.dst != 31:
                    d.append(o)
                out.append('%3d  %s%s %s%s.%s, %s' % (n, i.sca, suf, cc, '+'.join(d) or 'RC', mask_s(i.smask), src(2)))
    return '\n'.join(out)


HEADER = '''#version 450
// Guest transform constants, already converted to host byte order by the runtime.
layout(std430, set = 0, binding = 0) readonly buffer VertexConstants { vec4 vc[512]; };
// Fixed-function state that follows the last vertex stage on RSX.
layout(std140, set = 0, binding = 1) uniform VertexState { vec4 clip_scale; vec4 clip_offset; };
'''


def glsl(code, reads=()):
    """reads: inputs of the fragment program it is linked with. Vulkan needs a matching output for each of them,
    RSX does not, so the ones this program never writes are output as (0, 0, 0, 1).
    Literal constants are uploaded into c[] with the rest, so the code needs no special case for them."""
    insts = decode(code)
    body, temps, ins, outs, addr, ccs = [], set(), set(), set(), set(), set()
    for n, i in enumerate(insts):
        if i.unk:
            raise Unhandled('VP unknown bits %d' % i.unk)

        def src(k):
            s = i.src[k]
            # An index is relative to A0/A1; clamp because RSX cannot read outside the 512 slots either.
            idx = 'a%d.%s' % (i.addr_reg, XYZW[i.addr_swz])
            if s.type == 1:
                temps.add(s.tmp)
                r = 'r%d' % s.tmp
            elif s.type == 2:
                if i.index_input:
                    raise Unhandled('VP indexed input')
                ins.add(i.input)
                r = 'v%d' % i.input
            elif s.type == 3:
                if i.index_const:
                    addr.add(i.addr_reg)
                    r = 'vc[(%d + %s) & 511]' % (i.const, idx)
                else:
                    r = 'vc[%d]' % i.const
            else:
                raise Unhandled('VP source type 0')
            z = ''.join(XYZW[c] for c in s.swz)
            r += '' if z == 'xyzw' else '.' + z
            if s.abs:
                r = 'abs(%s)' % r
            return '(-%s)' % r if s.neg else r

        def write(dsts, mask, val, set_cc):
            m = mask_s(mask)
            body.append('  t = %s;' % (('clamp(%s, 0.0, 1.0)' % val) if i.sat else val))
            targets = list(dsts)
            if set_cc:
                ccs.add(i.cc_reg)
                targets.append('cc%d' % i.cc_reg)
            for d in targets:
                if i.cc == 7 or not i.cc_test:
                    if m:
                        body.append('  %s.%s = t.%s;' % (d, m, m))
                elif i.cc:
                    ccs.add(i.cc_reg)
                    for c in range(4):
                        if mask[c]:
                            body.append('  if (cc%d.%s %s 0.0) %s.%s = t.%s;' % (
                                i.cc_reg, XYZW[i.cc_swz[c]], ['', '<', '==', '<=', '>', '!=', '>='][i.cc],
                                d, XYZW[c], XYZW[c]))

        pending = []
        if i.vec != 'NOP':
            if i.vec not in VSRC or i.vec in ('ARA', 'TXL'):
                raise Unhandled('VP ' + i.vec)
            s = {k: src(k) for k in VSRC[i.vec]}
            a, b, c = s.get(0), s.get(1), s.get(2)
            if i.vec in ('ARL', 'ARR'):
                addr.add(i.vtmp)
                if i.cc_test and i.cc != 7:
                    raise Unhandled('VP conditional ' + i.vec)
                m = mask_s(i.vmask)
                pending.append(('raw', '  a%d.%s = ivec4(%s(%s)).%s;' % (
                    i.vtmp, m, 'floor' if i.vec == 'ARL' else 'roundEven', a, m)))
            else:
                cmp_ = {'SLT': 'lessThan', 'SGE': 'greaterThanEqual', 'SEQ': 'equal', 'SGT': 'greaterThan',
                        'SLE': 'lessThanEqual', 'SNE': 'notEqual'}
                if i.vec in cmp_:
                    e = 'vec4(%s(%s, %s))' % (cmp_[i.vec], a, b)
                else:
                    e = {'MOV': '{0}', 'MUL': 'mul0({0}, {1})', 'ADD': '{0} + {2}', 'MAD': 'mul0({0}, {1}) + {2}',
                         'DP3': 'vec4(dot3({0}, {1}))', 'DP4': 'vec4(dot4({0}, {1}))',
                         'DPH': 'vec4(dot3({0}, {1}) + ({1}).w)', 'DST': 'dst({0}, {1})',
                         'MIN': 'min({0}, {1})', 'MAX': 'max({0}, {1})', 'FRC': 'fract({0})', 'FLR': 'floor({0})',
                         'SFL': 'vec4(0.0)', 'STR': 'vec4(1.0)', 'SSG': 'sign({0})'}[i.vec].format(a, b, c)
                d = []
                if i.vec_out and i.dst != 31:
                    outs.add(i.dst)
                    d.append('o%d' % i.dst)
                if i.vtmp != 63:
                    temps.add(i.vtmp)
                    d.append('r%d' % i.vtmp)
                pending.append(('op', d, i.vmask, e))
        if i.sca != 'NOP':
            x = '(%s).x' % src(2)
            table = {'MOV': src(2), 'RCP': 'vec4(1.0 / %s)' % x, 'RCC': 'vec4(rcc(%s))' % x,
                     'RSQ': 'vec4(inversesqrt(abs(%s)))' % x, 'EXP': 'exp_(%s)' % x, 'LOG': 'log_(%s)' % x,
                     'LIT': 'lit(%s)' % src(2), 'LG2': 'vec4(log2(abs(%s)))' % x, 'EX2': 'vec4(exp2(%s))' % x,
                     'SIN': 'vec4(sin(%s))' % x, 'COS': 'vec4(cos(%s))' % x}
            if i.sca not in table:
                raise Unhandled('VP ' + i.sca)
            d = []
            if i.stmp != 63:
                temps.add(i.stmp)
                d.append('r%d' % i.stmp)
            if not i.vec_out and i.dst != 31:
                outs.add(i.dst)
                d.append('o%d' % i.dst)
            pending.append(('op', d, i.smask, table[i.sca]))
        # Both halves read their operands before either writes.
        if len(pending) == 2:
            body.append('  t2 = %s;' % pending[1][3])
            pending[1] = pending[1][:3] + ('t2',)
        for k, p in enumerate(pending):
            if p[0] == 'raw':
                body.append(p[1])
            else:
                # with both units active the vector result drives the condition code
                write(p[1], p[2], p[3], i.cc_set and k == 0)
        if i.end:
            break
    src_ = [HEADER]
    src_ += ['layout(location = %d) in vec4 v%d;' % (k, k) for k in sorted(ins)]
    loc = {1: 1, 2: 2, 5: 3}                       # fragment input numbers: COL0 1, COL1 2, FOGC 3, TEXn 4+n
    loc.update({7 + k: 4 + k for k in range(9)})
    loc[6] = 13
    loc.update({3: 14, 4: 15})                     # back colours, selected in the fragment stage
    outs |= {k for k, l in loc.items() if l in reads}
    for k in sorted(outs):
        if k in loc:
            src_.append('layout(location = %d) out vec4 f%d;' % (loc[k], k))
    src_.append(FUNCS)
    src_.append('void main() {\n  vec4 t = vec4(0.0), t2 = vec4(0.0);')
    src_ += ['  vec4 r%d = vec4(0.0);' % k for k in sorted(temps)]
    src_ += ['  vec4 o%d = vec4(0.0, 0.0, 0.0, 1.0);' % k for k in sorted(outs | {0})]
    src_ += ['  ivec4 a%d = ivec4(0);' % k for k in sorted(addr)]
    src_ += ['  vec4 cc%d = vec4(0.0);' % k for k in sorted(ccs)]
    src_ += body
    src_ += ['  f%d = o%d;' % (k, k) for k in sorted(outs) if k in loc]
    # RSX clips -w..w and then applies the viewport scale/offset registers; clip_* fold that into Vulkan's 0..w.
    src_.append('  gl_Position = o0 * clip_scale + o0.w * clip_offset;')
    src_.append('}')
    return '\n'.join(src_) + '\n', dict(inputs=sorted(ins), outputs=sorted(outs))


FUNCS = '''
// The NV_vertex_program rule "0 * anything = 0" (also infinity and NaN). Assumed for RSX, not measured,
// hence the specialization constant.
layout(constant_id = 0) const bool ZERO_WINS = true;
vec4 mul0(vec4 a, vec4 b) {
  return ZERO_WINS ? mix(a * b, vec4(0.0), bvec4(vec4(equal(a, vec4(0.0))) + vec4(equal(b, vec4(0.0))))) : a * b;
}
float dot3(vec4 a, vec4 b) { vec4 m = mul0(a, b); return m.x + m.y + m.z; }
float dot4(vec4 a, vec4 b) { vec4 m = mul0(a, b); return m.x + m.y + m.z + m.w; }
vec4 dst(vec4 a, vec4 b) { return vec4(1.0, a.y * b.y, a.z, b.w); }
float rcc(float x) {
  float r = 1.0 / x;
  return r < 0.0 ? clamp(r, -1.884467e+19, -5.42101e-20) : clamp(r, 5.42101e-20, 1.884467e+19);
}
vec4 exp_(float x) { return vec4(exp2(floor(x)), fract(x), exp2(x), 1.0); }
vec4 log_(float x) {
  float l = log2(abs(x)), e = floor(l);
  return vec4(e, abs(x) / exp2(e), l, 1.0);
}
vec4 lit(vec4 s) {
  float p = clamp(s.w, -127.9961, 127.9961);
  return vec4(1.0, max(s.x, 0.0), s.x > 0.0 ? pow(max(s.y, 0.0), p) : 0.0, 1.0);
}
'''
