"""k2xrepeat.py CAPTURE.kzc: how much of a frame repeats, from an F9 capture (two frames in a row), without the game or the renderer.

Prints: the sun's shadow maps with their draws; how many draws of the second frame draw the same object as one of the first (index list and range; vertices at the same address);
how many differ from the draw just before them only in mesh and constants. A few seconds. Made 2026-12-31 for issue drawing-thread.
A vertex program counts as another one when a word of it was changed since: the game loads them into the same place again and again.
Not compared: the constants inside fragment programs, which the game writes into a new copy of the program each time (so another address counts as another program)."""
import collections, struct, sys
import numpy as np


def frames(path):
    b = np.memmap(path, dtype=np.uint8, mode='r'); view = memoryview(b); read = struct.Struct('<4I').unpack_from
    assert bytes(b[:4]) == b'KZC1'
    R, C, V, at, slot, p, out, draws, args, new, words, program = {}, {}, {}, 0, 0, 4, [], [], [], 0, 0, 0
    while p + 16 <= len(b):
        t, a, c, n = read(view, p); p += 16 + n
        if t == 3: out.append(draws); draws = []; continue
        if t != 1: continue
        words += 1
        if a == 0x1EFC: at = c
        elif 0x1F00 <= a < 0x2000:                                          # vertex constants
            i = at * 4 + (a - 0x1F00) // 4; new += C.get(i) != c; C[i] = c
        elif a == 0x1E9C: slot = c * 4
        elif 0xB80 <= a < 0xC00:                                            # the vertex program, loaded into the same place again and again
            if V.get(slot) != c: V[slot] = c; program += 1
            slot += 1
        elif a in (0x1810, 0x1814, 0x1818, 0x1824): args.append((a, c))
        else:
            if a == 0x1808 and c: args = [(a, c)]
            elif a == 0x1808:
                g = lambda x: R.get(x, 0)
                state = hash(tuple(sorted((k, v) for k, v in R.items() if 0x300 <= k < 0x400 or 0xA60 <= k < 0xB00 or 0x1828 <= k < 0x1840 or 0x1D70 <= k < 0x1DA0)))
                draws.append(dict(size=(g(0x200) >> 16, g(0x204) >> 16), target=tuple(g(k) for k in (0x200, 0x204, 0x208, 0x210, 0x214, 0x324)), camera=tuple(g(k) for k in (0x8C0, 0x8C4)), state=state, vp=(g(0x1EA0), program), fp=g(0x8E4),
                    tex=tuple(tuple(g(0x1A00 + u * 32 + k) for k in range(0, 32, 4)) if g(0x1A0C + u * 32) >> 31 else None for u in range(16)),
                    streams=tuple(g(0x1680 + k * 4) if g(0x1740 + k * 4) >> 4 & 15 else 0 for k in range(16)), what=(g(0x181C), g(0x1820), tuple(args)), new=new, words=words)); new = words = 0; args = []
            R[a] = c
    return [f for f in out if f]


def main():
    f = frames(sys.argv[1]); a, b = f[0], f[1]; sun = lambda d: d['size'] == (1024, 1024); like = ('target', 'state', 'vp', 'fp', 'tex')
    print('%d and %d draws, %d commands in the second frame' % (len(a), len(b), sum(d['words'] for d in b)))
    print('unchanged since the draw before: ' + ', '.join('%s %.0f %%' % (k, 100 * sum(p[k] == q[k] for p, q in zip(b, b[1:])) / len(b)) for k in like)); maps = {}
    for d in filter(sun, b): m = maps.setdefault(d['camera'], [0, 0]); m[0] += 1; m[1] += any(x >> 24 == 0x80 for x in d['streams'])
    print('sun shadow maps in order: ' + ', '.join('%d draws (%d with vertices written by the SPUs)' % tuple(m) for m in maps.values()))
    for name, only in (('shadow maps', sun), ('the rest', lambda d: not sun(d))):
        x, y = list(filter(only, a)), list(filter(only, b)); both = lambda key: sum((collections.Counter(map(key, x)) & collections.Counter(map(key, y))).values())
        pairs = [(p, q) for p, q in zip(b, b[1:]) if only(q)]; same = [q for p, q in pairs if all(p[k] == q[k] for k in like)]
        print('%-12s %d draws: %d of an object that was drawn the frame before, %d with its vertices at the same address; %d differ from the draw before only in mesh and constants (%d of these with new constants)'
              % (name, len(y), both(lambda d: d['what']), both(lambda d: (d['what'], d['streams'])), len(same), sum(q['new'] > 0 for q in same)))


main()
