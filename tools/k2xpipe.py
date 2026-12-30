# pipe.py RUN: one frame at a capped rate, every step with its middle time, counted from the beat that lets the frame go (0). From the log's marks, the pace file and the recording of every wait
import sys,struct,json,re,numpy as np,collections
sys.path.insert(0,'tools'); import k2xwaits as W; K=W.K; n=sys.argv[1]; B='../captures/'
L=open(B+'auto/%s.log'%n,encoding='utf-8',errors='replace').read(); J=json.load(open(B+'auto/%s.json'%n)); z=J['stretches'][int(sys.argv[2]) if len(sys.argv)>2 else 0]; a,b=z['from']+5e8,z['to']
sf=np.array([int(x)*100 for x in re.findall(r'\] lat setflip (\d+)',L)],np.int64); cam=np.array([int(x)*100 for x in re.findall(r'\] lat cam (\d+)',L)],np.int64); qf=np.array([int(x)*100 for x in re.findall(r'\] lat flip (\d+)',L)],np.int64)
# beats: "flip X ms before the blank" stands behind the setflip it belongs to
beats=[]; last=None
for m in re.finditer(r'lat setflip (\d+)|jit: flip ([\d.]+) ms before the blank|jit: late',L):
    if m[1]: last=int(m[1])*100
    elif m[2] and last: beats.append(last+int(float(m[2])*1e6)); 
beats=np.array(beats,np.int64); beats=beats[(beats>a)&(beats<b)]; P=np.median(np.diff(beats))
d=open(B+'waits/auto-%s.waits'%n,'rb').read(); size,nn=struct.unpack_from('<II',d,8); cnt,=struct.unpack_from('<Q',d,16); at=24; names=[]
for _ in range(nn): k,=struct.unpack_from('<I',d,at); names.append(d[at+4:at+4+k].decode('utf-8','replace')); at+=4+k
D=np.dtype([('t0','<u8'),('t1','<u8'),('bytes','<u8'),('kind','<u4'),('a','<u4'),('b','<u4'),('name','<u4'),('thread','<u4'),('frame','<u4')]); e=np.frombuffer(d,D,min(cnt,(len(d)-at)//size),at); e=e[(e['t0']>a)&(e['t1']<b)]
R=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',(5,))]); raw=open(B+'auto/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//48*48],R); call=np.sort(r[r['kind']==1]['v'][:,3].astype(np.int64)); st=np.sort(r[r['kind']==3]['v'][:,0].astype(np.int64))
def rel(t,lo,hi,first=True): # for each beat: the first (last) event in the window (ms)
    t=np.sort(np.asarray(t,np.int64)); o=[]
    for x in beats[3:-3]:
        i,j=np.searchsorted(t,[x+int(lo*1e6),x+int(hi*1e6)]); 
        if j>i: o.append((t[i if first else j-1]-x)/1e6)
    return o
def say(w,o): print('%-58s %s'%(w,'middle %6.2f   10 %% %6.2f   90 %% %6.2f   (%d)'%(np.median(o),*np.percentile(o,[10,90]),len(o)) if len(o)>20 else '-'))
T=P/1e6; print(n,z['view'],'step %.2f ms, %d beats'%(T,len(beats)))
say('main: the frame begins (tick.cpp)',rel(st,-T-1.5,-1.3)); say('main: reads the input (camera)',rel(cam,-T*.5,0,False)); say('main: asks for the flip',rel(sf,-T*.5,0,False))
tk=e[e['kind']==K['TICK']]; print('logic ticks: %.1f a second, middle length %.2f ms'%(len(tk)/((b-a)/1e9),np.median((tk['t1']-tk['t0']).astype(float))/1e6 if len(tk) else 0)); say('main: a logic tick begins, where there is one',rel(tk['t0'],-T-1.5,-1))
g=lambda k: e[e['kind']==K[k]]
sub=np.sort(g('SUBMIT')['t0']); gd=g('GPU_DRAWS'); gc=g('GPU_COPIES'); ql=g('QUEUE_LABEL'); ql=ql[ql['a']==0xE0010490]
say('queue: gets past the leave',rel(ql['t1'],-.3,3)); say('queue: reaches the frame\'s end (flip)',rel(qf,.2,T)); say('first batch sent to the card',rel(sub,.0,T)); say('last batch sent before the hand-over',rel(sub,.0,T*.75,False)); say('card: begins',rel(gc['t0'],.0,T)); say('card: done with the last batch before the hand-over',rel(gd['t1'],0.5,T*.62,False)); say('presenting thread: hands it over',rel(call,.8,T+.8))
v=np.load(B+'auto/%s.refresh.npy'%n).astype(np.float64).ravel(); v=np.sort(v*(1 if abs(v[-1]-call[-1])<1e13 and v[-1]>1e14 else 100)).astype(np.int64); say('monitor: first refresh after the hand-over',[ (v[np.searchsorted(v,c)]-x)/1e6 for x in beats[3:-3] for c in call[np.searchsorted(call,x+int(.8e6)):][:1] if np.searchsorted(v,c)<len(v)])
jb=g('JOB'); print('--- SPU programs: beginning of the first and end of the last run in the frame before the beat (from -%.1f to 0) and after it'%T)
by=collections.defaultdict(list)
for x in jb: by[names[x['name']]].append((int(x['t0']),int(x['t1'])))
for nm,l in sorted(by.items(),key=lambda q:-sum(y-x for x,y in q[1]))[:16]:
    t0=np.array([x for x,_ in l],np.int64); ph=((t0-beats[np.clip(np.searchsorted(beats,t0)-1,0,len(beats)-1)])/1e6); print('   %-8s %6.2f worker-ms a frame | begins, ms after a beat: 10 %% %5.1f middle %5.1f 90 %% %5.1f'%(nm,sum(y-x for x,y in l)/1e6/max(1,len(np.unique(np.searchsorted(beats,t0)))),*np.percentile(ph,[10,50,90])))
mw=g('MAIN_WAIT'); by=collections.defaultdict(list)
for x in mw: by[int(x['a'])].append(((int(x['t0'])),int(x['t1'])))
print('--- main thread waits, over 0.05 ms a frame')
for ra,l in sorted(by.items(),key=lambda q:-sum(y-x for x,y in q[1]))[:8]:
    t0=np.array([x for x,_ in l],np.int64); ph=((t0-beats[np.clip(np.searchsorted(beats,t0)-1,0,len(beats)-1)])/1e6); s=sum(y-x for x,y in l)/1e6/len(beats)
    if s>.05: print('   %X: %.2f ms a frame, begins %.1f ms after a beat (middle)'%(ra,s,np.median(ph)))
