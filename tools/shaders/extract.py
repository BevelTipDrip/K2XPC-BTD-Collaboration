#!/usr/bin/env python3
"""Collect every RSX program ("SHO" blob) from data_ps3.psarc into one de-duplicated pack.

  extract.py ARCHIVE EBOOT.elf OUT.pkl [--jobs 4]

Also takes the programs embedded in EBOOT.elf, and resolves parameter name hashes against identifiers
found in EBOOT.elf (OUT.names.json). Only shader blobs are written. OUT.pkl: {
  'blobs': {sha1: bytes},                     # whole SHO blob, big-endian as shipped
  'pairs': {(vp_sha1, fp_sha1): count},       # VP followed directly by its FP in a ShaderResource technique
  'uses' : {sha1: [(core name, offset), ...]} # first few uses
  'count': {sha1: total occurrences} }
"""
import collections, hashlib, json, multiprocessing, os, pickle, re, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'psarc'))
import psarc
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'versions'))
import pspatch
from sho import Sho, name_hash

MAGIC = b'SHO'


def patches_in(folder):
    """Update 1.29's patch_data_ps3 folder: {MD5 name in capitals: file}. None: no update."""
    if not folder:
        return None
    return {f[:32].upper(): os.path.join(folder, f) for f in os.listdir(folder) if f.lower().endswith('.pspatch') and len(f) == 40}


def updated(name, d, patches):
    """The entry as the update has it: its patch applied when there is one (the original when the patch cannot be read, as the game does)."""
    f = patches.get(pspatch.name(name)) if patches else None
    if not f:
        return d
    try:
        return pspatch.apply(d, open(f, 'rb').read())
    except ValueError:
        return d


def scan(args):
    path, idx = args[:2]
    patches = patches_in(args[2]) if len(args) > 2 else None
    arc = psarc.Psarc(path)
    out, odd = [], []
    for i in idx:
        e = arc.entries[i]
        d = updated(e.name, arc.read(e), patches)
        p = d.find(MAGIC)
        prev_end, prev = -1, None
        while p >= 0:
            q = p + 1
            if p >= 4 and d[p + 3] == 8 and d[p + 4:p + 8] in (b'\0\0\0\0', b'\0\0\0\1'):
                size = struct.unpack_from('>I', d, p - 4)[0]
                if 0x18 <= size <= len(d) - p:
                    blob = d[p:p + size]
                    h = hashlib.sha1(blob).hexdigest()
                    # 'pair' = this FP's size word immediately follows the previous blob
                    pair = prev if prev_end == p - 4 and d[p + 7] == 1 else None
                    out.append((h, blob, i, p, pair))
                    prev, prev_end = h, p + size
                    q = p + size
                else:
                    odd.append((e.name, p))
            p = d.find(MAGIC, q)
    return out, odd


def resolve(blobs, exe):
    """Recover parameter names: hash every identifier in the executable with the two known prefixes."""
    want = set()
    for b in blobs:
        s = Sho(b)
        want |= {n for n, _ in s.attrs + s.samplers} | {p['name'] for p in s.params}
    words = {m.group().decode() for m in re.finditer(rb'[A-Za-z_][A-Za-z0-9_.\[\]]{1,60}', exe)}
    words |= {f % i for i in range(32) for f in ('inVariable%d', 'inSampler%d', 'Samplers[%d]')}
    out = {}
    for w in words:
        for n in (w, 'inVU.m' + w, 'inVU.m' + w + '[0]'):
            h = name_hash(n)
            if h in want:
                out[h] = n
    print('parameter names: %d of %d hashes resolved' % (len(out), len(want)))
    return out


