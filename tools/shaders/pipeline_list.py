#!/usr/bin/env python3
"""The pipelines a played game drew, for K2XPC to prepare on a player's first launch, naming programs by hash only.

  pipeline_list.py PIPELINES.bin PROGRAMS.bin OUT.k2x [--add LIST.k2x]

PIPELINES.bin is a renderer's userdata/gpu/pipelines.bin, PROGRAMS.bin the pack.py output of the same copy. Only pipelines whose
two programs are in the game's files are kept: prepare.py finds them there again. No program code goes into OUT.k2x.
--add: the pipelines of an older list stay, in front (levels and map packs played another time).

OUT.k2x, little-endian: 'K2PL', u32 key version (pipeline.cpp KEY_VERSION), u32 count, then per pipeline {u32 flags (buffered
count | wide << 30 | known << 31), 16 bytes vertex hash, 16 bytes fragment hash, key bytes}. A hash is the first 16 bytes of the
SHA-256 of the program as the renderer keys it: a vertex program as stored, a fragment program with its patched quads zeroed.
"""
import hashlib, struct, sys

RECORD = 0x324B505A


def h16(b):
    return hashlib.sha256(b).digest()[:16]


def pack_programs(path):
    d = open(path, 'rb').read()
    assert d[:4] == b'KZP1', 'not a program pack'
    n, at, vp, fp = struct.unpack_from('<I', d, 4)[0], 8, set(), set()
    for _ in range(n):
        kind, ctl, cl, pc = struct.unpack_from('<4I', d, at); at += 24
        q = struct.unpack_from('<%dH' % pc, d, at); at += (pc * 2 + 3) & ~3
        code = bytearray(d[at:at + cl]); at += cl
        if kind == 0:
            vp.add(h16(bytes(code)))
        else:
            for x in q:
                code[x * 16:x * 16 + 16] = bytes(16)
            fp.add(h16(bytes(code)))
    return vp, fp


def main():
    pipes, progs, out = sys.argv[1:4]
    vp, fp = pack_programs(progs)
    p = open(pipes, 'rb').read()
    version = struct.unpack_from('<I', p, 0)[0]; ks = version & 0xFFFF
    at, recs, kept, seen = 4, [], 0, set()
    if '--add' in sys.argv:
        o = open(sys.argv[sys.argv.index('--add') + 1], 'rb').read(); v, n = struct.unpack_from('<II', o, 4); size = 36 + ks
        assert o[:4] == b'K2PL' and v == version and len(o) == 12 + n * size, 'the older list is of another version'
        recs = [o[12 + i * size:12 + (i + 1) * size] for i in range(n)]; seen = {(x[36:], x[4:20], x[20:36]) for x in recs}
    while at + 20 + ks <= len(p):
        h = struct.unpack_from('<5I', p, at)
        if h[0] != RECORD:
            at += 1; continue
        nb = h[3] & 0xFFFF
        key = p[at + 20:at + 20 + ks]
        vc = p[at + 20 + ks:at + 20 + ks + h[1]]
        fc = p[at + 20 + ks + h[1]:at + 20 + ks + h[1] + h[2]]
        at += 20 + ks + h[1] + h[2] + nb * 2
        a, b = h16(vc), h16(fc)
        if a in vp and b in fp and h[3] >> 31 and (key, a, b) not in seen:
            seen.add((key, a, b))
            recs.append(struct.pack('<I', h[3]) + a + b + key); kept += 1
    open(out, 'wb').write(b'K2PL' + struct.pack('<II', version, len(recs)) + b''.join(recs))
    print('%d pipelines listed, by program hash only (%d new)' % (len(recs), kept))


main()
