# lowres.py [NAME] [HEIGHTS] [ENV=VALUE ..]: replays every recording at 720 lines and at the given lower heights (360,480,540), and measures how far each small picture is from the
# 720-line one reduced to the same size. Contact sheets in build/runs/lowres_NAME. A pass that cannot stand a picture smaller than the console's shows as a large difference.
import sys,os,glob,subprocess,time,numpy as np,cv2
from concurrent.futures import ThreadPoolExecutor
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..')); a=[x for x in sys.argv[1:] if '=' not in x]; name=a[0] if a else 'now'; H=[int(x) for x in (a[1] if len(a)>1 else '360,480,540').split(',')]; env=dict(os.environ,**dict(x.split('=',1) for x in sys.argv[1:] if '=' in x))
T='build/runs/lowres_'+name; os.makedirs(T,exist_ok=True); R='build/runs/lowres_ref'; os.makedirs(R,exist_ok=True); F=sorted(glob.glob('bug_reports/*.kzc')+glob.glob('build/runs/caps/*.kzc'))
def run(j):
    f,h=j; b=os.path.basename(f)[:-4]; d=R if h==720 else T
    if h==720 and glob.glob(d+'/%s_720_*.bmp'%b): return b,h,''
    p=subprocess.run([os.path.abspath('build/svc/rsxreplay.exe'),f,'--height',str(h),'--shot',d+'/%s_%d_'%(b,h)]+(['--validate'] if env.get('VALIDATE') else []),capture_output=True,env=env); t=(p.stdout+p.stderr).decode(errors='ignore'); bad=[l for l in t.splitlines() if 'FATAL' in l or 'VUID' in l or ('validation errors' in l and ' 0 validation' not in l)]
    return b,h,(' exit %d'%p.returncode if p.returncode else '')+' '.join(bad[:2])[:300]
t0=time.time()
with ThreadPoolExecutor(3) as ex: out=list(ex.map(run,[(f,h) for f in F for h in [720]+H]))
for b,h,e in out:
    if e: print(b,h,e)
rows=[]
for f in F:
    b=os.path.basename(f)[:-4]; ref=sorted(glob.glob(R+'/%s_720_*.bmp'%b)); l='%-22s'%b
    if not ref: print(b,'no reference'); continue
    A=cv2.imread(ref[-1]); tiles=[cv2.resize(A,(640,360),interpolation=cv2.INTER_AREA)]
    for h in H:
        q=sorted(glob.glob(T+'/%s_%d_*.bmp'%(b,h)))
        if not q: l+='  %d: none'%h; tiles.append(np.zeros((360,640,3),np.uint8)); continue
        B=cv2.imread(q[-1]); C=cv2.resize(A,(B.shape[1],B.shape[0]),interpolation=cv2.INTER_AREA); s=(16,9); d=np.abs(cv2.resize(B.astype(np.float32),s,interpolation=cv2.INTER_AREA)-cv2.resize(C.astype(np.float32),s,interpolation=cv2.INTER_AREA)); l+='  %d: %dx%d mean %.1f, 16x9 mean %.1f max %.0f'%(h,B.shape[1],B.shape[0],cv2.absdiff(B,C).mean(),d.mean(),d.max()); tiles.append(cv2.resize(B,(640,360),interpolation=cv2.INTER_AREA))
    print(l); rows.append((b,np.hstack(tiles)))
for k in range(0,len(rows),5): cv2.imwrite(T+'/sheet%d.png'%(k//5),np.vstack([cv2.putText(r.copy(),b,(8,20),0,.5,(0,255,255),1) for b,r in rows[k:k+5]]))
print('%.0f s'%(time.time()-t0))