def string_table(d):
    """Strings of an RTTIBin<1.58> core: a count (81 = u16 follows), then {u8 n+1, u8 n, n chars} (ASCII only here)."""
    for p in range(0x20, min(len(d), 1 << 16)):
        if d[p] != 0x81:
            continue
        n, q, out = struct.unpack_from('>H', d, p + 1)[0], p + 3, []
        while len(out) < n and q + 2 < len(d) and d[q] == d[q + 1] + 1:
            out.append(d[q + 2:q + 1 + d[q]].decode('latin1'))
            q += 1 + d[q]
        if n > 16 and len(out) == n:
            return out
    return []


def engine_shaders(arc):
    """{engine shader name: [vp sha1, fp sha1]} for the ShaderFromFileResource objects of the system core."""
    d, out = arc.read('LocalCachePS3/lumps/assets_description.system_system.core'), {}
    names = string_table(d)
    for m in re.finditer(re.escape(MAGIC + b'\x08\0\0\0\0'), d):
        a = m.start()                              # ..., u16 name index, u8 1, 6 zero bytes, u32 total, u32 9, u32 VP size, VP
        v = struct.unpack_from('>I', d, a - 4)[0]
        f = struct.unpack_from('>I', d, a + v)[0]
        k = struct.unpack_from('>H', d, a - 19)[0]
        if k < len(names):
            out[names[k]] = [hashlib.sha1(d[a:a + v]).hexdigest(), hashlib.sha1(d[a + v + 4:a + v + 4 + f]).hexdigest()]
    return out


def main():
    path, elf, dst = sys.argv[1:4]
    jobs = int(sys.argv[sys.argv.index('--jobs') + 1]) if '--jobs' in sys.argv else 4
    arc = psarc.Psarc(path)
    seen, idx = set(), []
    for e in arc.entries[1:]:
        if e.name.lower().endswith('.core') and e.offset not in seen:
            seen.add(e.offset)
            idx.append(e.index)
    idx.sort(key=lambda i: -arc.entries[i].size)
    blobs, pairs, uses, count, odd = {}, collections.Counter(), collections.defaultdict(list), collections.Counter(), []
    with multiprocessing.Pool(jobs) as pool:
        for out, o in pool.imap_unordered(scan, [(path, [i]) for i in idx]):
            odd += o
            for h, b, i, p, pair in out:
                blobs[h] = b
                count[h] += 1
                if len(uses[h]) < 8:
                    uses[h].append((arc.entries[i].name, p))
                if pair:
                    pairs[(pair, h)] += 1
    exe = open(elf, 'rb').read()
    nexe = new = 0
    for m in re.finditer(re.escape(MAGIC + b'\x08'), exe):
        try:
            b = exe[m.start():m.start() + Sho(exe[m.start():m.start() + 0x10000]).size]
        except (ValueError, struct.error, IndexError):
            continue
        h = hashlib.sha1(b).hexdigest()
        nexe += 1
        new += h not in blobs
        blobs[h] = b
        count[h] += 1
        uses[h].append(('EBOOT.elf', m.start()))
    names = resolve(blobs.values(), exe)
    json.dump({'%08x' % k: v for k, v in sorted(names.items())}, open(os.path.splitext(dst)[0] + '.names.json', 'w'),
              indent=0)
    eng = engine_shaders(arc)
    json.dump(eng, open(os.path.splitext(dst)[0] + '.engine.json', 'w'), indent=0, sort_keys=True)
    print('named engine shaders %d (%d with known programs)' % (len(eng), sum(v in blobs and f in blobs for v, f in eng.values())))
    print('EBOOT programs %d (%d not in the archive)' % (nexe, new))
    pickle.dump({'blobs': blobs, 'pairs': dict(pairs), 'uses': dict(uses), 'count': dict(count)}, open(dst, 'wb'))
    print('cores %d  programs %d  unique %d (VP %d, FP %d)  unique VP/FP pairs %d  rejected magic hits %d' % (
        len(idx), sum(count.values()), len(blobs), sum(b[7] == 0 for b in blobs.values()),
        sum(b[7] == 1 for b in blobs.values()), len(pairs), len(odd)))
    for x in odd[:10]:
        print('  rejected', x)


if __name__ == '__main__':
    main()
