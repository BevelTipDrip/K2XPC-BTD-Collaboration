# gunplot.py OUT.png REF X0,Y0,X1,Y1 RUN...: the weapon's way over the screen (pixels of 1280x720) in the films of gunfilm.py, REF: the step at whose end the box holds a part of the weapon
import re,sys,cv2,numpy as np
from concurrent.futures import ThreadPoolExecutor
ref=sys.argv[2]; x0,y0,x1,y1=[int(v) for v in sys.argv[3].split(',')]; M=110; rows=[]
def img(n,f):
    g=cv2.GaussianBlur(cv2.cvtColor(cv2.imread('build/runs/%s/shots/%s.bmp'%(n,f)),cv2.COLOR_BGR2GRAY).astype(np.float32),(3,3),0); return np.minimum(np.hypot(cv2.Sobel(g,5,1,0),cv2.Sobel(g,5,0,1)),120)
for n in sys.argv[4:]:
    L=open('build/runs/%s/log.txt'%n,errors='ignore').read(); m=np.load('build/runs/%s/marks.npy'%n); S=open('build/runs/%s/steps.txt'%n).read().split(); P=[]
    for k,(a,b) in enumerate(zip(m,m[1:])): P+=[(k,int(t),f) for t,f in re.findall(r'(\d+) \[0\] gpu: wrote \S+/(\d+)\.bmp',L[a:b])]
    f=[p[2] for p in P if S[p[0]]==ref][-1]; T=img(n,f)[y0:y1,x0:x1]
    def one(p):
        a=img(n,p[2])[max(0,y0-M):y1+M,max(0,x0-M):x1+M]; r=cv2.matchTemplate(a,T,cv2.TM_CCOEFF_NORMED); _,v,_,q=cv2.minMaxLoc(r); sub=lambda l:(l[0]-l[2])/(2*(l[0]-2*l[1]+l[2])) if len(l)==3 and l[0]-2*l[1]+l[2] else 0
        return p[0],(p[1]-P[0][1])/1000,q[0]+sub(r[q[1],max(0,q[0]-1):q[0]+2])-min(M,x0),q[1]+sub(r[max(0,q[1]-1):q[1]+2,q[0]])-min(M,y0),v
    with ThreadPoolExecutor(8) as e: R=np.array(list(e.map(one,P)))
    np.save('build/runs/%s_track.npy'%n,R)
    c=np.full((330,1600,3),255,np.uint8); X=lambda t:int(40+t/R[-1,1]*1540); Y=lambda v:int(165-v*3.6)
    for v in range(-40,41,10): cv2.line(c,(40,Y(v)),(1580,Y(v)),(220,220,220) if v else (150,150,150),1); cv2.putText(c,str(v),(4,Y(v)+4),0,.4,(0,0,0),1)
    for k,w in enumerate(S[:-1]):
        q=R[R[:,0]==k]; cv2.line(c,(X(q[0,1]),0),(X(q[0,1]),330),(180,180,255),1); cv2.putText(c,w,(X(q[0,1])+4,14),0,.5,(0,0,200),1); g=q[q[:,4]>.5]
        if len(g): print('%-6s %-10s sideways %+6.1f .. %+6.1f  up/down %+6.1f .. %+6.1f  (%d of %d matched)'%(n,w,g[:,2].min(),g[:,2].max(),g[:,3].min(),g[:,3].max(),len(g),len(q)))
    for i in range(1,len(R)):
        if min(R[i,4],R[i-1,4])>.5: cv2.line(c,(X(R[i-1,1]),Y(-R[i-1,3])),(X(R[i,1]),Y(-R[i,3])),(0,140,0),2); cv2.line(c,(X(R[i-1,1]),Y(R[i-1,2])),(X(R[i,1]),Y(R[i,2])),(200,60,0),2)
    cv2.putText(c,n+': blue sideways, green up',(1300,320),0,.5,(0,0,0),1); rows.append(c)
cv2.imwrite(sys.argv[1],np.vstack(rows))
