#!/usr/bin/env python3
"""apply_map.py MAP FILE...: replaces the old addresses of MAP by the new ones: function names (sub_/orig_/HOOK(/ASK( with 8
digits) and 0x literals of 5 to 8 digits that are exactly an old address. Prints every file and count."""
import re, sys
m = {}
for l in open(sys.argv[1]):
    if l.strip() and not l.startswith('#'):
        o, n = l.split()[:2]; m[int(o, 16)] = int(n, 16)
for p in sys.argv[2:]:
    s = open(p, newline='').read(); c = [0]
    def name(x):
        v = int(x.group(2), 16)
        if v in m: c[0] += 1; return '%s%08X' % (x.group(1), m[v])
        return x.group(0)
    def lit(x):
        v = int(x.group(1), 16)
        if v in m: c[0] += 1; return '0x%X' % m[v]
        return x.group(0)
    s = re.sub(r'((?:sub_|orig_|HOOK\(|ASK\())([0-9A-F]{8})', name, s)
    s = re.sub(r"\b0x([0-9A-Fa-f]{5,8})(?=(?:u|ull|U|ULL)?\b)", lit, s)  # also with a type suffix (0x...u)
    if c[0]: open(p, 'w', newline='').write(s); print('%4d  %s' % (c[0], p))
