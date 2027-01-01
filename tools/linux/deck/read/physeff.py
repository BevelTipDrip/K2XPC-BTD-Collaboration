"""physeff.py RUN: the physics' steps: how long the main thread's wait, how long the step, and what the workers do in it: at work, or asleep and spinning (the union of both), by the line they wait on"""
import sys,json,collections,numpy as np; sys.path.insert(0,'tools'); import k2xjobs as J
K=J.KIND; n=sys.argv[1]; names,E=J.load('../captures/deck/%s.waits'%n); names=list(names); j=json.load(open('../captures/deck/%s.json'%n)); t0=j['stretches'][0]['from']; a=(E['t0'].astype('i8')-t0)/1e6; b=(E['t1'].astype('i8')-t0)/1e6; ok=(a>1000)&(a<46000)
idl=ok&np.isin(E['kind'],(K['SPU_SLEEP'],K['SPU_SPIN'])); ix={x:names.index(x) for x in ('elf00','elf01','elf04') if x in names}; out=[]; by=collections.Counter(); per={k:[0,0,0] for k in ix}
I=collections.defaultdict(list)
for i in np.flatnonzero(idl): I[int(E['thread'][i])].append((a[i],b[i],int(E['a'][i])))
for v in I.values(): v.sort()
import bisect
def idle(th,x,y):
    v=I.get(th,[]); k=bisect.bisect_left(v,(x-40,)); cur=x; s=0
    for p,q,w in v[k:]:
        if p>=y: break
        p2,q2=max(p,cur),min(q,y)
        if q2>p2: s+=q2-p2; cur=q2; by[w]+=q2-p2
    return s
runs=[]
for k,i in ix.items():
    for e in np.flatnonzero(ok&(E['kind']==K['JOB'])&(E['name']==i)):
        w=idle(int(E['thread'][e]),a[e],b[e]); d=b[e]-a[e]; per[k][0]+=d; per[k][1]+=w; per[k][2]+=1; runs.append((a[e],b[e],d-w,k))
print(n); [print('   %s: %5d runs, %6.0f ms, of it waiting %6.0f = %2.0f %%, at work %5.0f us a run'%(k,c,d,w,100*w/d,1e3*(d-w)/c)) for k,(d,w,c) in per.items()]
print('   waits by line:',', '.join('%08X %.0f ms'%(k,v) for k,v in by.most_common(5)))
m=ok&(E['kind']==K['MAIN_WAIT'])&(E['a']==0x4FBEB8)&(b-a>.3); R=sorted(runs); S=[r[0] for r in R]; q=[]
for i in np.flatnonzero(m):
    x,y=a[i],b[i]; L=[r for r in R[bisect.bisect_left(S,x-20):bisect.bisect_right(S,y)] if r[1]>x]; work=sum(r[2]*(min(r[1],y)-max(r[0],x))/max(r[1]-r[0],1e-9) for r in L); q.append((y-x,work))
q=np.array(q); print('   the main thread waits for physics %d times: median %.1f ms, p90 %.1f, longest %.1f | work of all workers in that time: median %.1f, p90 %.1f ms: with four at work %.0f %% of the wait'%(len(q),np.median(q[:,0]),np.percentile(q[:,0],90),q[:,0].max(),np.median(q[:,1]),np.percentile(q[:,1],90),100*(q[:,1].sum()/4)/q[:,0].sum()))
