#!/usr/bin/env python3
"""PSARC reader: list / selective extract / in-memory access.

  psarc.py ARCHIVE info
  psarc.py ARCHIVE list [GLOB ...]
  psarc.py ARCHIVE extract OUTDIR GLOB [GLOB ...]   (a glob is mandatory)
  psarc.py ARCHIVE cat PATH [--head N]

Archive paths are untrusted: extraction refuses anything that would resolve outside OUTDIR.
The archive is only ever opened read-only.
"""
import argparse, fnmatch, hashlib, os, re, struct, sys, zlib

_RESERVED = re.compile(r'^(con|prn|aux|nul|com\d|lpt\d)(\..*)?$', re.I)


class PsarcError(Exception):
    pass


class Entry:
    __slots__ = ('index', 'md5', 'block', 'size', 'offset', 'name')

    def __init__(self, index, md5, block, size, offset):
        self.index, self.md5, self.block, self.size, self.offset = index, md5, block, size, offset
        self.name = None


class Psarc:
    def __init__(self, path):
        self.path = path
        self.f = open(path, 'rb')
        self.file_size = os.path.getsize(path)
        h = self.f.read(32)
        if len(h) != 32 or h[:4] != b'PSAR':
            raise PsarcError('not a PSARC file')
        (self.major, self.minor) = struct.unpack('>HH', h[4:8])
        self.comp = h[8:12].decode('latin1')
        self.toc_len, self.entry_size, self.count, self.block_size, self.flags = struct.unpack('>5I', h[12:32])
        if self.comp not in ('zlib', 'lzma'):
            raise PsarcError('unknown compression %r' % self.comp)
        if self.entry_size != 30:
            raise PsarcError('unexpected TOC entry size %d' % self.entry_size)
        if self.flags & 4:
            raise PsarcError('encrypted TOC not supported')
        if self.toc_len > self.file_size or 32 + 30 * self.count > self.toc_len:
            raise PsarcError('TOC larger than the file')
        toc = self.f.read(self.toc_len - 32)
        self.entries = []
        for i in range(self.count):
            e = toc[i * 30:i * 30 + 30]
            self.entries.append(Entry(i, e[:16], int.from_bytes(e[16:20], 'big'),
                                      int.from_bytes(e[20:25], 'big'), int.from_bytes(e[25:30], 'big')))
        w, n = 1, 256                          # width of a block-size entry: smallest holding block_size-1
        while n < self.block_size:
            w, n = w + 1, n * 256
        self.width = w
        raw = toc[self.count * 30:]
        self.blocks = [int.from_bytes(raw[i:i + w], 'big') for i in range(0, len(raw) - w + 1, w)]
        names = self.read(self.entries[0]).decode('utf-8', 'replace').split('\n')
        names = [n.rstrip('\r\0') for n in names]
        while names and not names[-1]:
            names.pop()
        if len(names) != self.count - 1:
            raise PsarcError('manifest has %d names for %d files' % (len(names), self.count - 1))
        self.entries[0].name = ''
        self.by_name, self.exact = {}, {}
        for e, n in zip(self.entries[1:], names):
            e.name = n
            self.by_name.setdefault(n.lstrip('/').lower(), e)
            self.exact[n] = e              # the archive has names differing only in case (lumps/Lumps)

    def chunks(self, e):
        """Yield decompressed blocks of one entry."""
        self_f = self.f
        pos, left, b = e.offset, e.size, e.block
        while left > 0:
            if b >= len(self.blocks):
                raise PsarcError('block index out of range in %r' % e.name)
            want = min(left, self.block_size)
            csize = self.blocks[b] or self.block_size
            self_f.seek(pos)
            data = self_f.read(csize)
            if len(data) != csize:
                raise PsarcError('truncated data in %r' % e.name)
            # A block is stored raw when it did not shrink; then its size is exactly the plain size.
            if csize != want or data[:1] == b'\x78':
                out = self._inflate(data, want, csize == want, e)
            else:
                out = data
            yield out
            pos += csize
            b += 1
            left -= want

    def _inflate(self, data, want, maybe_raw, e):
        try:
            if self.comp == 'zlib':
                d = zlib.decompressobj()
                out = d.decompress(data, want + 1)      # bounded output: no decompression bombs
            else:
                import lzma
                out = lzma.LZMADecompressor(lzma.FORMAT_ALONE).decompress(data, want + 1)
        except Exception as x:
            if maybe_raw:
                return data
            raise PsarcError('bad block in %r: %s' % (e.name, x))
        if len(out) != want:
            if maybe_raw:
                return data
            raise PsarcError('block of %r gave %d bytes, wanted %d' % (e.name, len(out), want))
        return out

    def read(self, e):
        if isinstance(e, str):
            e = self.exact.get(e) or self.by_name[e.lstrip('/').lower()]
        return b''.join(self.chunks(e))

    def match(self, globs):
        for e in self.entries[1:]:
            n = e.name.lstrip('/').lower()
            if not globs or any(fnmatch.fnmatchcase(n, g.lstrip('/').lower()) for g in globs):
                yield e


