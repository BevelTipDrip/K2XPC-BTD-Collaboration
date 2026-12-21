# guntrack.py X0,Y0,X1,Y1 RUN...: where the weapon stands on the screen, frame by frame, during the flicks of sway.py (pictures of every frame: SHOT=1 FPS=60 H=720). The box holds a part of the weapon in the picture at rest.
import re,sys,cv2,numpy as np
x0,y0,x1,y1=[int(v) for v in sys.argv[1].split(',')]; M=90; out={}
def img(n,f):
    g=cv2.GaussianBlur(cv2.cvtColor(cv2.imread('build/runs/%s/shots/%s.bmp'%(n,f)),cv2.COLOR_BGR2GRAY).astype(np.float32),(3,3),0); a=np.hypot(cv2.Sobel(g,5,1,0),cv2.Sobel(g,5,0,1)); return np.minimum(a,120)
for n in sys.argv[2:]:
    L=open('build/runs/%s/log.txt'%n,errors='ignore').read(); m=np.load('build/runs/%s/marks.npy'%n); view=(0,0); t=0; F=[]
    cut=[re.findall(r'gun \w+ cam \w+ (\S+) view (\S+) (\S+)|wrote \S+/(\d+)\.bmp',L[a:b]) for a,b in zip(m,m[1:])]
    f=[k[3] for k in cut[0] if k[3]]; T=img(n,f[-1])[y0:y1,x0:x1]
    for s,c in enumerate(cut):
        for k in c:
            if k[0]: t=float(k[0]); view=(float(k[1]),float(k[2]))
            else:
                a=img(n,k[3])[max(0,y0-M):y1+M,max(0,x0-M):x1+M]; r=cv2.matchTemplate(a,T,cv2.TM_CCOEFF_NORMED); _,v,_,p=cv2.minMaxLoc(r)
                def sub(l): return (l[0]-l[2])/(2*(l[0]-2*l[1]+l[2])) if len(l)==3 and l[0]-2*l[1]+l[2] else 0 # between the pixels
                F.append((s,t,view[0],view[1],p[0]+sub(r[p[1],max(0,p[0]-1):p[0]+2])-min(M,x0),p[1]+sub(r[max(0,p[1]-1):p[1]+2,p[0]])-min(M,y0),v))
    F=np.array(F); out[n]=F
    q=F[F[:,0]==0]; print('%-5s at rest    wanders %.1f px sideways, %.1f px up and down'%(n,np.ptp(q[:,4]),np.ptp(q[:,5])))
    for s,w in ((1,'turn right'),(2,'turn left'),(3,'look up'),(4,'look down'),(5,'strafe')):
        q=F[F[:,0]==s]; a=np.hypot(np.gradient(np.unwrap(np.radians(q[:,2]))),np.gradient(np.radians(q[:,3])))*57.3; mv=np.where(a>.03)[0]; mv=np.where(q[:,1]<q[0,1]+.6)[0] if s==5 else mv; stop=mv[-1]+1 if len(mv) else 0; stop=min(stop,len(q)-1); rest=np.median(q[-15:,4:6],axis=0); d=np.hypot(*(q[:,4:6]-rest).T); ok=q[:,6]>.45
        l=np.where((d>2)&ok)[0]; l=l[l>=stop]; print('%-5s %-10s match %.2f  while turning %5.1f px off, after the view stops %5.1f px, over 2 px for %.2f s'%(n,w,np.median(q[:,6]),d[:stop][ok[:stop]].max() if ok[:stop].any() else -1,d[stop:][ok[stop:]].max() if ok[stop:].any() else -1,q[l[-1],1]-q[stop,1] if len(l) else 0))
np.save('build/runs/guntrack.npy',out,allow_pickle=True)
