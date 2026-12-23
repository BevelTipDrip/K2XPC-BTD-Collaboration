"""RSX (NV40 family) fragment program: decode, disassemble, translate to GLSL 4.50.

One instruction is 128 bits: four words, each stored with its 16-bit halves swapped. An instruction that reads a
constant is followed by a 16-byte quad holding that constant (also half-swapped); the engine patches it in place.
"""
import struct

OPS = {0x00: 'NOP', 0x01: 'MOV', 0x02: 'MUL', 0x03: 'ADD', 0x04: 'MAD', 0x05: 'DP3', 0x06: 'DP4', 0x07: 'DST',
       0x08: 'MIN', 0x09: 'MAX', 0x0A: 'SLT', 0x0B: 'SGE', 0x0C: 'SLE', 0x0D: 'SGT', 0x0E: 'SNE', 0x0F: 'SEQ',
       0x10: 'FRC', 0x11: 'FLR', 0x12: 'KIL', 0x13: 'PK4', 0x14: 'UP4', 0x15: 'DDX', 0x16: 'DDY', 0x17: 'TEX',
       0x18: 'TXP', 0x19: 'TXD', 0x1A: 'RCP', 0x1B: 'RSQ', 0x1C: 'EX2', 0x1D: 'LG2', 0x1E: 'LIT', 0x1F: 'LRP',
       0x20: 'STR', 0x21: 'SFL', 0x22: 'COS', 0x23: 'SIN', 0x24: 'PK2', 0x25: 'UP2', 0x26: 'POW', 0x27: 'PKB',
       0x28: 'UPB', 0x29: 'PK16', 0x2A: 'UP16', 0x2B: 'BEM', 0x2C: 'PKG', 0x2D: 'UPG', 0x2E: 'DP2A', 0x2F: 'TXL',
       0x31: 'TXB', 0x33: 'TEXBEM', 0x34: 'TXPBEM', 0x35: 'BEMLUM', 0x36: 'REFL', 0x37: 'TIMESWTEX', 0x38: 'DP2',
       0x39: 'NRM', 0x3A: 'DIV', 0x3B: 'DIVSQ', 0x3C: 'LIF', 0x3D: 'FENCT', 0x3E: 'FENCB',
       0x40: 'BRK', 0x41: 'CAL', 0x42: 'IFE', 0x43: 'LOOP', 0x44: 'REP', 0x45: 'RET'}
NSRC = {k: 1 for k in 'MOV FRC FLR PK4 UP4 DDX DDY TEX TXP RCP RSQ EX2 LG2 LIT COS SIN PK2 UP2 PKB UPB PK16 UP16 PKG UPG '
        'NRM LIF'.split()}
NSRC.update({k: 2 for k in 'MUL ADD DP3 DP4 DST MIN MAX SLT SGE SLE SGT SNE SEQ POW TXL TXB REFL DP2 DIV DIVSQ'.split()})
NSRC.update({k: 3 for k in 'MAD LRP DP2A TXD BEM TEXBEM TXPBEM BEMLUM'.split()})
NSRC.update({k: 0 for k in 'NOP KIL STR SFL FENCT FENCB BRK CAL IFE LOOP REP RET'.split()})
INPUTS = ['WPOS', 'COL0', 'COL1', 'FOGC'] + ['TEX%d' % i for i in range(10)] + ['FACE']
CC = ['FL', 'LT', 'EQ', 'LE', 'GT', 'NE', 'GE', 'TR']
SCALE = {1: 2.0, 2: 4.0, 3: 8.0, 5: 0.5, 6: 0.25, 7: 0.125}
PREC = ['', 'H', 'X', 'B']
PACK = ('PK4', 'PK2', 'PKB', 'PK16', 'PKG')
UNPACK = ('UP4', 'UP2', 'UPB', 'UP16', 'UPG')
TEXOPS = ('TEX', 'TXP', 'TXL', 'TXB', 'TXD')
XYZW = 'xyzw'


class Unhandled(Exception):
    pass


def bits(v, lo, n):
    return v >> lo & ((1 << n) - 1)