def safe_target(outdir, name):
    """Map an archive path to a path strictly inside outdir, or raise."""
    if '\0' in name or ':' in name:
        raise PsarcError('unsafe path %r' % name)
    parts = [p for p in name.replace('\\', '/').split('/') if p not in ('', '.')]
    if not parts:
        raise PsarcError('empty path %r' % name)
    for p in parts:
        if p == '..' or p != p.rstrip('. ') or _RESERVED.match(p) or any(c in '<>"|?*' or ord(c) < 32 for c in p):
            raise PsarcError('unsafe path %r' % name)
    root = os.path.realpath(outdir)
    target = os.path.realpath(os.path.join(root, *parts))     # also resolves links already in outdir
    if os.path.commonpath([root, target]) != root or target == root:
        raise PsarcError('path escapes the target directory: %r' % name)
    return target


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('archive')
    sub = ap.add_subparsers(dest='cmd', required=True)
    sub.add_parser('info')
    p = sub.add_parser('list'); p.add_argument('globs', nargs='*')
    p = sub.add_parser('extract'); p.add_argument('outdir'); p.add_argument('globs', nargs='+')
    p.add_argument('--max-bytes', type=int, default=1 << 30, help='refuse to write more than this (default 1 GiB)')
    p = sub.add_parser('cat'); p.add_argument('name'); p.add_argument('--head', type=int)
    a = ap.parse_args(argv)
    arc = Psarc(a.archive)
    if a.cmd == 'info':
        print('version %d.%d  %s  files %d  block %#x  toc %#x  flags %#x  blocks %d  unpacked %d bytes' % (
            arc.major, arc.minor, arc.comp, arc.count - 1, arc.block_size, arc.toc_len, arc.flags,
            len(arc.blocks), sum(e.size for e in arc.entries)))
    elif a.cmd == 'list':
        for e in arc.match(a.globs):
            print('%12d  %s' % (e.size, e.name))
    elif a.cmd == 'cat':
        d = arc.read(a.name)
        sys.stdout.buffer.write(d[:a.head] if a.head else d)
    else:
        todo = list(arc.match(a.globs))
        total = sum(e.size for e in todo)
        if total > a.max_bytes:
            raise PsarcError('%d files, %d bytes: over --max-bytes' % (len(todo), total))
        targets = [(e, safe_target(a.outdir, e.name)) for e in todo]    # validate all before writing any
        for e, t in targets:
            os.makedirs(os.path.dirname(t), exist_ok=True)
            with open(t, 'wb') as o:
                for c in arc.chunks(e):
                    o.write(c)
        print('%d files, %d bytes' % (len(todo), total))


if __name__ == '__main__':
    try:
        main()
    except (PsarcError, KeyError) as x:
        sys.exit('error: %s' % x)
