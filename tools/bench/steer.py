# steer.py RUN OUT.png STEP ...: like scout.py, for a running section.py. STEP: "h90" turns to heading 90 as the log counts it, else "words~seconds". A picture after each step.
import sys,time,re,glob
from PIL import Image
r='build/runs/%s/'%sys.argv[1];P=[]
def put(s):
    for _ in range(50):
        try:open(r+'kbm.txt','w').write(s);return
        except OSError:time.sleep(.005)
def me():return [float(x) for x in re.findall(r'\] me (\S+) (\S+) (\S+) looking (\S+)',open(r+'log.txt',errors='ignore').read())[-1]]
def fresh():
    a=len(re.findall(r'\] me ',open(r+'log.txt',errors='ignore').read())); t=time.time()
    while time.time()-t<3 and len(re.findall(r'\] me ',open(r+'log.txt',errors='ignore').read()))==a: time.sleep(.03)
    return me()
K=30/600 # degrees for one unit of look held 1 s, measured below
for st in sys.argv[3:]:
    if st[0]=='h' and st[1:].lstrip('-').isdigit():
        for _ in range(4):
            d=(float(st[1:])-fresh()[3]+180)%360-180
            if abs(d)<4: break
            v=max(-3000,min(3000,d/K)); put('look/%d/0'%v); time.sleep(abs(d/K/v)); put(''); time.sleep(.1)
    else: w,_,t=st.partition('~');put(w.replace('&',' '));time.sleep(float(t or .2));put('')
    time.sleep(.45); m=fresh(); print('%-24s %.1f %.1f %.1f  %.0f'%(st,*m)); P.append(Image.open(sorted(glob.glob(r+'shots/[0-9]*.bmp'))[-2]).convert('RGB').resize((640,360)))
w=4;o=Image.new('RGB',(640*w,360*-(-len(P)//w)))
for i,x in enumerate(P):o.paste(x,(640*(i%w),360*(i//w)))
o.save(sys.argv[2])
