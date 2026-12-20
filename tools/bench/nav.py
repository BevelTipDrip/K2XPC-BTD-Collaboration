# nav.py RUN OUT.png "words~seconds" ...: as ks.py, but ready for 1.29's start (numbered pictures only); every step's picture goes into one sheet
import sys,time,glob,os
from PIL import Image
n,out=sys.argv[1:3];r='build/runs/%s/'%n;P=[]
def put(s):
    for _ in range(50):
        try:open(r+'kbm.txt','w').write(s);return
        except OSError:time.sleep(.005)
def shot():
    f=sorted(glob.glob(r+'shots/[0-9]*.bmp'))
    for x in f[:-12]:
        try:os.remove(x)
        except OSError:pass
    return Image.open(f[-2]).convert('RGB').resize((800,450))
def wait(text,limit=90):
    t=time.time()
    while time.time()-t<limit:
        if text in open(r+'log.txt',errors='ignore').read():return True
        time.sleep(.25)
    print('never saw',text);return False
for st in sys.argv[3:]:
    if st.startswith('log:'):wait(st[4:]);continue
    w,_,t=st.partition('~');put('' if w=='.' else w.replace('&',' '));time.sleep(.12 if w!='.' else 0);
    if w!='.':put('')
    time.sleep(float(t or .6));P.append(shot())
w=3;o=Image.new('RGB',(800*w,450*-(-len(P)//w)))
for i,x in enumerate(P):o.paste(x,(800*(i%w),450*(i//w)))
o.save(out)
