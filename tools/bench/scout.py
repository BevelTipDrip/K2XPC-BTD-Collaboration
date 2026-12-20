# scout.py RUN OUT.png "words~seconds" ...: holds words, prints where the player is after each step, one sheet of pictures
import sys,time,re,glob
from PIL import Image
r='build/runs/%s/'%sys.argv[1];P=[]
def put(s):
    for _ in range(50):
        try:open(r+'kbm.txt','w').write(s);return
        except OSError:time.sleep(.005)
def me():m=re.findall(r'\] me (\S+) (\S+) (\S+) looking (\S+)',open(r+'log.txt',errors='ignore').read());return ' '.join(m[-1])
for st in sys.argv[3:]:
    w,_,t=st.partition('~');put(w.replace('&',' '));time.sleep(float(t));put('');time.sleep(1.15);print('%-34s %s'%(st,me()))
    P.append(Image.open(sorted(glob.glob(r+'shots/[0-9]*.bmp'))[-2]).convert('RGB').resize((640,360)))
w=4;o=Image.new('RGB',(640*w,360*-(-len(P)//w)))
for i,x in enumerate(P):o.paste(x,(640*(i%w),360*(i//w)))
o.save(sys.argv[2])
