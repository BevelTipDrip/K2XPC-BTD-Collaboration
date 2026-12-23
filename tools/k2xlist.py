"""The main thread's silent waits for a job list, in a KZ_WAITS file made with KZ_WAITS_JOBS=1.

    py -3.14 kb/tools/k2xlist.py <file.waits> <from flip> <to flip>

The game waits for a job list by reading its counters again and again (1.29: 622C0 -> 3CB818 -> 3CA678), so no call is
recorded: it shows as a gap between two things the main thread is recorded doing. A gap counts as a wait for a list when
that list runs empty in the last 25 us before the gap ends; the same test at a random moment inside the gap is the chance
level. Then for jm_havok (workload 5: the ray casts): the wait in the longest 5 % of frames beside the middle ones, how
it comes back, and what the ray casts in it did. Written 2026-12-23 (gpu-half-busy-uneven-frames). Needs numpy.
"""
import sys,collections,numpy as np; sys.path.insert(0,__import__('os').path.dirname(__import__('os').path.abspath(__file__))); sys.dont_write_bytecode=True
import k2xjobs as K; k=K.KIND
F,lo,hi=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]); names,e=K.load(F); e=e[np.argsort(e['t0'],kind='stable')]; fl=e[e['kind']==1]
e=e[(e['t0']>=fl['t0'][np.searchsorted(fl['a'],lo)])&(e['t0']<=fl['t0'][np.searchsorted(fl['a'],hi)])]; fl=e[e['kind']==1]; ft=fl['t0'].astype('i8'); fa=fl['a'].astype(int); fd=np.diff(ft)/1e6
J=e[e['kind']==k['JOB']]; nm=np.array([names[i] for i in J['name']]); w=J['a']>>16; a0=J['t0'].astype('i8'); a1=J['t1'].astype('i8'); m=e[e['kind']==k['MAIN_WAIT']]; main=int(np.bincount(m['thread'].astype('i8')).argmax())
r=e[(e['kind']==k['READY'])&(e['thread']==main)]['t0'].astype('i8'); own=np.sort(np.concatenate([r,m['t0'].astype('i8'),m['t1'].astype('i8')])); m0=m['t0'].astype('i8'); m1=m['t1'].astype('i8')
print('#####',F,'| programs in jm_havok (workload 5):',collections.Counter(nm[w==5].tolist()).most_common(6))
i=np.where(np.diff(own)>300000)[0]; X,Y=own[i],own[i+1]; j=np.searchsorted(m0,X,side='right')-1; ok=~((j>=0)&(m1[np.maximum(j,0)]>=Y)); f=np.clip(np.searchsorted(ft,Y),0,len(fa)-1); ok&=((fa[f]&1023)>3)&((fa[f]&1023)<250); X,Y=X[ok],Y[ok]
rng=np.random.default_rng(1); Z=(X+(Y-X)*rng.uniform(.1,.9,len(X))).astype('i8')
def quiet(l,t,win=25000):   # list l has just run empty at t: a job of it ended in the last 25 us and none of it runs now
    q=w==l; s=np.sort(a0[q]); d=np.sort(a1[q]); run=np.searchsorted(s,t)-np.searchsorted(d,t); return (run==0)&((np.searchsorted(d,t)-np.searchsorted(d,t-win))>0)
for lo_,hi_ in((.3,1),(1,2),(2,99)):
    q=((Y-X)/1e6>=lo_)&((Y-X)/1e6<hi_); print('  silent waits of %.1f-%.0f ms: %4d; ends as a list runs empty (at a random moment inside): '%(lo_,hi_,q.sum())+', '.join('%s %.0f %% (%.0f %%)'%(n,100*quiet(l,Y[q]).mean(),100*quiet(l,Z[q]).mean()) for l,n in((2,'anim'),(3,'gfx'),(4,'particles'),(5,'havok'))))
hv=quiet(5,Y); A,B=X[hv],Y[hv]; fi=np.where(((fa[:-1]&1023)>3)&((fa[:-1]&1023)<249))[0]
def per(A,B): 
    o=np.zeros(len(fi)); 
    for z,n in enumerate(fi):
        p,q=np.searchsorted(B,ft[n]),np.searchsorted(A,ft[n+1]); o[z]=np.clip(np.minimum(B[p:q],ft[n+1])-np.maximum(A[p:q],ft[n]),0,None).sum()/1e6
    return o
