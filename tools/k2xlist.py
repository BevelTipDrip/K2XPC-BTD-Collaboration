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
