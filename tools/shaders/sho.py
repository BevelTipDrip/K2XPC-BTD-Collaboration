"""SHO v8 container: Killzone 2's wrapper around one RSX vertex or fragment program.

All fields big-endian. Offsets in the header are from the start of the blob.

  +00  'SHO' 08
  +04  u32  0 = vertex program, 1 = fragment program
  +08  u16  always 2 (meaning unknown)
  +0A  u16  attribute count      +0C u16 parameter count     +0E u16 sampler count
  +10  u16  attribute table      +12 u16 parameter table     +14 u16 sampler table    +16 u16 program
  attribute  {u32 name, u32 vertex input index}                                     (VP only)
  parameter  {u32 name, u8 type (2 = float), u8 columns, u16 registers, u16 const register, u16 patch list}
             VP: const register is the first c[] slot, patch list = FFFF
             FP: const register = FFFF, patch list = offset of `registers` u16 patch group indices,
                 FFFF for a row the program does not read
  sampler    {u32 name, u32 texture unit}
  name       CRC-32 (poly EDB88320, init FFFFFFFF, *no* final inversion) of 'inV.m...' / 'inVU.m...'

  VP program: u16 instructions, u16 0, u32 input mask, u32 output mask, u32 0020FFFF (transform timeout),
              u16 end offset, u16 code offset, u32 literal count, then literal register numbers (u32 each,
              padded to 16 bytes), the literals (vec4 float), and the code.
  FP program: u32 code size, u32 input mask, u32 SET_SHADER_CONTROL value, u32 0, u32 code offset,
              u32 group count, u32 group offset[], groups {u16 n, u16 quad index[n]}, code.
              A patch group names every 16-byte code quad that holds that parameter row.
"""
import struct, zlib


def name_hash(s):
    return zlib.crc32(s.encode()) ^ 0xFFFFFFFF


class Sho:
    def __init__(self, b):
        if b[:4] != b'SHO\x08':
            raise ValueError('not a SHO v8 blob')
        self.raw = b
        self.kind = struct.unpack_from('>I', b, 4)[0]
        if self.kind not in (0, 1):
            raise ValueError('unknown SHO type %d' % self.kind)
        self.unk, na, np, ns, oa, op, os_, pr = struct.unpack_from('>8H', b, 8)
        self.attrs = [struct.unpack_from('>II', b, oa + 8 * i) for i in range(na)]
        self.samplers = [struct.unpack_from('>II', b, os_ + 8 * i) for i in range(ns)]
        self.params = []
        for i in range(np):
            n, ty, col, regs, reg, pat = struct.unpack_from('>IBBHHH', b, op + 12 * i)
            groups = None if pat == 0xFFFF else struct.unpack_from('>%dH' % regs, b, pat)
            self.params.append(dict(name=n, type=ty, cols=col, regs=regs, reg=reg, groups=groups))
        self.prog = pr
        if self.kind == 0:
            self.ninst, _, self.in_mask, self.out_mask, self.timeout, end, code, nlit = \
                struct.unpack_from('>HHIIIHHI', b, pr)
            self.code = b[pr + code:pr + end]
            if len(self.code) != 16 * self.ninst:
                raise ValueError('VP size mismatch')
            regs = struct.unpack_from('>%dI' % nlit, b, pr + 24)
            base = pr + code - 16 * nlit
            self.literals = {r: struct.unpack_from('>4f', b, base + 16 * i) for i, r in enumerate(regs)}
            self.size = pr + end
        else:
            size, self.in_mask, self.control, self.w3, code, ng = struct.unpack_from('>6I', b, pr)
            self.groups = []
            for i in range(ng):
                o = pr + struct.unpack_from('>I', b, pr + 24 + 4 * i)[0]
                n = struct.unpack_from('>H', b, o)[0]
                self.groups.append(struct.unpack_from('>%dH' % n, b, o + 2))
            self.code = b[pr + code:pr + code + size]
            if len(self.code) != size or size & 15:
                raise ValueError('FP size mismatch')
            self.size = pr + code + size

    def patched(self):
        """{quad index: (parameter name hash, row)} for a fragment program."""
        out = {}
        for p in self.params:
            for row, g in enumerate(p['groups'] or ()):
                if g == 0xFFFF:                 # row not used by the program
                    continue
                for q in self.groups[g]:
                    if out.setdefault(q, (p['name'], row)) != (p['name'], row):
                        raise ValueError('quad %d patched by two parameters' % q)
        return out
