# deckplay.py: a play on the Deck from its recording: refreshes without a new picture, by the settings in force; changes of a setting and what follows for 2 s left out
import re,sys,numpy as np
B='../captures/deck/user/11-beat'
R=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',(5,))]); raw=open(B+'.pace','rb').read(); r=np.frombuffer(raw[:len(raw)//48*48],R); print({int(k):int((r['kind']==k).sum()) for k in np.unique(r['kind'])})
ca=np.sort(r[r['kind']==1]['v'][:,3].astype(np.int64)); sh=np.sort(r[r['kind']==4]['v'][:,0].astype(np.int64)); L=open(B+'.log',encoding='utf-8',errors='replace').read().splitlines()
ev=[]; st={'fps':'-1','frames_ahead':'2','input_wait':'0'}
for l in L:
    if m:=re.match(r'\s*(\d+) \[\d+\] port settings: (\w+) set to (-?\d+)',l): ev.append((int(m[1]),m[2],m[3]))
# the log's clock against the calls': "last 300 frames .. flip N" is written at a flip; the kind-7 rows hold the settings' own time where there are any
k7=r[r['kind']==7]; print('kind 7:',k7[:2]['v'].tolist() if len(k7) else '-'); k5=r[r['kind']==5]; print('kind 5:',k5[:3]['v'].tolist() if len(k5) else '-',len(k5)); k6=r[r['kind']==6]; print('kind 6:',k6[:2]['v'].tolist() if len(k6) else '-',len(k6)); print('first, last call',ca[0],ca[-1],'log',L[0][:20],L[-1][:20]); print(len(ev),ev[-6:])
k8=r[r['kind']==8]['v'].astype(np.int64); logt=np.array([e[0] for e in ev]); print('kind 8:',k8[:2].tolist())
# the two clocks: the presenting thread writes a line at each 6,000th picture
m6=[int(m[1]) for l in L if (m:=re.match(r'\s*(\d+) .*a thread presents: ',l))]; o=[int(ca[6000*(k+1)-1])-t*1000000 for k,t in enumerate(m6)]; off=int(np.median(o)); print('clocks:',[(x-off)//1000000 for x in o],'ms apart')
T=1e3/60.003; edges=[]; cur=dict(st); names=('fps','frames_ahead','input_wait')
for t,k,v in ev:
    if k in cur and cur[k]!=v: edges.append((t,dict(cur))); cur[k]=v
edges.append((587000,dict(cur))); a=33500; res={}; allch=logt
pw=r[r['kind']==6]['v'].astype(np.int64)
print('screen: refreshes that kept the picture before (gap over 1.5 refreshes), left out: 2 s after any change, loads and stops over 200 ms')
rows=[]
for t,s in edges:
    rows.append((a,t,s)); a=t
def count(a,b):
    A,Bb=off+a*10**6,off+b*10**6; out=[]
    for x in (ca,sh):
        q=x[(x>A)&(x<Bb)]; g=np.diff(q)/1e6; tt=(q[1:]-off)/1e6; ch=np.array([np.any((allch>y-2000)&(allch<=y)) for y in tt],dtype=bool); ok=~ch&(g<200); out.append((ok.sum(),g[ok],tt[ok]))
    return out
tot={}
for a,b,s in rows:
    if b-a<4000: continue
    (n1,g1,_),(n2,g2,t2)=count(a,b)
    if n2<200: continue
    M=np.median(g2); rep=(g2>1.5*M).sum(); p=pw[(pw[:,0]>off+a*10**6)&(pw[:,0]<off+b*10**6)]
    print('%5.0f-%5.0f s  fps %-3s ahead %-2s wait %-3s %6d shown (%.2f ms), missed %3d = %4.1f a minute | handed: off>1 %4.1f %%, >2 %4.1f %%, longest %5.1f | GPU busy %3.0f %% at %4.0f MHz, %4.1f W'%(a/1e3,b/1e3,s['fps'],s['frames_ahead'],s['input_wait'],n2,M,rep,rep/(g2.sum()/6e4),100*(abs(g1-np.median(g1))>1).mean(),100*(abs(g1-np.median(g1))>2).mean(),g1.max(),p[:,2].mean() if len(p) else 0,p[:,1].mean() if len(p) else 0,p[:,3].mean()/1000 if len(p) else 0))
(n1,g1,_),(n2,g2,t2)=count(322000,587000); print('AUTO at the end: missed at log seconds',' '.join('%.0f:%.0f'%(x/1e3,g) for x,g in zip(t2[g2>25],g2[g2>25])))
A=[count(x,x+30000)[1] for x in range(325000,556000,30000)]; print('by half minutes, missed:',[int((g>25).sum()) for _,g,_ in A])
print('--- without loading a level or a checkpoint and the 10 s after it')
for a,b,w in ((165,208,'wait OFF, 2 ahead'),(209.7,255,'wait OFF, 0 ahead'),(266.5,311,'wait 10, 2 ahead'),(322,550,'all at AUTO'),(552,587,'all at AUTO, after the checkpoint was loaded again')):
    (n1,g1,_),(n2,g2,t2)=count(int(a*1000),int(b*1000)); M=np.median(g2); m=(g2>1.5*M).sum(); z=pw[(pw[:,0]>off+a*10**9)&(pw[:,0]<off+b*10**9)]
    print('%-46s %4.0f s: missed %3d, %5.1f a minute | shown 1 %% low %.1f, 0.1 %% %.1f | handed over 1 %% low %.1f, 0.1 %% %.1f, off by over 1 ms %.1f %% | graphics chip %.0f %% at %.0f MHz, %.1f W'%(w,g2.sum()/1e3,m,m/(g2.sum()/6e4),1000/np.percentile(g2,99),1000/np.percentile(g2,99.9),1000/np.percentile(g1,99),1000/np.percentile(g1,99.9),100*(abs(g1-np.median(g1))>1).mean(),z[:,2].mean(),z[:,1].mean(),z[:,3].mean()/1000))
