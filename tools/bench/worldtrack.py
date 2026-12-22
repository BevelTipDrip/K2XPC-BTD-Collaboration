# worldtrack.py NAME: a film of gunfilm.py (SHOT=1, KZ_CAM_LOG=1): the way the WORLD takes over the screen between two frames (ORB points fitted with a turn of the camera) against the turn the camera's matrix logged
import re,sys,cv2,os,numpy as np
from concurrent.futures import ThreadPoolExecutor
n=sys.argv[1]; r='build/runs/'+n; L=open(r+'/log.txt',errors='ignore').read(); m=np.load(r+'/marks.npy'); S=open(r+'/steps.txt').read().split()
P=[(k,int(t),f) for k,(a,b) in enumerate(zip(m,m[1:])) for t,f in re.findall(r'(\d+) \[0\] gpu: wrote \S+/(\d+)\.bmp',L[a:b])]
def feat(p):
    g=cv2.cvtColor(cv2.imread('%s/shots/%s.bmp'%(r,p[2])),cv2.COLOR_BGR2GRAY); mask=np.full(g.shape,255,np.uint8); mask[330:,380:900]=0; o=cv2.ORB_create(1500,fastThreshold=8); return o.detectAndCompute(cv2.createCLAHE(4).apply(g),mask)
with ThreadPoolExecutor(8) as e: F=list(e.map(feat,P))
bf=cv2.BFMatcher(cv2.NORM_HAMMING,True); FL=640/np.tan(np.radians(float(os.environ.get('FOV','70'))/2)); K=np.array([[FL,0,640],[0,FL,360],[0,0,1]]); Ki=np.linalg.inv(K); R=[]
for i in range(1,len(P)):
    (a,da),(b,db)=F[i-1],F[i]; o=[np.nan]*4
    if da is not None and db is not None:
        q=bf.match(da,db); 
        if len(q)>25:
            A=np.float32([a[x.queryIdx].pt for x in q]); B=np.float32([b[x.trainIdx].pt for x in q]); M,ok=cv2.estimateAffinePartial2D(A,B,method=cv2.RANSAC,ransacReprojThreshold=4)
            if M is not None and ok.sum()>18: c=M@np.array([640,360,1])-[640,360]; o=[np.degrees(np.arctan(c[0]/FL)),np.degrees(np.arctan(c[1]/FL)),np.degrees(np.arctan2(M[1,0],M[0,0])),np.hypot(M[0,0],M[1,0])]
    R.append(o)
R=np.array(R); Q=np.array([[float(x) for x in g] for g in re.findall(r'frame alpha \S+ yaw (\S+) pitch (\S+) mouse',L[m[0]:m[-1]])]); y=np.degrees(np.unwrap(np.radians(Q[:,0]))); d=np.stack([np.diff(y),np.diff(Q[:,1])],1)
best=min(((np.nanmedian(np.abs(np.abs(R[:len(d)-l if len(d)-l<len(R) else len(R),0])-np.abs(d[l:l+len(R),0][:len(R)]))) if len(d)>l+20 else 9),l) for l in range(0,1)); 
np.save(r+'_world.npy',np.c_[[p[0] for p in P[1:]],[p[1] for p in P[1:]],R]); np.save(r+'_cam.npy',d); print(len(P),'pictures',len(Q),'camera frames')
for k,w in enumerate(S[:-1]):
    i=[j for j in range(len(R)) if P[j+1][0]==k]; print(w,len(i),'found',int(np.isfinite(R[i,0]).sum()),'yaw a frame:',np.array2string(R[i,0],precision=2,suppress_small=True,max_line_width=400,threshold=999)); print('   roll sum %.2f, size %.4f'%(np.nansum(R[i,2]),np.nanprod(R[i,3])))
