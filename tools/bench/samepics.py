# samepics.py HEIGHTS [REFERENCE EXE]: every recording replayed with a reference build of the renderer and with the current one; the pictures must be the same byte for byte
import sys,os,glob,subprocess,shutil,time
from concurrent.futures import ThreadPoolExecutor
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..')); H=sys.argv[1].split(','); ref=os.path.abspath(sys.argv[2] if len(sys.argv)>2 else 'build/ref/rsxreplay_before_lowres.exe'); now=os.path.abspath('build/svc/rsxreplay.exe'); T='build/runs/samepics'; shutil.rmtree(T,ignore_errors=True); os.makedirs(T); t=time.time()
def run(j):
    f,h=j; b=os.path.basename(f)[:-4]+'_'+h; r=[]
    for k,e in (('a',ref),('b',now)):
        subprocess.run([e,f,'--height',h,'--shot',T+'/%s_%s_'%(k,b)],capture_output=True); P=sorted(glob.glob(T+'/%s_%s_*.bmp'%(k,b))); r.append([open(p,'rb').read() for p in P]); [os.remove(p) for p in P]
    return b,len(r[0]),r[0]==r[1] and len(r[0])>0
with ThreadPoolExecutor(3) as ex: o=list(ex.map(run,[(f,h) for h in H for f in sorted(glob.glob('bug_reports/*.kzc')+glob.glob('build/runs/caps/*.kzc'))]))
print('%d recordings, %d pictures, differ: %s, %.0f s'%(len(o),sum(x[1] for x in o),[x[0] for x in o if not x[2]] or 'none',time.time()-t)); shutil.rmtree(T)
