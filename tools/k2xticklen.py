"""How long every logic tick took in a session's recording, beside the longest of the four frames after it, and both over time.

    py -3.14 kb/tools/k2xticklen.py <captures/waits/....waits> <seconds a row>      (in kb; any KZ_WAITS file has the ticks)

"standing": what of a tick the main thread waited. Written 2026-12-31 (deck-battle). Needs numpy.
"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.dont_write_bytecode = True
import numpy as np, k2xjobs as K
n,e=K.load(sys.argv[1]); step=float(sys.argv[2]); k=K.KIND; I=lambda q:q.astype(np.int64); f=np.sort(I(e[e['kind']==k['FLIP']]['t0'])); d=np.diff(f)/1e6; T=e[e['kind']==K.W.K['TICK']]; T=T[np.argsort(T['t0'])]; a,b=I(T['t0']),I(T['t1']); L=(b-a)/1e6
# the main thread's own waits inside a tick
m=e[np.isin(e['kind'],[k[x] for x in ('MAIN_WAIT','REPORT_WAIT','PAGE_WAIT') if x in k])]; m=m[np.argsort(m['t0'])]; ma,mb=I(m['t0']),np.maximum.accumulate(I(m['t1']))
W=np.array([np.clip(np.minimum(mb[i:j],y)-np.maximum(ma[i:j],x),0,None).sum()/1e6 for x,y,i,j in zip(a,b,np.searchsorted(mb,a),np.searchsorted(ma,b))])
# the longest frame that ends within 14 ms after the tick began
i0=np.searchsorted(f[1:],a); far=np.array([d[i:i+4].max() if i+4<=len(d) else np.nan for i in i0]); ok=(L>0)&(L<100)&~np.isnan(far)
print('%d ticks; its length p50 %.2f p90 %.2f p99 %.2f max %.2f ms; of it standing p50 %.2f; length against the longest of the next four frames: r = %.2f'%(len(L),*np.percentile(L[ok],(50,90,99)),L[ok].max(),np.median(W[ok]),np.corrcoef(L[ok],far[ok])[0,1]))
for lo,hi in ((0,2),(2,2.5),(2.5,3),(3,3.5),(3.5,4),(4,5),(5,7),(7,99)):
    z=ok&(L>=lo)&(L<hi)
    if z.sum()>2: print('   ticks of %.1f to %.1f ms: %4d; the longest of the four frames after it p50 %.1f p90 %.1f ms'%(lo,hi,z.sum(),*np.percentile(far[z],(50,90))))
t=(a-f[0])/1e9
for x in np.arange(0,t[-1],step):
    z=ok&(t>=x)&(t<x+step); y=(f[1:]-f[0])/1e9; q=d[(y>=x)&(y<x+step)]
    if z.sum()>5: print('%4d s  tick p50 %.2f p90 %.2f max %5.2f, standing %.2f | frames over 6 ms: %d'%(x,*np.percentile(L[z],(50,90)),L[z].max(),np.median(W[z]),(q>6).sum()))
