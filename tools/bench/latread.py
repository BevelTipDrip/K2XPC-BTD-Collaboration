# latread.py RUN: reads a latency.py run. For each flick: input -> camera turned (KZ_LATENCY's "lat cam") -> flip of the first picture that shows the turn (pictures compared one with the
# next, SHOT=1) -> present of that flip (a run with a window). Times in milliseconds.
import re,sys,glob,os,cv2,numpy as np,bisect
r='build/runs/%s/'%sys.argv[1]; L=open(r+'log.txt',errors='ignore').read().splitlines(); hz=1e7
ev=lambda w:[int(m[1]) for l in L for m in [re.search(r'lat %s (\d+)'%w,l)] if m]
I=ev('input'); F=ev('flip'); S=ev('setflip'); P=ev('present'); C=[(int(m[1]),float(m[2])) for l in L for m in [re.search(r'lat cam (\d+) (\S+)',l)] if m]; ct=[c for c,_ in C]
shots={int(os.path.basename(f)[:-4]):f for f in glob.glob(r+'shots/[0-9]*.bmp')}; print('flips',len(F),'presents',len(P),'pictures',len(shots),'first picture',min(shots) if shots else None)
W={}; n=0
for l in L:
    if 'lat flip' in l: n+=1
    m=re.search(r'wrote \S+/(\d+)\.bmp',l)
    if m: W[int(m[1])]=n # flips before the picture was written: picture k shows flip W[k]-1
def img(k): g=cv2.resize(cv2.imread(shots[k],0),(640,360)).astype(np.float32); return np.abs(cv2.Sobel(g,5,1,0))[30:250,20:380]
out=[]
for t in I:
    k=bisect.bisect_left(ct,t)
    if k<1 or k+50>len(C): continue
    cam=next((C[j][0] for j in range(k,k+50) if abs(C[j][1]-C[k-1][1])>.02),None)
    f=bisect.bisect_left(F,t); pics=[p for p in sorted(shots) if p in W and W[p]-1>=f-1][:14]; shown=None
    if pics and pics[0]-1 in shots:
        base=img(pics[0]-1)
        for p in pics:
            (dx,dy),_=cv2.phaseCorrelate(base,img(p))
            if abs(dx)>2: shown=W[p]-1; break # motion blur hides the turn from one picture to the next, not from the one before the movement
    row=[(cam-t)/hz*1000 if cam else None, (F[shown]-t)/hz*1000 if shown is not None else None]
    if S and shown is not None and shown<len(S): row.append((S[shown]-t)/hz*1000)
    if shown is not None and cam: k2=bisect.bisect_left(F,cam); row.append(shown-k2+1)
    if P and shown is not None: p=bisect.bisect_left(P,F[shown]); row.append((P[p]-t)/hz*1000 if p<len(P) else None)
    out.append(row)
print('camera  asked  flip  [present]  -- per flick: ms after the input; then how many flips after the camera');
for o in out: print('  '.join('%6.1f'%x if x is not None else '   -  ' for x in o))
w=max(len(o) for o in out); a=np.array([[x if x is not None else np.nan for x in o]+[np.nan]*(w-len(o)) for o in out],float); print('median: camera %.1f ms, flip of the first turned picture %.1f ms, the game asked for that flip %.1f ms'%tuple(np.nanmedian(a[:,i]) for i in range(3)))
