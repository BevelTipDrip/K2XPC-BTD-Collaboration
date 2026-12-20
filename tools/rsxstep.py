#!/usr/bin/env python3
"""Contact sheet of render targets after chosen draws of a capture: rsxstep.py FILE FRAME OUT.png [--amp X] [--crop X,Y,W,H] DRAW[:hexoffset,pitch,w,h] ..."""
import os, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(__file__))
from rsxdump import records
from PIL import Image, ImageDraw
f, want, out = sys.argv[1], int(sys.argv[2]), sys.argv[3]; args = sys.argv[4:]; amp = 1.0
if args[0] == '--amp': amp = float(args[1]); args = args[2:]
crop = None
if args[0] == '--crop': crop = list(map(int, args[1].split(','))); args = args[2:]
exe = os.path.abspath(os.environ.get('REPLAY', 'build/svc/rsxreplay.exe')); R, k, n, base, at = {}, 0, 0, 0, {}; g = lambda x: R.get(x, 0)
for t, a, c, p, m in records(f):
    if t == 3: k += 1; n = 0
    if k > want: break
    if t != 1: continue
    if a == 0x1808 and c:
        n += 1
        if k < want: base += 1
        else: at[n] = (g(0x210), g(0x20C), g(0x200) >> 16, g(0x204) >> 16)
    R[a] = c
tiles = []
for x in args:
    d, _, s = x.partition(':'); d = int(d); o, pitch, w, h = at[d]
    if s: q = s.split(','); o, pitch, w, h = int(q[0], 16), *map(int, q[1:])
    with tempfile.TemporaryDirectory() as td:
        subprocess.run([exe, f, '--until', str(base + d), '--shot', td + '/', '--surface', '%X,%d,%d,%d' % (0xC0000000 + o, pitch, w, h)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        im = Image.open(td + '/surface.bmp').convert('RGB')
    if crop: im = im.crop((crop[0], crop[1], crop[0] + crop[2], crop[1] + crop[3]))
    im = im.point(lambda v: min(255, int(v * amp))); im.thumbnail((640, 360)); im = im.resize((640, 640 * im.height // im.width), Image.NEAREST); t = Image.new('RGB', (640, 360)); t.paste(im); ImageDraw.Draw(t).text((6, 6), '%d  %X %dx%d' % (d, o, w, h), fill=(255, 255, 0)); tiles.append(t)
S = Image.new('RGB', (1920, 360 * ((len(tiles) + 2) // 3)))
for i, t in enumerate(tiles): S.paste(t, (i % 3 * 640, i // 3 * 360))
S.save(out)