def words(code, i):
    return [(w << 16 | w >> 16) & 0xFFFFFFFF for w in struct.unpack_from('>4I', code, 16 * i)]


class Src:
    def __init__(self, w, k):
        self.type = bits(w, 0, 2)              # 0 temporary, 1 input, 2 inline constant
        self.reg = bits(w, 2, 6)
        self.half = bits(w, 8, 1)
        self.swz = [bits(w, 9 + 2 * i, 2) for i in range(4)]
        self.neg = bits(w, 17, 1)
        self.abs = bits(w, 29, 1) if k == 0 else bits(w, 18, 1)


class Inst:
    def __init__(self, w, quad):
        self.quad = quad
        a, b, c, d = w
        self.end = bits(a, 0, 1)
        self.dst = bits(a, 1, 6)
        self.half = bits(a, 7, 1)
        self.cc_set = bits(a, 8, 1)
        self.mask = [bits(a, 9 + i, 1) for i in range(4)]
        self.input = bits(a, 13, 4)
        self.tex = bits(a, 17, 4)
        self.bx2 = bits(a, 21, 1)
        self.prec = bits(a, 22, 2)
        self.opcode = bits(a, 24, 6) | bits(c, 31, 1) << 6
        self.op = OPS.get(self.opcode, 'OP%02X' % self.opcode)
        self.no_dst = bits(a, 30, 1)
        self.sat = bits(a, 31, 1)
        self.cc = bits(b, 18, 3)
        self.cc_swz = [bits(b, 21 + 2 * i, 2) for i in range(4)]
        self.cc_dst = bits(b, 30, 1)
        self.cc_src = bits(b, 31, 1)
        self.src = [Src(b, 0), Src(c, 1), Src(d, 2)]
        self.src_prec = [bits(c, 19 + 3 * i, 3) for i in range(3)]   # 0 none, 1 half, 2 -2..2, 3 -1..1, 4 0..1, 5 no limit
        self.scale = bits(c, 28, 3)
        self.raw = w
        self.addr = bits(d, 19, 11)
        self.indexed = bits(d, 30, 1)
        self.persp = bits(d, 31, 1)
        self.nsrc = NSRC.get(self.op, 3)
        branch = self.opcode >= 0x40
        self.else_ = c & 0x7FFFFFFF if self.op == 'IFE' else None
        self.target = d & 0x7FFFFFFF if branch else None      # in 32-bit words from the start of the program
        self.loop = (bits(c, 2, 8), bits(c, 10, 8), bits(c, 19, 8)) if self.op in ('LOOP', 'REP') else None
        self.const = None                                     # quad index of the inline constant
        if not branch and any(s.type == 2 for s in self.src[:self.nsrc]):
            self.const = quad + 1


def decode(code):
    out, i, n = [], 0, len(code) // 16
    while i < n:
        x = Inst(words(code, i), i)
        out.append(x)
        i += 1 if x.const is None else 2
        if x.const is not None and x.const >= n:
            raise Unhandled('FP constant past the end')
        if x.end:
            break
    return out, i


def const(code, quad):
    return [struct.unpack('<f', struct.pack('<I', w))[0] for w in words(code, quad)]


def swz(s):
    return ''.join(XYZW[c] for c in s)


