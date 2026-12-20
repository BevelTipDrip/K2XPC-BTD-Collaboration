#!/usr/bin/env python3
"""Applies an update 1.29 .pspatch to the original bytes of an archive entry (read only; nothing is written).

A patch is named by the MD5 of the entry's full path in capitals: MD5("/DATA_PS3/" + path inside data_ps3.psarc, upper case),
as 32 hex digits. Big-endian:
  u32 head   bytes after offset 8 up to the new bytes: they start at 8 + head
  u32 count  how many new bytes the patch carries
  u32 size   size of the patched file
  (u32 at, u32 from) ... until 8 + head: a run of the patched file starting at (at & 0x7FFFFFFF) and lasting until the next run
           (the last one until size); bit 31 of at: 1 = from the original at `from`, 0 = from the new bytes at `from`
  new bytes
An empty patch file stands for an entry the update leaves as it is (see apply())."""
import hashlib, struct


def name(path):
    return hashlib.md5(('/DATA_PS3/' + path).upper().encode()).hexdigest().upper()


def apply(old, patch):
    if not patch:
        return old
    head, count, size = struct.unpack_from('>3I', patch, 0)
    data = 8 + head
    if data + count != len(patch): raise ValueError('patch length: %d + %d != %d' % (data, count, len(patch)))
    runs = [struct.unpack_from('>2I', patch, k) for k in range(12, data, 8)]
    out = bytearray(size)
    for i, (at, src) in enumerate(runs):
        start = at & 0x7FFFFFFF
        end = (runs[i + 1][0] & 0x7FFFFFFF) if i + 1 < len(runs) else size
        if not (start <= end <= size): raise ValueError('run %d: %X..%X outside %X' % (i, start, end, size))
        n = end - start
        if at >> 31:
            if src + n > len(old): raise ValueError('run %d reads the original past its end' % i)
            out[start:end] = old[src:src + n]
        else:
            if src + n > count: raise ValueError('run %d reads past the new bytes' % i)
            out[start:end] = patch[data + src:data + src + n]
    return bytes(out)
