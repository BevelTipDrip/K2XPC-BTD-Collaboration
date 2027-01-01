"""blocks.py RUN|FILE.waits [FROM TO]: how long the main thread waits for a free block of command memory (naps of 30 us in sub_457B0 and its kin, joined), and which labels end those waits.  From kb/. Made 2027-01-01."""
import sys,json,collections,numpy as np; sys.path.insert(0,'tools'); import k2xjobs as J
K=J.KIND; n=sys.argv[1]; path=n if n.endswith('.waits') else '../captures/deck/%s.waits'%n; names,E=J.load(path); t0=int(E['t0'].min()); a=(E['t0'].astype('i8')-t0)/1e6; b=(E['t1'].astype('i8')-t0)/1e6; k=E['kind']
F=float(sys.argv[2])*1e3 if len(sys.argv)>2 else 0; G=float(sys.argv[3])*1e3 if len(sys.argv)>3 else 1e12; ok=(a>F)&(a<G)
m=ok&(k==K['MAIN_WAIT'])&(E['b']==141)&~np.isin(E['a'],(0x47A68,0x48B18,0x622C0)); o=np.argsort(a[m]); p,q,r=a[m][o],b[m][o],E['a'][m][o]
cut=np.r_[True,p[1:]-q[:-1]>.06]; s=p[cut]; e=q[np.r_[np.flatnonzero(cut)[1:]-1,len(q)-1]]; d=e-s; fl=(ok&(k==K['FLIP'])).sum()
print('%s: %d frames; %d waits (naps joined), %.2f a frame, %.2f ms a frame; each, ms: median %.2f p90 %.2f p99 %.2f longest %.2f; over 1 ms %d, over 4 ms %d'%(n.split('/')[-1],fl,len(d),len(d)/fl,d.sum()/fl,*np.percentile(d,(50,90,99,100)),(d>1).sum(),(d>4).sum()))
h=ok&(k==K['LABEL_HELD']); ha,hb,hx=a[h],b[h],E['a'][h]; o=np.argsort(hb); ha,hb,hx=ha[o],hb[o],hx[o]
big=d>.15; C=collections.Counter(); H=[]
for x,y in zip(s[big],e[big]):
    i=np.searchsorted(hb,y,'right')-1; got=set()
    while i>=0 and hb[i]>y-.09: got.add((int(hx[i]))); i-=1
    C.update(got)
print('labels stored in the last 0.09 ms of a wait (of %d waits):'%big.sum(),[(hex(x),v) for x,v in C.most_common(8)])
for x,_ in C.most_common(5):
    z=hx==x; print('   %08X: stored %5.1f times a frame, held back median %.2f p95 %.2f ms'%(x,z.sum()/fl,*np.percentile((hb-ha)[z],(50,95))))
