"""tickframes.py RUN [MS]: the main thread's long frames (from 50580 to 50580): what it waited for in them, against the ordinary ones, and whether a tick of the game's logic is in them. Needs KZ_WAITS (jobs not needed).  From kb/. Made 2027-01-01."""
import sys,json,collections,numpy as np; sys.path.insert(0,'tools'); import k2xjobs as J
K=J.KIND; n=sys.argv[1]; L=float(sys.argv[2]) if len(sys.argv)>2 else 20; names,E=J.load('../captures/deck/%s.waits'%n); j=json.load(open('../captures/deck/%s.json'%n)); s=j['stretches'][0]; z=s['from']; a=(E['t0'].astype('i8')-z)/1e6; b=(E['t1'].astype('i8')-z)/1e6; k=E['kind']; end=(s['to']-z)/1e6; ok=(a>500)&(a<end)
w=np.flatnonzero(ok&(k==K['MAIN_WAIT'])); w=w[np.argsort(a[w])]; x,y,at,c=a[w],b[w],E['a'][w],E['b'][w]; q=x[at==0x50580]; q=q[np.r_[True,np.diff(q)>3]]; T=np.flatnonzero(ok&(k==K['TICK'])); ta,tb=np.sort(a[T]),np.sort(b[T]); R=[]
for u,v in zip(q[:-1],q[1:]):
    i=slice(*np.searchsorted(x,(u,v))); d=collections.Counter()
    for p,e in zip(at[i].tolist(),(y[i]-x[i]).tolist()): d[p]+=e
    l=np.flatnonzero((ta>=u)&(ta<v)); R.append((u,v-u,sum(d.values()),d,sum(tb[l]-ta[l]),len(l)))
F=np.array([r[1] for r in R]); big=[r for r in R if r[1]>L]; mid=[r for r in R if r[1]<14]; print('%s: %d frames, %d over %g ms; ticks: %d, length middle %.1f, 95 %% %.1f, longest %.1f ms'%(n,len(R),len(big),L,len(T),np.median(tb-ta),np.percentile(tb-ta,95),(tb-ta).max()))
for t,G in (('over %g ms'%L,big),('ordinary',mid)):
    if not G: continue
    p=collections.Counter(); [p.update(r[3]) for r in G]; print('  %-11s frame %.1f ms, waits %.1f, its own work and the rest %.1f; with a tick in it %.0f %%, that tick %.1f ms | waits: %s'%(t,np.mean([r[1] for r in G]),np.mean([r[2] for r in G]),np.mean([r[1]-r[2] for r in G]),100*np.mean([r[5]>0 for r in G]),np.mean([r[4] for r in G if r[5]] or [0]),' '.join('%X %.2f'%(h,v/len(G)) for h,v in p.most_common(7))))
for r in sorted(big,key=lambda r:-r[1])[:10]: print('   at %5.1f s: %4.1f ms, waits %4.1f, tick %4.1f | %s'%(r[0]/1e3,r[1],r[2],r[4],' '.join('%X %.1f'%(h,v) for h,v in r[3].most_common(4))))
