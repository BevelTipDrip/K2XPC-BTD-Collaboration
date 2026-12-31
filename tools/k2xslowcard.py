"""How busy the card is in the slow frames of each view against the ordinary ones: our timestamps on the card, and the driver's usage and watts nearest in time.

    py -3.14 kb/tools/k2xslowcard.py RUN ..      (in kb; runs of k2xauto.py with K2X_RECORD=1 and k2xnvml.py beside them)

A frame is the time from flip to flip on the queue thread; the card's work is given to the frame it falls into, not to the one it is for. Written 2026-12-31, the user's question. Needs numpy.
"""
import json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.dont_write_bytecode = True
import numpy as np, k2xjobs as K
I=lambda q:q.astype(np.int64)
for r in sys.argv[1:]:
    n,e=K.load('../captures/waits/auto-%s.waits'%r); k=dict(K.W.K); k.update(K.KIND); J=json.load(open('../captures/auto/%s.json'%r)); nv=np.genfromtxt('../captures/auto/%s.nv.csv'%r,delimiter=',',names=True,invalid_raise=False)
    for s in J['stretches']:
        x=e[(e['t0']>=s['from'])&(e['t0']<s['to'])]; f=np.sort(I(x[x['kind']==k['FLIP']]['t0'])); d=np.diff(f)/1e6; N=len(d)
        g=x[np.isin(x['kind'],[k['GPU_DRAWS'],k['GPU_COPIES']])]; g=g[np.argsort(g['t0'])]; a=I(g['t0']); b=np.maximum.accumulate(I(g['t1'])); a=np.maximum(a,np.r_[0,b[:-1]]); b=np.maximum(a,b); w=np.zeros(N); i=np.searchsorted(f,a,'right')-1
        for q,u,v in zip(i.tolist(),a.tolist(),b.tolist()):
            while u<v and 0<=q<N: z=min(v,int(f[q+1])); w[q]+=(z-u)/1e6; u=z; q+=1
        def cover(kind,ad=None):
            y=x[x['kind']==k[kind]]; y=y if ad is None else y[y['a']==ad]; o=np.zeros(N); i=np.searchsorted(f,I(y['t0']),'right')-1; m=(i>=0)&(i<N); np.add.at(o,i[m],(I(y['t1'])-I(y['t0']))[m]/1e6); return np.minimum(o,d)
        idle=cover('QUEUE_STAGE',1); job=cover('QUEUE_JOB'); slow=d>=np.percentile(d,95) ; mid=(d>=np.percentile(d,30))&(d<=np.percentile(d,70));
        t=nv[nv.dtype.names[0]].astype(float); t=t*(1e9 if t.max()<1e8 else 1); 
        print('%s %-6s %d frames'%(r,s['view'],N))
        for lab,m in (('ordinary (30 to 70 %)',mid),('slowest 5 %',slow),('slowest 1 %',d>=np.percentile(d,99))):
            c=(f[1:]+f[:-1])[m]/2; j=np.clip(np.searchsorted(t,c),0,len(t)-1); cols={q:np.nanmean(nv[q][j]) for q in nv.dtype.names[1:]}
            print('   %-22s frame %.2f ms | card works %.2f ms = %3.0f %%, stands still %.2f | drawing thread waits for work %.2f, commands wait for a job %.2f | driver: %s'%(lab,d[m].mean(),w[m].mean(),100*w[m].sum()/d[m].sum(),(d[m]-w[m]).mean(),idle[m].mean(),job[m].mean(),', '.join('%s %.0f'%(q,v) for q,v in cols.items())))
