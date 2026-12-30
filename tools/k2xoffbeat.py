# offbeat.py RUN: every picture handed over more than 0.4 ms off its beat, in the views, and which step was late: the queue, the start on the card, the card's work, or the presenting thread itself; and what the monitor did then
import sys,struct,json,numpy as np
sys.path.insert(0,'tools'); import k2xwaits as W; K=W.K; n=sys.argv[1]; B='../captures/'
D=np.dtype([('t0','<u8'),('t1','<u8'),('bytes','<u8'),('kind','<u4'),('a','<u4'),('b','<u4'),('name','<u4'),('thread','<u4'),('frame','<u4')])
d=open(B+'waits/auto-%s.waits'%n,'rb').read(); size,nn=struct.unpack_from('<II',d,8); cnt,=struct.unpack_from('<Q',d,16); at=24
for _ in range(nn): k,=struct.unpack_from('<I',d,at); at+=4+k
e=np.frombuffer(d,D,min(cnt,(len(d)-at)//size),at); R=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',(5,))]); raw=open(B+'auto/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//48*48],R); c=np.sort(r[r['kind']==1]['v'][:,3].astype(np.int64)); J=json.load(open(B+'auto/%s.json'%n))
s=e[e['kind']==K['SUBMIT']]; s=s[np.argsort(s['t0'])]; g=e[e['kind']==K['GPU_DRAWS']]; cp=e[e['kind']==K['GPU_COPIES']]; S0=s['t0'].astype(np.int64); SA=s['a']; en={int(a):int(x) for a,x in zip(g['a'],g['t1'])}; st={int(a):int(x) for a,x in zip(g['a'],g['t0'])}; st.update({int(a):int(x) for a,x in zip(cp['a'],cp['t0'])})
print('recording from %.0f s before the first view'%((J['stretches'][0]['from']-S0[0])/1e9)); P=np.median(np.diff(c[-3000:]))
def steps(i): # of the picture handed over at c[i]: the batches sent since a millisecond after the hand-over before
    lo,hi=np.searchsorted(S0,c[i-1]+1000000),np.searchsorted(S0,c[i]+1000000); b=[int(a) for a in SA[lo:hi] if int(a) in en and int(a) in st]
    done=[a for a in b if en[a]<=c[i]+20000]
    if not done: return None
    first=lo; return (S0[lo]-c[i-1])/1e6,(st[b[0]]-S0[lo])/1e6,(en[done[-1]]-st[b[0]])/1e6,(c[i]-en[done[-1]])/1e6
usual=[]
for z in J['stretches']:
    I=[i for i in range(2,len(c)) if z['from']+5e8<c[i]<z['to']]; u=np.array([q for q in (steps(i) for i in I[::23]) if q]); m=np.median(u,0); print('%-9s usual: first batch sent %.2f ms after the last hand-over, starts on the card %.2f later, card done %.2f after that, handed over %.2f later'%((z['view'][:9],)+tuple(m)))
    for i in I:
        x=(c[i]-c[i-1]-P)/1e6
        if x>.4:
            q=steps(i); print('   at %5.1f s %+.2f ms: '%((c[i]-z['from'])/1e9,x)+('sent %+.2f, start on the card %+.2f, the card\'s work %+.2f, the presenting thread %+.2f'%tuple(np.array(q)-m) if q else '-'))
