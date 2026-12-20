# ks.py NAME OUT.png "words~seconds" ... : holds the keys of each step in turn (.=nothing), then writes the latest picture
import sys,time,glob,os
from PIL import Image
n,out=sys.argv[1:3];r='build/runs/%s/'%n
def put(s):
    for _ in range(50):
        try:open(r+'kbm.txt','w').write(s);return
        except OSError:time.sleep(.005)
for _ in range(60): # until the game runs
    if len(glob.glob(r+'shots/*.bmp'))>3:break
    time.sleep(1)
for st in sys.argv[3:]:
    w,_,t=st.partition('~');put('' if w=='.' else w.replace('&',' '));time.sleep(float(t or .12));put('');time.sleep(.12)
for _ in range(40):
    if len(glob.glob(r+'shots/*.bmp'))>3:break
    time.sleep(1)
time.sleep(.7);f=sorted(glob.glob(r+'shots/*.bmp'))
for x in f[:-30]:os.remove(x)
Image.open(f[-2]).resize((1120,630)).save(out);print(f[-2][-10:-4])

l=[x for x in open(r+'log.txt',errors='ignore') if '] me ' in x or 'valve:' in x or 'charge:' in x];print(''.join(l[-1:]).strip()[:200])