v=per(A,B); d=fd[fi]; o=np.argsort(d); n=len(o); sl,md=o[-n//20:],o[int(n*.4):int(n*.6)]
print('  main waits for jm_havok: %.2f ms in the longest 5 %% of frames (%.2f ms), %.2f in the middle (%.2f ms); grows %+.2f a ms; frames with over 1 ms of it: %.0f %% of long, %.0f %% of middle'%(v[sl].mean(),d[sl].mean(),v[md].mean(),d[md].mean(),np.cov(v,d)[0,1]/d.var(),100*(v[sl]>1).mean(),100*(v[md]>1).mean()))
R=nm=='wws04'; x=(a1-a0)[R]/1e6; cy=J['bytes'][R]/4.95e6; b=x>1
print('  ray casts: %d jobs; %.1f %% take over 1 ms and hold %.0f %% of their time; on processor in those %.0f %%; length p50 %.2f p90 %.2f p99 %.2f max %.2f'%(R.sum(),100*b.mean(),100*x[b].sum()/x.sum(),100*(cy[b]/x[b]).mean(),*np.percentile(x,(50,90,99)),x.max()))
hv=quiet(5,Y)&(Y-X>1000000); A,B=X[hv],Y[hv]; g=np.diff(A)/1e6; g=g[g<200]
print('  waits over 1 ms for jm_havok: %d; from one to the next: p10 %.1f p25 %.1f p50 %.1f p75 %.1f p90 %.1f ms; within 3 ms of a multiple of 33.3: %.0f %% (chance 18 %%)'%(len(A),*np.percentile(g,(10,25,50,75,90)),100*(np.abs((g+16.67)%33.33-16.67)<3).mean()))
h,b=np.histogram(g,bins=np.arange(0,105,5)); print('  gaps between them, per 5 ms: '+' '.join('%d'%v for v in h))
q=w==5; s=a0[q]; o=np.argsort(s); hs=s[o]; he=a1[q][o]; hc=(J['bytes'][q]/4.95)[o]; R5=e[(e['kind']==k['READY'])&(e['a']==5)]; rt=R5['t0'].astype('i8'); print('  who raises jm_havok:',collections.Counter(names[i] for i in R5['name'].tolist()).most_common(3))
N=[];L=[];Q=[];W=[];lone=[];work=[];bef=[];alloc=collections.Counter(); T0=0
oo=np.argsort(a0); g0=a0[oo]; g1=a1[oo]; gn=nm[oo]; gw=w[oo]
for x,y in zip(A,B):
    i,j=np.searchsorted(hs,x-8000000),np.searchsorted(hs,y); z=np.where(he[i:j]>x)[0]+i
    if not len(z): continue
    N.append(len(z)); L.append((he[z]-hs[z]).max()/1e6); W.append((y-x)/1e6); work.append(np.clip(he[z]-np.maximum(hs[z],x),0,None).sum()/1e6); bef.append((hs[z]<x).mean())
    ev=sorted([(max(t,x),1) for t in hs[z]]+[(t,-1) for t in he[z]]); n=0;p=x;l=0;zero=0
    for t,d in ev:
        if n==1: l+=t-p
        if n==0: zero+=t-p
        p=t;n+=d
    lone.append(l/1e6); Q.append(zero/1e6)
    i,j=np.searchsorted(g0,x-8000000),np.searchsorted(g0,y); u=np.where((g1[i:j]>x)&(gw[i:j]!=5))[0]+i
    for v in u: alloc[gn[v]]+=min(g1[v],y)-max(g0[v],x)
    T0+=y-x
P=lambda v:'p50 %.2f p90 %.2f'%tuple(np.percentile(v,(50,90)))
print('  the wait %s ms | ray casts in it %s | their work in it %s worker-ms | longest one %s ms | only one ray cast running %s ms | none running %s ms'%tuple(map(P,(W,N,work,L,lone,Q))))
print('  other programs on the 12 workers meanwhile:',', '.join('%s %.2f'%(p,v/T0) for p,v in alloc.most_common(9)))
# rays of each job (from 2026-12-23 on): many cheap ones or few dear ones in the long jobs?
Q=e[e['kind']==33]
if len(Q):
    c=Q['a'].astype(float)+4.0*Q['b']; d=(Q['t1']-Q['t0']).astype(float)/1e6; big=d>1; u=d*1000/c
    print('  rays: %d jobs with %.0f rays each (p50; p90 %.0f, p99 %.0f); time against number of rays: corr %+.2f; us a ray p50 %.1f p90 %.1f p99 %.1f'%(len(Q),*np.percentile(c,(50,90,99)),np.corrcoef(c,d)[0,1],*np.percentile(u,(50,90,99))))
    if big.any(): print('     jobs over 1 ms: %.0f rays (p50), %.1f us a ray; the others: %.0f rays, %.1f us a ray'%(np.median(c[big]),np.median(u[big]),np.median(c[~big]),np.median(u[~big])))
pc=e[e['kind']==k['RAY_PIECE']]
if len(pc): # KZ_RAY_SPLIT
    d=(pc['t1']-pc['t0'])/1e3; by=pc['b']&255; own=pc['b']>>8; h=by!=own
    print('  pieces: %d, %.0f rays each (p50), us p50 %.0f p90 %.0f p99 %.0f; %.0f %% of their rays cast by another worker than the job\'s, %.0f %% by workers 0 to 5'%(len(pc),np.median(pc['a']),*np.percentile(d,(50,90,99)),100*pc['a'][h].sum()/pc['a'].sum(),100*pc['a'][by<6].sum()/pc['a'].sum()))
