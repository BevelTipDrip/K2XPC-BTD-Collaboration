"""Summarises harness failures per instruction form. usage: report.py <workdir>"""
import collections
import sys

import model as m

W = sys.argv[1]
code = {int(x[0], 16): [int(w, 16) for w in x[1:]] for x in (l.split() for l in open(W + '/snippets.txt'))}
bad = collections.defaultdict(list)
for line in open(W + '/result.txt'):
    if line.startswith('FAIL'):
        ws = code[int(line.split()[1], 16)]
        bad[m.form(ws[0]) if len(ws) == 1 else 'sequence'].append((ws, line.strip()))
for f, v in sorted(bad.items()):
    print(f'{f}: {len(v)} mismatches')
    for ws, l in v[:4]:
        print('   ', ' '.join('%08X' % w for w in ws), l)
