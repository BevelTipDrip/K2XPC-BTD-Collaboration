"""When in the refresh are the late frames done? Right after a refresh each time: they waited for an image that the compositor gives back there. Anywhere: the card was slow."""
import json,sys,numpy as np
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)]); T=1000/60.003
def hist(x): h=np.histogram(x,bins=8,range=(0,T))[0]; return ' '.join('%3.0f'%(100*v/max(1,h.sum())) for v in h)
print('share of the frames done in each eighth of the refresh (2.1 ms each, from the refresh on), %')
for n in sys.argv[1:]:
    j=json.load(open('../captures/deck/%s.json'%n)); raw=open('../captures/deck/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW); k1=r[r['kind']==1]; k1=k1[np.argsort(k1['frame'],kind='stable')]; k4=r[r['kind']==4]; sh=dict(zip(k4['frame'].tolist(),(k4['v'][:,0]/1e6).tolist())); p=k1['v'].astype(np.int64); X=np.array([sh.get(int(x),np.nan) for x in k1['frame']]); q=r['v'][r['kind']==6].astype(np.int64)
    for s in j['stretches']:
        m=(p[:,3]>s['from'])&(p[:,3]<s['to']); F=p[m,0]/1e6; C=p[m,3]/1e6; S=X[m]; w=C-F; ok=np.isfinite(S)
        # the refresh nearest in time, from the shown times around: their earliest phase within two seconds is the refresh itself
        ph=np.full(len(C),np.nan)
        for a in range(0,len(C),120):
            b=min(len(C),a+120); z=S[a:b][ok[a:b]]
            if len(z)<30: continue
            c=np.exp(2j*np.pi*z/T); mid=(np.angle(c.mean())/(2*np.pi)*T); d=((z-mid+T/2)%T)-T/2; edge=mid+np.percentile(d,3); ph[a:b]=(C[a:b]-edge)%T
        med=np.array([np.median(w[max(0,i-6):i]) if i>5 else np.nan for i in range(len(w))]); first=(w>med+7)&(np.r_[False,(w[:-1]<med[1:]+4)]); f=first&np.isfinite(ph); g=~(w>med+4)&np.isfinite(ph)
        near=[u for t in C[f] for u in q[(q[:,0]/1e6>t-120)&(q[:,0]/1e6<t)][:,1]]
        print('%-8s %-6s usual: %s | the first late one (%2d): %s | later than usual %4.1f ms | chip %s MHz, usual %.0f'%(n,s['view'],hist(ph[g]),f.sum(),hist(ph[f]),np.median((w-med)[f]) if f.sum() else 0,'%.0f'%np.median(near) if near else '-',np.median(q[(q[:,0]>s['from'])&(q[:,0]<s['to'])][:,1]) if len(q) else 0))
