#!/usr/bin/env python3
"""Which draws change a pixel: rsxpixel.py FILE FRAME FIRST LAST SURFACE,PITCH,W,H X,Y [X,Y ...]. Halves the range, so it finds a few changes quickly."""
import os, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(__file__))
from rsxdump import records
from PIL import Image
f, want, a, b, sf = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4]), sys.argv[5].split(','); pts = [tuple(map(int, p.split(','))) for p in sys.argv[6:]]
exe = os.path.abspath(os.environ.get('REPLAY', 'build/svc/rsxreplay.exe')); base = k = 0
for t, m, c, p, n in records(f):
    if t == 3: k += 1
    if k >= want: break
    base += t == 1 and m == 0x1808 and c != 0
seen = {}
def at(d):
    if d not in seen:
        with tempfile.TemporaryDirectory() as td:
            subprocess.run([exe, f, '--until', str(base + d), '--shot', td + '/', '--surface', '%X,%s' % (0xC0000000 + int(sf[0], 16), ','.join(sf[1:]))], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            im = Image.open(td + '/surface.bmp').convert('RGB'); seen[d] = [im.getpixel(p) for p in pts]
    return seen[d]
def find(lo, hi, i):
    if at(lo)[i] == at(hi)[i]: return
    if hi - lo == 1: print('pixel %s: draw %d changes %s to %s' % (pts[i], hi, at(lo)[i], at(hi)[i])); return
    m = (lo + hi) // 2; find(lo, m, i); find(m, hi, i)
for i in range(len(pts)): find(a, b, i)
