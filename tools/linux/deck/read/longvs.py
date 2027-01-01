"""longvs.py RUN: a Deck run with jobs: the frames whose main thread took longest from one start of a frame to the next, against the ordinary ones: what there is more of (ms a frame)"""
import sys,json,collections,numpy as np; sys.path.insert(0,'tools'); import k2xjobs as J
K=J.KIND; n=sys.argv[1]; names,E=J.load('../captures/deck/%s.waits'%n); names=list(names); ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)]); j=json.load(open('../captures/deck/%s.json'%n)); s=j['stretches'][0]
raw=open('../captures/deck/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW); g=np.sort(r['v'][r['kind']==3][:,0].astype('i8')); g=g[np.r_[True,np.diff(g)>4e6]]; t=E['t0'].astype('i8'); lo=max(s['from'],t.min()+1e9); g=g[(g>lo)&(g<s['to'])]; d=np.diff(g)/1e6
print('game steps: %d, middle %.1f ms, p95 %.1f, p99 %.1f, longest %.1f'%(len(d),np.median(d),np.percentile(d,95),np.percentile(d,99),d.max()))
order=np.argsort(t); e=E[order]; t=t[order]; job=(e['kind']==K['JOB']); ms=(e['t1'].astype('i8')-e['t0'].astype('i8'))/1e6; idx=np.searchsorted(g,t,'right')-1; ok=(idx>=0)&(idx<len(d)); A={}
def add(k,m): v=np.zeros(len(d)); np.add.at(v,idx[m],ms[m]); A[k]=v
for x in np.unique(e['name'][job]): add(names[x],job&ok&(e['name']==x))
for k in ('MAIN_WAIT','GPU_WAIT','QUEUE_STAGE','WORKER_SLEEP','RECORD'):
    if k in K: add(k,ok&(e['kind']==K[k]))
hi=d>=np.percentile(d,97); mid=(d>np.percentile(d,20))&(d<np.percentile(d,80)); A['(all SPU jobs)']=sum(A[names[x]] for x in np.unique(e['name'][job])); print('long ones: %d, %.1f ms in the middle; ordinary %.1f'%(hi.sum(),np.median(d[hi]),np.median(d[mid])))
# the long frame itself and the one before it
for k,v in sorted(A.items(),key=lambda q:-abs(q[1][hi].mean()-q[1][mid].mean()))[:16]: p=np.r_[0,v[:-1]]; print('%-16s ordinary %6.2f   long %6.2f (%+.2f)   in the frame before a long one %6.2f'%(k[:16],v[mid].mean(),v[hi].mean(),v[hi].mean()-v[mid].mean(),p[hi].mean()))
i=np.flatnonzero(hi); gap=np.diff(g[i])/1e6; print('from one long one to the next, ms:',' '.join('%.0f'%x for x in gap[:40])); print('every 66 ms or a multiple (the 15 Hz tick): %.0f %%'%(100*np.mean(np.abs(((gap/66.67)+.5)%1-.5)<.12)))
