"""Where a spike begins: for each frame that comes more than LIMIT ms after the one before, at any step, the times of all its steps.  py -3.14 origin.py VIEW RUN [RUN ...]
start: the game's clock is asked (rows 3); flip: the game's commands are complete; call: handed over (the card is done); screen: shown. held: the queue in front of the screen was full (the call waits for an image, so the game waits)."""
import json,sys,numpy as np
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)]); LIMIT=22
def load(n):
    raw=open('../captures/deck/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW); k1=r[r['kind']==1]; k1=k1[np.argsort(k1['frame'],kind='stable')]; k4=r[r['kind']==4]; sh=dict(zip(k4['frame'].tolist(),(k4['v'][:,0]/1e6).tolist()))
    p=k1['v'].astype(np.int64); g=np.sort(r['v'][r['kind']==3][:,0].astype(np.int64))/1e6; q=r['v'][r['kind']==6].astype(np.int64); return k1['frame'],p,np.array([sh.get(int(x),np.nan) for x in k1['frame']]),g,q
for n in sys.argv[2:]:
    j=json.load(open('../captures/deck/%s.json'%n)); fr,p,X,g,q=load(n)
    for s in j['stretches']:
        if s['view']!=sys.argv[1]: continue
        m=(p[:,3]>s['from'])&(p[:,3]<s['to']); F=p[m,0]/1e6; C=p[m,3]/1e6; S=X[m]; gg=g[(g>F[0]-60)&(g<F[-1])]; gg=gg[np.r_[True,np.diff(gg)>4]]
        # the start that belongs to a flip: the last one at least 3 ms before it
        i=np.searchsorted(gg,F-3)-1; G=np.where(i>=0,gg[np.maximum(i,0)],np.nan); dG,dF,dC,dS=(np.r_[np.nan,np.diff(x)] for x in (G,F,C,S)); hit=np.where((dF>LIMIT)|(dC>LIMIT)|(dG>LIMIT))[0]; groups=np.split(hit,np.where(np.diff(hit)>6)[0]+1) if len(hit) else []
        print('== %s %s: %.0f s, %d spikes'%(n,s['view'],(C[-1]-C[0])/1e3,len(groups)))
        for h in groups[:9]:
            a=max(1,h[0]-1); b=min(len(F),h[-1]+3); f=lambda v:' '.join('%5.1f'%x for x in v[a:b]); u=q[(q[:,0]/1e6>C[h[0]]-150)&(q[:,0]/1e6<C[h[0]]+50)]
            print('  %6.2f s | start %s | flip %s | start to flip %s | to call %s | call %s | screen %s | chip %s MHz'%((C[h[0]]-C[0])/1e3,f(dG),f(dF),f(F-G),f(C-F),f(dC),f(dS),u[:,1].tolist() if len(u) else '-'))
