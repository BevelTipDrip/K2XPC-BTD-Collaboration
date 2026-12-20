#!/usr/bin/env python3
"""Write the known RSX programs in the form the renderer loads at start-up.

  pack.py PACK.pkl OUT.bin

Little-endian: 'KZP1', u32 count, then per program {u32 kind (0 vertex, 1 fragment), u32 control, u32 code bytes, u32 patched count,
8 bytes sha1 prefix, u16 patched quad[count] padded to 4 bytes, microcode as stored in guest memory}.
"""
import pickle, struct, sys
from sho import Sho


def main():
    d = pickle.load(open(sys.argv[1], 'rb'))
    out = [b'KZP1', struct.pack('<I', len(d['blobs']))]
    for h, b in sorted(d['blobs'].items()):
        s = Sho(b)
        q = sorted(s.patched()) if s.kind else []
        out.append(struct.pack('<4I', s.kind, s.control if s.kind else 0, len(s.code), len(q)) + bytes.fromhex(h[:16]))
        out.append(struct.pack('<%dH' % len(q), *q) + (b'\0\0' if len(q) & 1 else b'') + s.code)
    open(sys.argv[2], 'wb').write(b''.join(out))
    print('%d programs, %d bytes' % (len(d['blobs']), sum(map(len, out))))


main()
