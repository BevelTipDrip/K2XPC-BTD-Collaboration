# align.py: the settings and screen lines of the user's log, each at its frame (the "flip N" lines around it), and how even the frames were between them
import re,numpy as np
D='../captures/deck/user/'
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)])
raw=open(D+'2-flat60.pace','rb').read(); r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW)
for k in np.unique(r['kind']): q=r[r['kind']==k]; print('kind',k,len(q),'frames',q['frame'][0],'to',q['frame'][-1],[int(x) for x in q['v'][len(q)//2]])
k1=r[r['kind']==1]; o=np.argsort(k1['frame'],kind='stable'); k1=k1[o]; fr=k1['frame'].astype(int); p=k1['v'].astype(np.int64)
F=p[:,0]/1e6; C=p[:,3]/1e6
flip=0; ev=[]
for i,l in enumerate(open(D+'2-flat60.log','rb'),1):
    l=l.decode('utf-8','replace'); m=re.search(r'flip (\d+)',l)
    if m: flip=int(m.group(1))
    if 'display: ' in l and ('follow' in l or 'timer' in l) or re.search(r'port settings: (fps|msaa|shadows|resolution) set to',l) or 'graphics clock' in l: ev.append((flip,i,re.sub(r'^\[\d+\] ','',l.strip())[:95]))
ev.append((int(fr[-1]),0,'end'))
state={}; 
for (a,i,t),(b,_,_) in zip(ev,ev[1:]):
    m=(fr>a+60)&(fr<=b)
    if m.sum()<240: print('%6d %5d  %-95s'%(a,i,t)); continue
    g=np.diff(F[m]); c=np.diff(C[m]); g=g[(g>0)&(g<200)]; c=c[(c>0)&(c<200)]; med=np.median(c)
    # an unsteady second: of its 60 frames, more than 6 are handed over more than 2 ms off
    n=len(c)//60; u=np.mean([(np.abs(c[j*60:j*60+60]-med)>2).sum()>6 for j in range(n)])*100 if n else 0
    print('%6d %5d  %-95s | %5d frames, game %.3f ms, handed over %.3f, off by >2 ms %4.1f %%, unsteady seconds %3.0f %%'%(a,i,t,m.sum(),g.mean(),c.mean(),(np.abs(c-med)>2).mean()*100,u))
