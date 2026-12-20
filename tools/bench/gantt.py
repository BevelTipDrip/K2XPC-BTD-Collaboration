import sys,re,cv2,numpy as np
ev=[]
for l in open(sys.argv[1],errors='replace'):
    m=re.match(r'(?:timeline)?\s*([\d.]+) ms\s+\(\+\s*-?[\d.]+\) (.{14}) (\w+) (\w+)',l)
    if m:ev.append((float(m[1]),m[2].strip(),int(m[3],16),int(m[4],16)))
ev.sort();fl=[e[0] for e in ev if e[1]=='flip'];k=int(sys.argv[2]);a,b=fl[k]-.2,fl[k+1]+.5
C={'wws19':(80,80,255),'wws20':(255,120,60),'wws09':(60,220,60),'wws13':(0,220,220),'wws14':(0,180,220),'wws15':(220,60,220),'wws16':(200,90,220),'wws08':(120,255,160),'wws11':(0,120,255),'wws18':(255,255,0),'wws07':(160,160,255),'wws17':(255,200,160),'wws04':(90,90,90),'wws01':(60,90,120),'wws02':(90,60,120),'wws23':(60,120,90),'wws05':(40,60,60),'wws06':(255,255,255),'wws21':(200,255,200),'wws03':(120,60,160),'wws22':(0,0,255)}
W=1900;X=lambda t:int((t-a)/(b-a)*W);im=np.full((870,W,3),20,np.uint8)
for t,w,x,y in ev:
    if w[:3] in('wws','elf') and x<13:
        s=t-y/1e6
        if t>a and s<b:
            cv2.rectangle(im,(X(s),30+x*50),(max(X(t),X(s)+1),70+x*50),C.get(w,(120,120,120)),-1)
            if X(t)-X(s)>22:cv2.putText(im,w[3:],(X(s)+2,55+x*50),0,.45,(0,0,0) if sum(C.get(w,(120,)*3))>380 else (255,255,255),1)
for t,w,x,y in ev:
    if a<t<b and w in('flip','user command','user signal','wait for job','job done'):
        cv2.line(im,(X(t),18),(X(t),530),(255,255,255),1);cv2.putText(im,w,(X(t)-30,14 if w!='user signal' else 545),0,.42,(255,255,255),1)
for ms in range(int(b-a)+1):cv2.putText(im,str(ms),(X(a+.2+ms),562),0,.4,(180,180,180),1)
cv2.imwrite(sys.argv[3],im)
