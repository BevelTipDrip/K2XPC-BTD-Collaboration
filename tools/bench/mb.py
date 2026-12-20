# mb.py OUT.png "words~seconds" ..: menu pictures with the boxes the cursor is tested against (green: can be hit, red: selected) and the cursor's place
import sys,time,glob,re
from PIL import Image,ImageDraw
r='build/runs/L1/';P=[]
def put(s):
    for _ in range(50):
        try:open(r+'kbm.txt','w').write(s);return
        except OSError:time.sleep(.005)
for st in sys.argv[2:]:
    w,_,t=st.partition('~');put('' if w=='.' else w.replace('&',' '));time.sleep(float(t))
    if w!='.':
        if not w.startswith('cursor'):put('');time.sleep(.6)
    im=Image.open(sorted(glob.glob(r+'shots/*.bmp'))[-2]).convert('RGB').resize((1280,720));d=ImageDraw.Draw(im)
    L=open(r+'log.txt',errors='replace').read().split('\n');k=[i for i,x in enumerate(L) if 'menu: cursor' in x]
    if k:
        m=re.search(r'cursor (\S+) (\S+)',L[k[-1]]);x,y=float(m[1]),float(m[2])
        for q in L[k[-1]+1:]:
            b=re.search(r'menu:   (\w+) of (\w+) at (\S+) (\S+) (\S+) (\S+)(.*)',q)
            if not b:break
            a=[float(b[i]) for i in (3,4,5,6)];d.rectangle((a[0],a[1],a[0]+a[2],a[1]+a[3]),outline=(255,60,60) if 'selected' in b[7] else (60,255,60) if 'focus' in b[7] else (90,90,255))
        d.line((x-6,y,x+6,y),fill=(255,255,0));d.line((x,y-6,x,y+6),fill=(255,255,0))
        for b in re.findall(r'menu:   part (\S+) (\S+) (\S+) (\S+)','\n'.join(L[k[-1]:])):a=[float(q) for q in b];d.rectangle((a[0],a[1],a[0]+a[2],a[1]+a[3]),outline=(255,255,255))
    P.append(im)
w=2;o=Image.new('RGB',(960*w,540*-(-len(P)//w)))
for i,x in enumerate(P):o.paste(x.resize((960,540)),(960*(i%w),540*(i//w)))
o.save(sys.argv[1])
