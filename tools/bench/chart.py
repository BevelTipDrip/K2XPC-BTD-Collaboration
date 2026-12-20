# chart.py LOG FRAME OUT.png [FRAMES]: what ran when: jobs per worker, the queue's waits, recorder, GPU batches, flips (KZ_TIMELINE)
import sys,re,cv2,numpy as np,colorsys
ev=[]
for l in open(sys.argv[1],errors='replace'):
    m=re.search(r'timeline\s*([\d.]+) ms\s+\(\+\s*-?[\d.]+\) (.{14}) (\w+) (\w+)',l)
    if m: ev.append((float(m[1]),m[2].strip(),int(m[3],16)&(0xffff if m[2][:3] in('wws','elf') else ~0),int(m[4],16)))
ev.sort(); fl=[e[0] for e in ev if e[1]=='flip']; k=int(sys.argv[2]); n=int(sys.argv[4]) if len(sys.argv)>4 else 2
a,b=fl[k]-.3,fl[k+n]+.3; W=2300; X=lambda t:int((t-a)/(b-a)*W); N=max([e[2] for e in ev if e[1][:3] in('wws','elf') and e[2]<32]+[11])+1; im=np.full((400+N*42,W,3),18,np.uint8)
def col(w):
    h=(int(w[3:])*37%100)/100+(0.5 if w[0]=='e' else 0); r,g,bb=colorsys.hsv_to_rgb(h%1,.65,.95); return (int(bb*255),int(g*255),int(r*255))
def bar(y,s,t,c,txt=''):
    if t>a and s<b:
        cv2.rectangle(im,(X(s),y),(max(X(t),X(s)+1),y+34),c,-1)
        if X(t)-X(s)>7*len(txt)+4: cv2.putText(im,txt,(X(s)+2,y+22),0,.42,(0,0,0),1)
for t,w,x,y in ev:
    if w[:3] in ('wws','elf') and x<N: bar(40+x*42,t-y/1e6,t,col(w),w)
Q=40+N*42+10; st=None; state=None
for t,w,x,y in ev:                                              # queue thread
    if w in ('idle','wait for job','wait label'): st=(t,w,x)
    if w in ('commands','job done','label held') and st:
        bar(Q,st[0],t,{'idle':(70,70,70),'wait for job':(60,60,230),'wait label':(40,140,240)}[st[1]],{'idle':'idle','wait for job':'job %X'%(st[2]&0xffffff),'wait label':'label'}[st[1]]); st=None
R=Q+42; st={}
for t,w,x,y in ev:
    if w=='record': st=t
    if w=='submitted' and st: bar(R,st,t,(200,170,60),''); st=None
    if w=='gpu batch': bar(R+42,t-x/1e3 if x<60000 else t,t,(90,200,90),'')
for t,w,x,y in ev:
    if a<t<b and w in ('flip','user command','user signal','user handler','handler done','copy done'):
        c=(255,255,255) if w=='flip' else (0,220,220); cv2.line(im,(X(t),24),(X(t),R+118),c,1); cv2.putText(im,w,(X(t)+2,18 if w in('flip','user signal') else R+160+({'user command':0,'user handler':16,'handler done':32,'copy done':48}.get(w,0))),0,.42,c,1)
Z=R+84; cv2.rectangle(im,(0,Z),(W,Z+34),(150,150,150),-1)          # main thread: grey runs, red waits
for t,w,x,y in ev:
    if w in('main call','main import'): bar(Z,t-y/1e6,t,(60,60,230) if x&0xffffff==0x627cc else (200,120,60) if x&0xffffff==0x48b18 else (60,160,230),'')
cv2.putText(im,'main',(2,Z+22),0,.45,(0,0,0),1)
for t,w,x,y in ev:
    if w=='ready by ppu': cv2.line(im,(X(t),Z+36),(X(t),Z+44),(0,255,255),1); (x<9 or x>9) and cv2.putText(im,'%X'%x,(X(t)-3,Z+56),0,.35,(0,255,255),1)
for ms in range(int(b-a)+1): cv2.putText(im,str(ms),(X(a+.3+ms),R+232),0,.5,(180,180,180),1)
for i in range(N): cv2.putText(im,str(i),(2,62+i*42),0,.5,(255,255,255),1)
for y,s in ((Q,'queue'),(R,'recorder'),(R+42,'gpu')): cv2.putText(im,s,(2,y+22),0,.45,(255,255,255),1)
cv2.imwrite(sys.argv[3],im[:R+242])
