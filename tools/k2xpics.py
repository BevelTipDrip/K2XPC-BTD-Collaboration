"""Which picture first shows a flick, against the frame that read it: proves how the marks of k2xlatency.py belong together.  py -3.14 kb/tools/k2xpics.py RUN FOLDER
The run: k2xauto.py, view flick, K2X_SETTINGS=fps=60,resolution=720,motion_blur=0,msaa=0 and KZ_LATENCY=1,KZ_SHOT=2,KZ_SHOT_DIR=FOLDER (some 5 GB; pictures of the game: delete them after, never into git). Written 2026-12-29 (input-latency)."""
import re,json,os,sys,numpy as np
from PIL import Image
n,D=sys.argv[1:3]; T=open('../captures/auto/%s.log'%n,errors='replace').read(); t=lambda w: np.array([int(x) for x in re.findall(w+r' (\d+)',T)],float)/1e4
S,F,I=t('lat setflip'),t('lat flip'),t('lat input'); C=np.array([(int(a)/1e4,float(b)) for a,b in re.findall(r'lat cam (\d+) (-?[\d.]+)',T)]); j=json.load(open('../captures/auto/%s.json'%n))['stretches'][0]; a,b=j['from']/1e6,j['to']/1e6
hs={int(f[:-4]) for f in os.listdir(D) if re.fullmatch(r'\d+\.bmp',f)}
img=lambda k: np.asarray(Image.open('%s/%06d.bmp'%(D,k)).convert('L').resize((640,360)),np.float32)[40:250]
def shift(x,y):
    f=lambda z:(lambda q:q-q.mean())(np.abs(np.diff(z,axis=1)).sum(0)); x,y=f(x),f(y); L=60; c=[(x[L+d:570+d]*y[L:570]).sum()/np.sqrt((x[L+d:570+d]**2).sum()*(y[L:570]**2).sum()+1e-9) for d in range(-L,L)]; return int(np.argmax(c))-L
out=[]
for x in I[(I>a)&(I<b-300)]:
    i=np.searchsorted(C[:,0],x); m=np.flatnonzero(np.abs(C[i:i+40,1]-C[i-1,1])>.25)
    if not len(m): continue
    k=int(np.searchsorted(S,C[i+m[0],0])); pic=k+1
    base=[p for p in (pic-3,pic-4) if p in hs]
    if not base: continue
    B=img(base[0]); first=next((p for p in range(pic-2,pic+9) if p in hs and abs(shift(B,img(p)))>=2),None)
    if first is not None: out.append((first-pic,pic%2))
o=np.array(out); print('flicks',len(o)); [print('  the picture of the frame that read it %s: first turned picture less that one:'%('exists' if e==0 else 'was not taken'),dict(zip(*[z.tolist() for z in np.unique(o[o[:,1]==e,0],return_counts=True)]))) for e in (0,1) if (o[:,1]==e).any()]
w=(S>a)&(S<b); print('frames waiting just before the game hands over the next:',dict(zip(*[z.tolist() for z in np.unique((np.arange(len(S))-np.searchsorted(F,S))[w],return_counts=True)])))
# every picture round a flick: its shift against the angle that frame k-o read
i=np.searchsorted(S,C[:,0]); yaw=np.full(len(S)+1,np.nan); 
for x,y in zip(i,C[:,1]): yaw[x]=y                               # the last read before setflip k belongs to it
X=[]; Y=[]
for x in I[(I>a)&(I<b-300)]:
    k0=int(np.searchsorted(S,x)); base=next((p for p in range(k0-4,k0-8,-1) if p in hs),None)
    if base is None: continue
    B=img(base)
    for p in range(k0-1,k0+9):
        if p in hs: X.append(shift(B,img(p))); Y.append((p-1,base-1))
X=np.array(X,float); Y=np.array(Y); print('%d pictures round the flicks'%len(X))
for o in range(-2,5):
    d=np.array([yaw[p-o]-yaw[q-o] for p,q in Y]); d=(d+180)%360-180; ok=np.isfinite(d)&(np.abs(X)<58); s,c=np.polyfit(d[ok],X[ok],1); r=X[ok]-s*d[ok]-c; print('  flip k shows what was read before setflip k-%d: spread %.2f px, %.1f px a degree, correlation %.4f'%(o,r.std(),s,np.corrcoef(d[ok],X[ok])[0,1]))
