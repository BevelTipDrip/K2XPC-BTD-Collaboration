"""clocks.py RUN.. (from the kb folder; made 2026-12-31): the Deck's clocks and power, what is shown, and the way of a picture to the screen"""
import sys,json,numpy as np
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)])
for n in sys.argv[1:]:
    j=json.load(open('../captures/deck/%s.json'%n)); raw=open('../captures/deck/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW); k6=r[r['kind']==6]['v'].astype(float); k1=r[r['kind']==1]; k4=r[r['kind']==4]; at=dict(zip(k4['frame'].tolist(),(k4['v'][:,0]/1e6).tolist())); p=k1['v'].astype(np.int64); X=np.array([at.get(int(x),np.nan) for x in k1['frame']])
    for s in j['stretches']:
        q=k6[(k6[:,0]>s['from'])&(k6[:,0]<s['to'])]; m=(p[:,3]>s['from'])&(p[:,3]<s['to']); C=p[m,3]/1e6; F=p[m,0]/1e6; S=X[m]; ok=~np.isnan(S); e=np.diff(S[ok]); T=np.median(e); lo=lambda f:1000/np.mean(np.sort(e)[-max(1,int(len(e)*f)):])
        print('%-8s %-6s refresh %.1f ms | chip %4.0f MHz, processor %4.0f (over 2500: %3.0f %%), %4.1f W | shown %.1f a second, 1 %% / 0.1 %% low %.0f / %.0f, missed %d | commands read to the call %.1f, call to screen %.1f ms'%(n,s['view'],T,np.median(q[:,1]),np.median(q[:,4]),100*(q[:,4]>2500).mean(),np.median(q[:,3])/1e3,1000/e.mean(),lo(.01),lo(.001),np.maximum(np.round(e/T)-1,0).sum(),np.median(C-F),np.nanmedian(S-C)))
