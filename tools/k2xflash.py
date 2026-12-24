"""Do things flash? The draws of each frame against the frame before: something that is there in one frame and gone in the next makes them jump back and forth.

    py -3.14 kb/tools/k2xflash.py NAME ...      (runs of k2xauto.py; in kb)

The run in which the user saw all particles flash (plate-on2, card particles-late) changes by 33 draws from frame to frame (p50), others by 1. Written 2026-12-23. Needs numpy.
"""
import sys,csv,json,numpy as np
print('run          view   draws p50 | change from frame to frame: p50 p90 p99 | frames with a jump of over 5 % that goes back in the next')
for r in sys.argv[1:]:
    j=json.load(open('../captures/auto/%s.json'%r)); R=list(csv.DictReader(open('../captures/auto/%s.csv'%r))); t=np.array([int(x['t_ns']) for x in R]); d=np.array([int(x['draws']) for x in R],float)
    for s in j['stretches']:
        z=d[(t>=s['from'])&(t<=s['to'])]; 
        if len(z)<100: continue
        c=np.abs(np.diff(z)); a=np.diff(z); m=np.median(z); back=(np.abs(a[:-1])>.05*m)&(np.abs(a[1:])>.05*m)&(np.sign(a[:-1])!=np.sign(a[1:])); print('%-12s %-6s %6.0f     | %5.0f %5.0f %5.0f | %.3f %%'%(r,s['view'],m,*np.percentile(c,[50,90,99]),100*back.mean()))
