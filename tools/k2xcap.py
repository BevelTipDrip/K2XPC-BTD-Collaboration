"""At the frame limit: how even are frames in front of the limiter and behind it, and what would a thread of its own for presenting change?

    py -3.14 kb/tools/k2xcap.py <name of a recording in captures/waits, without .waits> ...

Takes the longest stretch at the cap (200 to 260 frames a second). "Work of a frame" is the time from the return of one present call to the next call: today that thread sleeps in the limiter (RTSS) inside the call. The model
puts the same work through a presenting thread that has 0, 1 or 2 finished frames in reserve; with 0 it has to come to what was measured. It does not know what the game would do with frames that start at other times.
Written 2026-12-27 (even-pace). Needs numpy.
"""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
import k2xjobs as J  # noqa: E402

SLOT=1000/237
def lows(d): return '1%% %4.0f  0.1%% %4.0f  over 5.5 ms %4d'%(1000/np.percentile(d,99),1000/np.percentile(d,99.9),(d>5.5).sum())
def sim(c,D):                      # frame i is begun when the one before is ready and no more than D finished ones wait; shown at its slot, or when ready
    n=len(c); ready=np.zeros(n); out=np.zeros(n)
    for i in range(n):
        s=ready[i-1] if i else 0.0
        if i-1-D>=0: s=max(s,out[i-1-D])
        ready[i]=s+c[i]; out[i]=max(ready[i],(out[i-1]+SLOT) if i else 0.0)
    return np.diff(ready),np.diff(out),out-ready
for n in sys.argv[1:]:
    names,e=J.load(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'captures', 'waits', n + '.waits')); P=e[e['kind']==J.KIND['PRESENT']]; P=P[np.argsort(P['t0'],kind='stable')]; a,b=P['t0'].astype(np.int64)/1e6,P['t1'].astype(np.int64)/1e6
    sec=((a-a[0])/1e3).astype(int); best=(0,0); cur=None                  # the longest run of seconds at the cap
    cnt=np.bincount(sec); good=(cnt>200)&(cnt<260); i=0
    while i<len(good):
        j=i
        while j<len(good) and good[j]: j+=1
        if j-i>best[1]-best[0]: best=(i,j)
        i=j+1
    m=np.flatnonzero((sec>=best[0])&(sec<best[1])); m=m[m>0]; c=a[m]-b[m-1]; real_in,real_out=np.diff(a[m]),np.diff(b[m])
    print('== %s: %d s at the cap, %d frames; work of a frame p50 %.2f p99 %.2f p99.9 %.2f max %.1f ms'%(n,best[1]-best[0],len(m),*np.percentile(c,[50,99,99.9]),c.max()))
    print('   measured:            in front of the limiter %s | behind it %s'%(lows(real_in),lows(real_out)))
    for D in (0,1,2):
        r,o,w=sim(c,D); print('   model, %d in reserve:  in front of the limiter %s | behind it %s | a finished frame waits %.1f ms'%(D,lows(r) if D==0 else '(asleep: same as behind)        ',lows(o),np.median(w)))
