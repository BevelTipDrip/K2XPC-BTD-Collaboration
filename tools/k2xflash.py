"""Pictures of one view, taken one second apart by k2xauto.py (--shots 6): how colourful each is, and how much of the picture changes its colour (not its brightness) from one to the next.

    py -3.14 kb/tools/k2xflash.py NAME [NAME ...]         (the runs of k2xauto.py, view smoky)

A steady view stays under 1 %; light of random colours on the objects made 5 to 8 % (2026-12-27: frame times had shown nothing). Needs numpy and Pillow.
"""
import sys,glob,numpy as np; from PIL import Image
for n in sys.argv[1:]:
    f=sorted(glob.glob('../captures/auto/%s-smoky*.jpg'%n)); c=[]
    for p in f: a=np.asarray(Image.open(p).convert('RGB').resize((640,360)),float); m=a.mean(2,keepdims=True); c.append(a-m)
    print('%-10s %d pictures; colourfulness %s; colour changed by more than 12 in %s %% of the picture'%(n,len(f),' '.join('%.1f'%np.abs(x).mean() for x in c),' '.join('%.1f'%(100*(np.abs(x-y).max(2)>12).mean()) for x,y in zip(c,c[1:]))))
