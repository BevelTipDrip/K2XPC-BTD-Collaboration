#!/usr/bin/env python3
"""Print the methods of a command-stream capture (KZ_CAPTURE).

  rsxdump.py FILE summary            values of every method, most frequent first
  rsxdump.py FILE frame N            frame N as a list
"""
import collections, struct, sys
import numpy as np

def records(path):
    b = np.memmap(path, dtype=np.uint8, mode='r')
    assert bytes(b[:4]) == b'KZC1'
    p = 4
    while p + 16 <= len(b):
        t, a, c, n = struct.unpack_from('<4I', b, p)
        yield t, a, c, p + 16, n
        p += 16 + n

if __name__ == '__main__':
    if sys.argv[2] == 'summary':
        v = collections.defaultdict(collections.Counter); k = 0
        for t, a, c, _, n in records(sys.argv[1]):
            if t == 1: v[a][c] += 1
            k += t == 3
            if k > 400: break
        for m in sorted(v):
            print('%04X  n=%d distinct=%d  %s' % (m, sum(v[m].values()), len(v[m]), '  '.join('%08X:%d' % x for x in v[m].most_common(10))))
    else:
        f, k = int(sys.argv[3]), 0
        for t, a, c, p, n in records(sys.argv[1]):
            if k == f and t in (1, 3, 4, 6): print({1: '', 3: 'FLIP ', 4: 'SYNC ', 6: 'TICK '}[t] + '%04X %08X' % (a, c))
            k += t == 3
            if k > f: break