def disasm(code, patched=None, label=str):
    out, lines = decode(code)[0], []
    patched = patched or {}
    for i in out:
        def src(k):
            s = i.src[k]
            if s.type == 0:
                r = '%s%d' % ('RH'[s.half], s.reg)
            elif s.type == 1:
                r = 'f[%s]' % (INPUTS[i.input] if i.input < len(INPUTS) else i.input) + ('/w' if i.persp else '')
            else:
                p = patched.get(i.const)
                r = 'c<%s[%d]>' % (label(p[0]), p[1]) if p else '{%s}' % ', '.join('%g' % v for v in const(code, i.const))
            z = swz(s.swz)
            r += '' if z == 'xyzw' else '.' + (z[0] if len(set(z)) == 1 else z)
            return ('-' if s.neg else '') + ('|%s|' % r if s.abs else r)
        m = ''.join(XYZW[c] for c in range(4) if i.mask[c])
        cc = '' if i.cc == 7 else ' (%s%d.%s)' % (CC[i.cc], i.cc_src, swz(i.cc_swz))
        name = i.op + PREC[i.prec] + ('C%d' % i.cc_dst if i.cc_set else '') + ('_SAT' if i.sat else '') + \
            ('_BX2' if i.bx2 else '') + ('_x%g' % SCALE.get(i.scale, -1) if i.scale and i.opcode < 0x40 else '')
        if i.opcode >= 0x40 or i.op in ('KIL', 'NOP', 'FENCT', 'FENCB'):
            t = '' if i.target is None else ' else %s end %d' % (i.else_ // 4 if i.else_ is not None else '-', i.target // 4)
            lines.append('%3d  %s%s%s%s' % (i.quad, name, cc, t, ' %s' % (i.loop,) if i.loop else ''))
        else:
            d = 'RC' if i.no_dst else '%s%d' % ('RH'[i.half], i.dst)
            lines.append('%3d  %s%s %s.%s%s%s' % (i.quad, name, cc, d, m, ''.join(', ' + src(k) for k in range(i.nsrc)),
                                                  ', tex%d' % i.tex if i.op in TEXOPS else ''))
    return '\n'.join(lines)


SAMPLERS = {'2D': ('sampler2D', 2, 2), 'Cube': ('samplerCube', 3, 3), '3D': ('sampler3D', 3, 3),
            '2DShadow': ('sampler2DShadow', 3, 2), '1D': ('sampler1D', 1, 1)}


def glsl(code, control, patched=None, dims=None, mrt=4):
    """patched: {quad: anything} - these constants come from the FragmentConstants buffer, one vec4 per quad in
    ascending order. dims: {unit: '2D' | 'Cube' | '3D' | '2DShadow' | '1D'}, known only from the bound texture."""
    insts, end = decode(code)
    slots = {q: k for k, q in enumerate(sorted(patched or {}))}
    dims = dims or {}
    body, regs, ins, texs, notes = [], set(), set(), set(), set()
    ccs = set()
    depth = 1
    blocks = []                                # (end quad, kind)
    lane = {}                                  # (register, component, 16-bit half) -> 'R'/'H' last writer
    packed = set()                             # (register, component) whose exact bit pattern is also kept in p<n>
    used = {i.const for i in insts if i.const is not None}
    if set(slots) - used:
        raise Unhandled('FP patched quad is not an inline constant')

    def out(s):
        body.append('  ' * depth + s)

    def reg(half, n):
        regs.add((half, n))
        return ('h' if half else 'r') + str(n)

    def lanes(half, n, c):
        """16-bit storage lanes of one component. H2n and H2n+1 occupy the xy and zw halves of Rn."""
        return [(n, c, 0), (n, c, 1)] if not half else [(n // 2, (n % 2) * 2 + c // 2, c % 2)]

    def sync(half, n, comps):
        """Rebuild components last written through the other view of the same register."""
        me = 'H' if half else 'R'
        for c in comps:
            if any(lane.get(l, me) != me for l in lanes(half, n, c)):
                notes.add('register overlap')
                if half:
                    rn, rc = n // 2, (n % 2) * 2 + c // 2
                    out('%s.%s = unpackHalf2x16(floatBitsToUint(%s.%s)).%s;' % (
                        reg(1, n), XYZW[c], reg(0, rn), XYZW[rc], XYZW[c % 2]))
                else:
                    hn, hc = 2 * n + c // 2, (c % 2) * 2
                    out('p%d.%s = packHalf2x16(%s.%s);' % (n, XYZW[c], reg(1, hn), XYZW[hc:hc + 2]))
                    out('%s.%s = uintBitsToFloat(p%d.%s);' % (reg(0, n), XYZW[c], n, XYZW[c]))
                    packed.add((n, c))
                for l in lanes(half, n, c):
                    lane[l] = me

    for i in insts:
        while blocks and blocks[-1][0] <= i.quad:
            e, kind, els = blocks.pop()
            depth -= 1
            out('}')
        if blocks and blocks[-1][1] == 'if' and blocks[-1][2] == i.quad:
            depth -= 1
            out('} else {')
            depth += 1
            blocks[-1] = (blocks[-1][0], 'if', None)
        if i.op in ('NOP', 'FENCT', 'FENCB'):
            continue
        if i.op.startswith('OP') or i.op in ('CAL', 'BEM', 'TEXBEM', 'TXPBEM', 'BEMLUM', 'TIMESWTEX'):
            raise Unhandled('FP ' + i.op)

        def test(c):
            ccs.add(i.cc_src)
            return 'cc%d.%s %s 0.0' % (i.cc_src, XYZW[i.cc_swz[c]], ['', '<', '==', '<=', '>', '!=', '>='][i.cc])

        always = i.cc == 7
        if i.op == 'KIL':
            if always:
                out('discard;')
            elif i.cc:
                out('if (%s) discard;' % ' || '.join(sorted({test(c) for c in range(4)})))
            continue
        if i.op in ('IFE', 'LOOP', 'REP', 'BRK', 'RET'):
            cond = 'true' if always else 'false' if not i.cc else test(0)
            if i.op == 'IFE':
                out('if (%s) {' % cond)
                els = i.else_ // 4
                blocks.append((i.target // 4, 'if', None if els == i.target // 4 else els))
            elif i.op in ('LOOP', 'REP'):
                endc, init, inc = i.loop
                if i.op == 'LOOP' and inc == 0 and endc:
                    raise Unhandled('FP LOOP without increment')
                n = 'i%d' % i.quad
                if not always:
                    out('if (%s)' % cond)
                out('for (int %s = %d; %s < %d; %s += %d) {' % (n, init, n, endc, n, max(inc, 1)))
                blocks.append((i.target // 4, 'loop', None))
                notes.add('loop')
            elif i.op == 'BRK':
                out('if (%s) break;' % cond)
                continue
            else:
                raise Unhandled('FP RET')
            depth += 1
            continue
        if i.indexed:
            raise Unhandled('FP indexed input')

        # Which source components matter, so that overlapping registers are rebuilt only when needed.
        if i.op in ('DP3', 'NRM', 'REFL'):
            need = (0, 1, 2)
        elif i.op in ('DP2', 'DP2A', 'PK2', 'PK16'):
            need = (0, 1)
        elif i.op in ('RCP', 'RSQ', 'EX2', 'LG2', 'COS', 'SIN', 'POW', 'UP2', 'UP4', 'UPB', 'UP16', 'UPG'):
            need = (0,)
        elif i.op in ('DP4', 'LIT', 'LIF', 'DST', 'PK4', 'PKB', 'PKG') or i.op in TEXOPS:
            need = (0, 1, 2, 3)
        else:
            need = tuple(c for c in range(4) if i.mask[c])

        def src(k):
            s = i.src[k]
            if s.type == 0:
                sync(s.half, s.reg, sorted({s.swz[c] for c in need}))
                r = reg(s.half, s.reg)
            elif s.type == 1:
                if i.input >= 15:
                    raise Unhandled('FP input %d' % i.input)
                ins.add(i.input)
                r = 'vec4(gl_FrontFacing ? 1.0 : -1.0)' if i.input == 14 else 'in%d' % i.input
                if i.persp:                    # the interpolator skips the division: attribute / w
                    if i.input in (0, 14):
                        raise Unhandled('FP uncorrected %s' % INPUTS[i.input])
                    r = '(%s * gl_FragCoord.w)' % r
            elif s.type == 2:
                if i.const in slots:
                    r = 'fc[%d]' % slots[i.const]
                else:
                    v = const(code, i.const)
                    r = 'vec4(%s)' % ', '.join(lit(x, w) for x, w in zip(v, words(code, i.const)))
            else:
                raise Unhandled('FP source type 3')
            z = swz(s.swz)
            r += '' if z == 'xyzw' else '.' + z
            if s.abs:
                r = 'abs(%s)' % r
            if i.src_prec[k] == 2:
                r = 'fx12(%s)' % r
            elif i.src_prec[k] == 3:
                r = 'fx9(%s)' % r
            elif i.src_prec[k] == 4:
                r = 'clamp(%s, 0.0, 1.0)' % r
            return '(-%s)' % r if s.neg else r

        s = [src(k) for k in range(i.nsrc)] + [None] * 3
        a, b, c = s[:3]
        op = i.op
        cmp_ = {'SLT': 'lessThan', 'SGE': 'greaterThanEqual', 'SEQ': 'equal', 'SGT': 'greaterThan',
                'SLE': 'lessThanEqual', 'SNE': 'notEqual'}
        if op in TEXOPS:
            d = dims.get(i.tex, '2D')
            _, nc, nd = SAMPLERS[d]
            texs.add(i.tex)
            p = 'xyzw'[:nc]
            lod = {'TEX': 'texture(s{t}, ({a}).{p}{bias})', 'TXB': 'texture(s{t}, ({a}).{p}, ({b}).x{plus})',
                   'TXL': 'textureLod(s{t}, ({a}).{p}, ({b}).x)',
                   'TXD': 'textureGrad(s{t}, ({a}).{p}, ({b}).{g}, ({c}).{g})',
                   'TXP': 'texture(s{t}, ({a}).{p} / ({a}).w{bias})'}[op]
            # SET_TEXTURE_CONTROL/FILTER LOD bias belongs to the sampler object, so no extra bias here.
            e = lod.format(t=i.tex, a=a, b=b, c=c, p=p, g='xyzw'[:nd], bias='', plus='')
            if d == '2DShadow':
                e = 'vec4(%s)' % e
        elif op in cmp_:
            e = 'vec4(%s(%s, %s))' % (cmp_[op], a, b)
        else:
            e = {'MOV': '{0}', 'MUL': '{0} * {1}', 'ADD': '{0} + {1}', 'MAD': '{0} * {1} + {2}',
                 'DP3': 'vec4(dot(({0}).xyz, ({1}).xyz))', 'DP4': 'vec4(dot({0}, {1}))',
                 'DP2': 'vec4(dot(({0}).xy, ({1}).xy))', 'DP2A': 'vec4(dot(({0}).xy, ({1}).xy) + ({2}).x)',
                 'DST': 'dst({0}, {1})', 'MIN': 'min({0}, {1})', 'MAX': 'max({0}, {1})',
                 'FRC': 'fract({0})', 'FLR': 'floor({0})', 'DDX': 'dFdx({0})', 'DDY': 'dFdy({0}) * ddy_sign',
                 'RCP': 'vec4(1.0 / ({0}).x)', 'RSQ': 'vec4(inversesqrt(abs(({0}).x)))', 'EX2': 'vec4(exp2(({0}).x))',
                 'LG2': 'vec4(log2(abs(({0}).x)))', 'LIT': 'lit({0})', 'LIF': 'lif({0})',
                 'LRP': 'mix({2}, {1}, {0})', 'STR': 'vec4(1.0)', 'SFL': 'vec4(0.0)',
                 'COS': 'vec4(cos(({0}).x))', 'SIN': 'vec4(sin(({0}).x))',
                 'PK4': 'vec4(uintBitsToFloat(packSnorm4x8({0})))', 'UP4': 'unpackSnorm4x8(floatBitsToUint(({0}).x))',
                 'PK2': 'vec4(uintBitsToFloat(packHalf2x16(({0}).xy)))',
                 'UP2': 'unpackHalf2x16(floatBitsToUint(({0}).x)).xyxy',
                 'PKB': 'vec4(uintBitsToFloat(packUnorm4x8({0})))', 'UPB': 'unpackUnorm4x8(floatBitsToUint(({0}).x))',
                 'PK16': 'vec4(uintBitsToFloat(packSnorm2x16(({0}).xy)))',
                 'UP16': 'unpackSnorm2x16(floatBitsToUint(({0}).x)).xyxy',
                 'PKG': 'vec4(uintBitsToFloat(packUnorm4x8(to_srgb({0}))))',
                 'UPG': 'to_linear(unpackUnorm4x8(floatBitsToUint(({0}).x)))',
                 'POW': 'vec4(pow(({0}).x, ({1}).x))', 'REFL': 'refl({0}, {1})', 'NRM': 'nrm({0})',
                 'DIV': '{0} / ({1}).x', 'DIVSQ': '{0} * inversesqrt(abs(({1}).x))'}[op].format(a, b, c)
        if op in ('DDX', 'DDY', 'PK4', 'PK16', 'PKG', 'UPG', 'PKB', 'UPB', 'PK2', 'UP2', 'UP4', 'UP16'):
            notes.add(op)
        if op in UNPACK and i.src[0].type == 0 and not i.src[0].half and (i.src[0].reg, i.src[0].swz[0]) in packed:
            # Packed bits viewed as a float can be a denormal or NaN that a driver may alter; unpack the integer.
            e = e.replace('floatBitsToUint((%s).x)' % a, 'p%d.%s' % (i.src[0].reg, XYZW[i.src[0].swz[0]]))
        packs = op in PACK
        if packs and (i.bx2 or i.scale or i.sat):
            raise Unhandled('FP modifier on ' + op)
        if i.bx2:
            if op not in TEXOPS:
                raise Unhandled('FP _bx2 on ' + op)
            e = '%s * 2.0 - 1.0' % e
        if i.scale:
            if i.scale not in SCALE:
                raise Unhandled('FP scale %d' % i.scale)
            e = '(%s) * %s' % (e, SCALE[i.scale])
        if i.sat:
            e = 'clamp(%s, 0.0, 1.0)' % e
        elif i.prec == 2 and not packs:
            e = 'fx12(%s)' % e
        elif i.prec == 3 and not packs:
            e = 'fx9(%s)' % e
        if not packs and (i.prec == 1 or (i.half and i.prec == 0)):
            e = 'fp16(%s)' % e
        if packs:                              # keep the integer: same value in all components
            out('q = %s;' % e[len('vec4(uintBitsToFloat('):-2])
            out('t = vec4(uintBitsToFloat(q));')
        else:
            out('t = %s;' % e)
        m = ''.join(XYZW[k] for k in range(4) if i.mask[k])
        targets = []
        if not i.no_dst:
            if not always:             # a partial write keeps the old value, which must be in this view
                sync(i.half, i.dst, [k for k in range(4) if i.mask[k]])
            targets.append(reg(i.half, i.dst))
            for k in range(4):
                if i.mask[k]:
                    if packs and not i.half and always:
                        out('p%d.%s = q;' % (i.dst, XYZW[k]))
                        packed.add((i.dst, k))
                    else:
                        packed -= {(l[0], l[1]) for l in lanes(i.half, i.dst, k)}
                    for l in lanes(i.half, i.dst, k):
                        lane[l] = 'RH'[i.half]
        if i.cc_set:
            ccs.add(i.cc_dst)
            targets.append('cc%d' % i.cc_dst)
        if not m:
            continue
        if always:
            for d in targets:
                out('%s.%s = t.%s;' % (d, m, m))
        elif i.cc:
            # evaluate the test before cc itself is overwritten
            out('b = bvec4(%s);' % ', '.join(test(k) if i.mask[k] else 'false' for k in range(4)))
            for d in targets:
                out('%s = mix(%s, t, b);' % (d, d))
    while blocks:
        e, kind, els = blocks.pop()
        if e > end:
            raise Unhandled('FP block past the end')
        depth -= 1
        out('}')

    wide = control & 0x40                      # 32-bit exports: R0, R2, R3, R4, otherwise H0, H4, H6, H8
    res = [(0, 0, 0), (0, 2, 1), (0, 3, 2), (0, 4, 3)] if wide else [(1, 0, 0), (1, 4, 1), (1, 6, 2), (1, 8, 3)]
    outputs = []
    for half, n, k in res:
        if k < mrt and any(l in lane for c in range(4) for l in lanes(half, n, c)):
            sync(half, n, (0, 1, 2, 3))
            out('color%d = %s;' % (k, reg(half, n)))
            outputs.append(k)
    if control & 0xE:
        sync(0, 1, (2,))
        out('gl_FragDepth = %s.z;' % reg(0, 1))
    src_ = [HEADER]
    if slots:
        src_.append('layout(std140, set = 1, binding = 0) uniform FragmentConstants { vec4 fc[%d]; };' % len(slots))
    for k in sorted(texs):
        src_.append('layout(set = 2, binding = %d) uniform %s s%d;' % (k, SAMPLERS[dims.get(k, '2D')][0], k))
    src_ += ['layout(location = %d) in vec4 in%d;' % (k, k) for k in sorted(ins) if k not in (0, 14)]
    src_ += ['layout(location = %d) out vec4 color%d;' % (k, k) for k in outputs]
    src_.append(FUNCS)
    src_.append('void main() {\n  vec4 t = vec4(0.0);\n  bvec4 b = bvec4(false);\n  uint q = 0u;')
    if 0 in ins:
        src_.append('  vec4 in0 = vec4(gl_FragCoord.xy * wpos.xy + wpos.zw, gl_FragCoord.zw);')
    src_ += ['  vec4 %s%d = vec4(0.0);' % ('rh'[h], n) for h, n in sorted(regs)]
    src_ += ['  vec4 cc%d = vec4(0.0);' % k for k in sorted(ccs)]
    src_ += ['  uvec4 p%d = uvec4(0u);' % n for h, n in sorted(regs) if not h]
    src_ += body
    src_.append('}')
    info = dict(inputs=sorted(ins), samplers=sorted(texs), outputs=outputs, depth=bool(control & 0xE),
                slots=slots, notes=notes)
    return '\n'.join(src_) + '\n', info


def lit(v, w):
    if v != v or v in (float('inf'), float('-inf')):
        return 'uintBitsToFloat(0x%08xu)' % w
    s = repr(v)
    return s if '.' in s or 'e' in s else s + '.0'


HEADER = '''#version 450
// Registers are evaluated at fp32. EXACT_HALF rounds every write to a half register like RSX does.
layout(constant_id = 1) const bool EXACT_HALF = true;
layout(std140, set = 1, binding = 1) uniform FragmentState {
  vec4 wpos;        // window origin and scale: RSX may count y from the bottom, and resolution scaling needs it
  float ddy_sign;
};'''

FUNCS = '''
vec4 fp16(vec4 v) {
  return EXACT_HALF ? vec4(unpackHalf2x16(packHalf2x16(v.xy)), unpackHalf2x16(packHalf2x16(v.zw))) : v;
}
vec4 fx12(vec4 v) { return clamp(round(v * 1024.0) / 1024.0, -2.0, 2047.0 / 1024.0); }
vec4 fx9(vec4 v) { return clamp(round(v * 256.0) / 256.0, -1.0, 1.0); }
vec4 dst(vec4 a, vec4 b) { return vec4(1.0, a.y * b.y, a.z, b.w); }
vec4 lit(vec4 s) { return vec4(1.0, max(s.x, 0.0), s.x > 0.0 ? pow(max(s.y, 0.0), s.w) : 0.0, 1.0); }
vec4 lif(vec4 s) { return vec4(1.0, max(s.y, 0.0), s.y > 0.0 ? exp2(s.w) : 0.0, 1.0); }
vec4 refl(vec4 n, vec4 d) { return vec4(2.0 * dot(n.xyz, d.xyz) / dot(n.xyz, n.xyz) * n.xyz - d.xyz, 0.0); }
vec4 nrm(vec4 v) { return vec4(v.xyz * inversesqrt(dot(v.xyz, v.xyz)), 0.0); }
vec4 to_srgb(vec4 v) {
  return vec4(mix(1.055 * pow(max(v.rgb, 0.0), vec3(1.0 / 2.4)) - 0.055, v.rgb * 12.92,
                  lessThanEqual(v.rgb, vec3(0.0031308))), v.a);
}
vec4 to_linear(vec4 v) {
  return vec4(mix(pow((v.rgb + 0.055) / 1.055, vec3(2.4)), v.rgb / 12.92, lessThanEqual(v.rgb, vec3(0.04045))), v.a);
}
'''
