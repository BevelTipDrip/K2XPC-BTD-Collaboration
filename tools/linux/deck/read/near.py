"""Do the refreshes without a new picture come at certain moments?  Against: our reading of the chip's clock and power (rows 6), the 15 Hz tick, the game's phase, each other.  py -3.14 near.py RUN [RUN ..]"""
import json,sys,numpy as np
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)]); T=1000/60.003; D=[]; P=[]; Q=[]; G=[]; W=[]; tot=0; sec=0
for n in sys.argv[1:]:
    try: j=json.load(open('../captures/deck/%s.json'%n)); raw=open('../captures/deck/%s.pace'%n,'rb').read()
    except OSError: continue
    r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW); k1=r[r['kind']==1]; k1=k1[np.argsort(k1['frame'],kind='stable')]; k4=r[r['kind']==4]; sh=dict(zip(k4['frame'].tolist(),(k4['v'][:,0]/1e6).tolist())); p=k1['v'].astype(np.int64); X=np.array([sh.get(int(x),np.nan) for x in k1['frame']]); q=r['v'][r['kind']==6].astype(np.int64); qt=q[:,0]/1e6; F=p[:,0]/1e6
    for s in j['stretches']:
        if s['view'] not in ('still','swing'): continue
        a,b=s['from']/1e6,s['to']/1e6; m=(p[:,3]/1e6>a)&(p[:,3]/1e6<b); S=X[m]; up=S[1:][np.diff(S)>25]-T; sec+=(b-a)/1e3; tot+=len(up); per=np.median(np.diff(qt)) if len(qt)>9 else np.nan
        for t in up:
            k=np.searchsorted(qt,t)-1
            if k>=0 and k+1<len(qt): D.append((t-qt[k])/(qt[k+1]-qt[k])); W.append(t-qt[k])
            i=np.searchsorted(F,t)-1
            if i>0: P.append(t-F[i])
        Q+=list(np.diff(up)/1e3)
D=np.array(D); print('%d refreshes without a picture in %.0f s'%(tot,sec)); print('where between two readings of the chip they fall, tenths of the way (even: %.0f each):'%(len(D)/10),np.histogram(D,10,(0,1))[0]); print('ms after the last reading: within 5: %d, 5 to 20: %d (by chance %.1f and %.1f)'%((np.array(W)<5).sum(),((np.array(W)>=5)&(np.array(W)<20)).sum(),len(W)*5/200,len(W)*15/200)); print('ms after the game\'s last flip:',np.histogram(P,8,(0,T))[0]); print('seconds between two of them: middle %.1f, shortest %.2f'%(np.median(Q),min(Q)))
