# valve.py OUT.png TURN..: from the checkpoint to the wheel, take hold, then do the turning steps ("words~seconds"); a picture after each
import sys,time,glob,re
from PIL import Image
out=sys.argv[1];r='build/runs/L1/';P=[]
def put(s):
    for _ in range(50):
        try:open(r+'kbm.txt','w').write(s);return
        except OSError:time.sleep(.005)
def tail():return open(r+'log.txt',errors='replace').read()[-6000:]
def me():
    m=re.findall(r'me (\S+) (\S+) (\S+) looking (\S+)',tail());return [float(x) for x in m[-1]]
def arrive(path,t):
    put('path/'+'/'.join('%g/%g'%p for p in path));e=time.time()+t
    while time.time()<e:
        a=me()
        if abs(a[0]-path[-1][0])+abs(a[1]-path[-1][1])<.7:return True
        time.sleep(.1)
    return False
t0=time.time();w=[(86.5,140.6),(80.3,138.8),(79.3,132),(78,120),(79,116.5),(87,116.5),(90.5,112),(88,106),(87,108.8),(85,109.3),(83.2,108.6),(83.4,104.5),(82.4,102.9)]
d=me();k=min(range(len(w)),key=lambda i:abs(w[i][0]-d[0])+abs(w[i][1]-d[1]))
print('arrived',arrive(w[k:],45),me(),'%.1f s'%(time.time()-t0))
put('face/81/102.8');time.sleep(.7);held=False
for _ in range(8):
    put('e');time.sleep(.15);put('face/81/102.8');time.sleep(.6)
    if 'valve: ' in tail()[-1500:]:held=True;break
put('');print('holding the wheel',held);time.sleep(.6);t1=time.time()
for st in sys.argv[2:]:
    a,_,t=st.partition('~');put('' if a=='.' else a.replace('&',' '));time.sleep(float(t));P.append(sorted(glob.glob(r+'shots/*.bmp'))[-2])
put('');time.sleep(.4);w=3;o=Image.new('RGB',(640*w,360*-(-len(P)//w)))
for k,x in enumerate(P):o.paste(Image.open(x).resize((640,360)),(640*(k%w),360*(k//w)))
o.save(out)
