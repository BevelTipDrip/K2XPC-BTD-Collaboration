#!/usr/bin/env python3
"""K2XPC's first launch: the shaders of the player's own copy, ready for the renderer.

  prepare.py ARCHIVE EBOOT.elf LIST.k2x PROGRAMS_OUT GPU_DIR [--jobs N] [--patches DIR] [--pack N FILE ...]

1. Collects every RSX program from the player's data_ps3.psarc and EBOOT.elf (as extract.py does), and from the map packs
   (--pack, decrypted). packs.txt beside PROGRAMS_OUT says which packs are in it: "N:size" each, with a ! when one could not be read.
2. Writes them as the renderer's program pack (as pack.py does) to PROGRAMS_OUT.
3. Fills in LIST.k2x (pipeline_list.py: render states, programs named by hash) with that code and adds the pipelines to
   GPU_DIR/pipelines.bin, which the renderer prepares (kz2 --prepare-shaders, and in the background at every start).
Everything is read from the player's files and written on their PC.
"""
import hashlib, multiprocessing, os, struct, sys, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import extract
from sho import Sho

RECORD = 0x324B505A


def h16(b):
    return hashlib.sha256(b).digest()[:16]


def fnv(b):
    h = 0x811C9DC5
    for c in b:
        h = ((h ^ c) * 0x01000193) & 0xFFFFFFFF
    return h


def cores(archive, jobs, patches=None):
    """{sha1: SHO blob} of every core file in an archive."""
    arc = extract.psarc.Psarc(archive)
    seen, idx = set(), []
    for e in arc.entries[1:]:
        if e.name.lower().endswith('.core') and e.offset not in seen:
            seen.add(e.offset); idx.append(e.index)
    idx.sort(key=lambda i: -arc.entries[i].size)
    blobs = {}
    with multiprocessing.Pool(jobs) as pool:
        for k, (out, _) in enumerate(pool.imap_unordered(extract.scan, [(archive, [i], patches) for i in idx])):
            for h, b, *_ in out:
                blobs[h] = b
            if k % 64 == 0:
                print('reading %d of %d' % (k, len(idx)), flush=True)
    return blobs


def collect(archive, eboot, jobs, patches=None):
    blobs = cores(archive, jobs, patches)
    exe = open(eboot, 'rb').read()
    p = exe.find(extract.MAGIC + b'\x08')
    while p >= 0:
        try:
            b = exe[p:p + Sho(exe[p:p + 0x10000]).size]
            blobs[hashlib.sha1(b).hexdigest()] = b
        except (ValueError, struct.error, IndexError):
            pass
        p = exe.find(extract.MAGIC + b'\x08', p + 1)
    return blobs


def main():
    archive, eboot, listing, programs_out, gpu = sys.argv[1:6]
    jobs = int(sys.argv[sys.argv.index('--jobs') + 1]) if '--jobs' in sys.argv else max(1, (os.cpu_count() or 2) - 1)
    patches = sys.argv[sys.argv.index('--patches') + 1] if '--patches' in sys.argv else None  # update 1.29: its patch_data_ps3 folder
    blobs = collect(archive, eboot, jobs, patches)
    packs = []
    for k, a in enumerate(sys.argv):
        if a != '--pack':
            continue
        n, f = sys.argv[k + 1:k + 3]; have = len(blobs); mark = ''
        try:
            blobs.update(cores(f, jobs, patches))
        except (OSError, ValueError, IndexError, struct.error, zlib.error, extract.psarc.PsarcError) as e:  # optional: the game is prepared all the same
            mark = '!'; print('map pack %s cannot be read: %s' % (n, e), flush=True)
        packs.append('%s:%d%s' % (n, os.path.getsize(f), mark)); print('map pack %s: %d more programs' % (n, len(blobs) - have), flush=True)

    # the program pack, as pack.py writes it
    out, vp, fp = [b'KZP1', struct.pack('<I', len(blobs))], {}, {}
    for h, b in sorted(blobs.items()):
        s = Sho(b)
        q = sorted(s.patched()) if s.kind else []
        out.append(struct.pack('<4I', s.kind, s.control if s.kind else 0, len(s.code), len(q)) + bytes.fromhex(h[:16]))
        out.append(struct.pack('<%dH' % len(q), *q) + (b'\0\0' if len(q) & 1 else b'') + s.code)
        if s.kind:
            z = bytearray(s.code)
            for x in q:
                z[x * 16:x * 16 + 16] = bytes(16)
            fp[h16(bytes(z))] = (bytes(z), q)
        else:
            vp[h16(s.code)] = s.code
    os.makedirs(os.path.dirname(os.path.abspath(programs_out)), exist_ok=True)
    tmp = programs_out + '.tmp'; open(tmp, 'wb').write(b''.join(out)); os.replace(tmp, programs_out)
    open(os.path.join(os.path.dirname(os.path.abspath(programs_out)), 'packs.txt'), 'w').write(' '.join(packs) + '\n')
    print('programs %d (vertex %d, fragment %d)' % (len(blobs), len(vp), len(fp)), flush=True)

    # the pipelines, with the code of this copy
    d = open(listing, 'rb').read()
    assert d[:4] == b'K2PL', 'not a pipeline list'
    version, n = struct.unpack_from('<II', d, 4); ks = version & 0xFFFF
    at, recs, missing = 12, [], 0
    for _ in range(n):
        flags = struct.unpack_from('<I', d, at)[0]; a = d[at + 4:at + 20]; b = d[at + 20:at + 36]; key = d[at + 36:at + 36 + ks]; at += 36 + ks
        if a not in vp or b not in fp:
            missing += 1; continue
        vc, (fc, q) = vp[a], fp[b]
        if (flags & 0xFFFF) != len(q):
            missing += 1; continue
        body = key + vc + fc + struct.pack('<%dH' % len(q), *q)
        head = [RECORD, len(vc), len(fc), flags]
        head.append(fnv(body) ^ head[1] ^ ((head[2] << 8) & 0xFFFFFFFF) ^ head[3])
        recs.append((key, struct.pack('<5I', *head) + body))

    # added to what the renderer already has: a file of another key version is replaced
    os.makedirs(gpu, exist_ok=True)
    path = os.path.join(gpu, 'pipelines.bin')
    old = open(path, 'rb').read() if os.path.exists(path) else b''
    have = set()
    if len(old) >= 4 and struct.unpack_from('<I', old, 0)[0] == version:
        at = 4
        while at + 20 + ks <= len(old):
            h = struct.unpack_from('<5I', old, at)
            if h[0] != RECORD:
                at += 1; continue
            have.add(old[at + 20:at + 20 + ks]); at += 20 + ks + h[1] + h[2] + (h[3] & 0xFFFF) * 2
    else:
        old = struct.pack('<I', version)
    new = [r for k, r in recs if k not in have]
    tmp = path + '.tmp'; open(tmp, 'wb').write(old + b''.join(new)); os.replace(tmp, path)
    print('pipelines %d listed, %d added, %d already there, %d not in this copy' % (n, len(new), len(recs) - len(new), missing), flush=True)


if __name__ == '__main__':
    main()
