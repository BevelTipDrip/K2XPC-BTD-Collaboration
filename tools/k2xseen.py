"""What is seen: the game's step of time against the time between the two refreshes of the monitor that show it, and how long after the step that is.

    py -3.14 kb/tools/k2xseen.py RUN [RUN ...]     runs of k2xauto.py with KZ_PACE_LOG=<captures>/auto/RUN.pace in the environment

Frames are matched over the whole file by its hitches, where the times are not even: in an even stretch every shift fits. "wrong" is what makes movement look uneven, whatever the frame times say. Written 2026-12-28 (present-thread).
"""
import json, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.dont_write_bytecode = True
import k2xscreen as S
if len(sys.argv) < 2 or sys.argv[1] in ('-h', '--help'): sys.exit(__doc__)
# what is seen: the game's step of time against the time between the two refreshes that show it. Frames matched over the whole file by its hitches
def read(p): raw=open(p,'rb').read(); r=np.frombuffer(raw[:len(raw)//S.T.itemsize*S.T.itemsize],S.T); i=lambda x:x.astype(np.int64); f,v,g=(r[r['kind']==k] for k in (1,2,3)); return i(f['d']),i(v['a']),i(g['a']),i(g['b'])/1e3
def match(call,gh):
    ds=np.diff(gh)/1e6; k0=np.searchsorted(call,gh[0]); best=(-2,0)
    for lag in range(-1,9):
        j=k0+lag; m=min(len(gh),len(call)-j); w=(np.abs(ds[:m-1]-4.22)>1.2)&(ds[:m-1]<3000); c=np.corrcoef(np.diff(call[j:j+m])[w]/1e6,ds[:m-1][w])[0,1]
        if c>best[0]: best=(c,j)
    return best[1]
def line(n,view,a,b,call,vt,gh,gt,j):
    k=np.flatnonzero((gh>=a)&(gh<b)); k=k[k+j<len(call)-1]; c=call[k+j]; p=np.searchsorted(vt,c,'right'); ok=p<len(vt); k,p=k[ok],p[ok]; s=np.diff(gt[k]); R=np.diff(vt[p])/1e6; C=np.diff(call[k+j])/1e6; e=R-s; dj=np.abs(np.diff(R))
    print('%-10s %-6s | step sd %.3f | refresh sd %.3f 1%% %4.0f | wrong on the screen: sd %.3f, 99 %% %.2f, over 0.25 ms %5.1f %% | step to refresh %.1f ms'%(n,view,s.std(),R.std(),1000/np.percentile(R,99),e.std(),np.percentile(np.abs(e),99),100*(np.abs(e)>.25).mean(),np.median((vt[p]-gh[k])/1e6)))
for n in sys.argv[1:]:
    call,vt,gh,gt=read(os.path.join(S.AUTO,n+'.pace')); j=match(call,gh)
    for z in json.load(open(os.path.join(S.AUTO,n+'.json')))['stretches']: line(n,z['view'],z['from']+5e8,z['to'],call,vt,gh,gt,j)
