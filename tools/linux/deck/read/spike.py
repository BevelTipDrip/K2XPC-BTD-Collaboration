# spike.py VIEW RUN ..: the frames around each refresh without a new one, with real shown times: from the game (since the frame before), commands to done, handed over (since the one before), and how long before the screen's refresh it was there
import json,numpy as np,sys
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)])
for n in sys.argv[2:]:
    j=json.load(open('../captures/deck/%s.json'%n)); raw=open('../captures/deck/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW)
    k1=r[r['kind']==1]; k4=r[r['kind']==4]; sh=dict(zip(k4['frame'].tolist(),(k4['v'][:,0]/1e6).tolist())); p=k1['v'].astype(np.int64); X=np.array([sh.get(int(x),np.nan) for x in k1['frame']]); q=r['v'][r['kind']==6].astype(np.int64)
    for st in j['stretches']:
        if st['view']!=sys.argv[1]: continue
        m=(p[:,3]>st['from'])&(p[:,3]<st['to']); F=p[m,0]/1e6; C=p[m,3]/1e6; s=X[m]; T=1000/60.003
        # the screen's refreshes as a grid through the shown times
        k=np.round((s-s[0])/T); ok=np.isfinite(s); ph=np.median((s-s[0]-k*T)[ok]); grid=lambda x:(x-s[0]-ph)/T
        lead=s-C; print('%s %s: from the handover to the screen, ms: 1/5/50/95/99 %%: %s'%(n,st['view'],' '.join('%.1f'%x for x in np.nanpercentile(lead,[1,5,50,95,99]))))
        L=np.where(np.diff(s)>25)[0]+1; print('   refreshes without a new frame: %d; seconds between them: %s'%(len(L),' '.join('%.1f'%x for x in np.diff(C[L])/1e3)))
        for i in L[:8]:
            a=max(1,i-3); b=min(len(C)-1,i+3); print('   at %5.1f s | from the game %s | done after %s | handed over %s | to the screen %s'%((C[i]-C[0])/1e3,' '.join('%5.1f'%(F[x]-F[x-1]) for x in range(a,b)),' '.join('%4.1f'%(C[x]-F[x]) for x in range(a,b)),' '.join('%5.1f'%(C[x]-C[x-1]) for x in range(a,b)),' '.join('%5.1f'%lead[x] for x in range(a,b))))
        # by the second: the middle of the lead
        t=(C-C[0])/1e3; print('   to the screen, by the second:',' '.join('%.0f'%np.nanmedian(lead[(t>=k)&(t<k+1)]) for k in range(int(t[-1]))))
