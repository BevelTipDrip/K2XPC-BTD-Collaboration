# start.py FILE.waits ...: how long after it was sent the first batch of each frame begins on the card
import sys,struct,numpy as np
sys.path.insert(0,'tools'); import k2xwaits as W; K=W.K
D=np.dtype([('t0','<u8'),('t1','<u8'),('bytes','<u8'),('kind','<u4'),('a','<u4'),('b','<u4'),('name','<u4'),('thread','<u4'),('frame','<u4')])
for p in sys.argv[1:]:
    d=open(p,'rb').read(); size,nn=struct.unpack_from('<II',d,8); cnt,=struct.unpack_from('<Q',d,16); at=24
    for _ in range(nn): k,=struct.unpack_from('<I',d,at); at+=4+k
    e=np.frombuffer(d,D,min(cnt,(len(d)-at)//size),at); s=e[e['kind']==K['SUBMIT']]; g=e[e['kind']==K['GPU_DRAWS']]; c=e[e['kind']==K['GPU_COPIES']]
    st={int(a):int(x) for a,x in zip(g['a'],g['t0'])}; st.update({int(a):int(x) for a,x in zip(c['a'],c['t0'])}); en={int(a):int(x) for a,x in zip(g['a'],g['t1'])}
    o=np.argsort(s['t0']); T=[int(x) for x in s['t0'][o]]; A=[int(a) for a in s['a'][o]]; r=[]; last=0
    for t,a in zip(T,A):
        if a not in st: continue
        if last and t>last+1500000: r.append(((st[a]-t)/1e6,t,(t-last)/1e6))        # the card has had nothing of ours for 1.5 ms or more
        last=max(last,en.get(a,0),t)
    x=np.array([q[0] for q in r]); x=x[(x>-1)&(x<40)]; print('%s: %d starts of the card after a rest | middle %.2f ms, 99 of 100 below %.2f, 999 of 1000 below %.2f, longest %.2f | over 1 ms: %d, over 2 ms: %d'%(p.split('/')[-1][:34],len(x),np.median(x),np.percentile(x,99),np.percentile(x,99.9),x.max(),(x>1).sum(),(x>2).sum()))
