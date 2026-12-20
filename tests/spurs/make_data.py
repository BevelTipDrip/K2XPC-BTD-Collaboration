"""Writes deflate test data: <count> then per item <raw size> <packed size> <raw> <packed>, all little endian.
usage: make_data.py <out> [seed]"""
import random, struct, sys, zlib

r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 1)
words = [bytes(r.randrange(256) for _ in range(r.randrange(2, 12))) for _ in range(300)]

def item(i):
    n = [1, 16, 4096, 65536][i] if i < 4 else r.randrange(1, 65537)
    k = i % 4
    if k == 0: d = b''.join(r.choice(words) for _ in range(n // 2 + 1))[:n].ljust(n, b'x')   # typical
    elif k == 1: d = bytes(r.randrange(256) for _ in range(min(n, 60000)))                    # incompressible
    elif k == 2: d = bytes([i & 255]) * n                                                     # one long match
    else: d = bytes(min(255, int(abs(r.gauss(0, 20)))) for _ in range(n))                     # skewed, entropy coded
    return d

items = []
for i in range(48):
    d = item(i)
    c = zlib.compressobj(i % 10, zlib.DEFLATED, -15, 9, zlib.Z_FIXED if i % 7 == 6 else zlib.Z_DEFAULT_STRATEGY)
    p = c.compress(d) + c.flush()
    if len(p) <= 65536: items.append((d, p))
with open(sys.argv[1], 'wb') as f:
    f.write(struct.pack('<I', len(items)))
    for d, p in items: f.write(struct.pack('<II', len(d), len(p)) + d + p)
