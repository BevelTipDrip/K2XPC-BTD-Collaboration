# chain.py RUN ..: how evenly each step of a frame hands on: the engine's frame start (rows 3), the game's flip, the present call, the screen. And whether a missed refresh follows an uneven call
import json,numpy as np,sys
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)]); T=1000/60.003
def ev(x):
    d=np.diff(x); d=d[(d>0)&(d<200)]; e=np.abs(d-T); return '%4.2f %5.1f %5.1f %5.1f%%'%(np.median(e),np.percentile(e,95),np.percentile(d,99.9),(e>2).mean()*100)
print('off the even 16.67 ms: middle, 95 %, longest of 1,000, share over 2 ms'); print('%-9s %-5s | %-28s | %-28s | %-28s | %-28s'%('run','view','frame start','flip (game done)','present call','on the screen'))
for n in sys.argv[1:]:
    j=json.load(open('../captures/deck/%s.json'%n)); raw=open('../captures/deck/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW)
    k1=r[r['kind']==1]; k4=r[r['kind']==4]; sh=dict(zip(k4['frame'].tolist(),(k4['v'][:,0]/1e6).tolist())); p=k1['v'].astype(np.int64); X=np.array([sh.get(int(x),np.nan) for x in k1['frame']]); k3=np.sort(r['v'][r['kind']==3][:,0].astype(np.int64))/1e6
    for st in j['stretches']:
        a,b=st['from'],st['to']; m=(p[:,3]>a)&(p[:,3]<b); F=p[m,0]/1e6; C=p[m,3]/1e6; s=X[m]; g=k3[(k3>a/1e6)&(k3<b/1e6)]; g=g[np.r_[True,np.diff(g)>4]]
        have=np.isfinite(s).mean()>.9
        print('%-9s %-5s | %-28s | %-28s | %-28s | %-28s'%(n,st['view'],ev(g) if len(g)>100 else '-',ev(F),ev(C),ev(s) if have else '-'))
        if have:
            dC=np.abs(np.r_[0,np.diff(C)]-T); up=np.where(np.diff(s)>25)[0]+1; q=np.round((s-np.nanmedian(s))/T); ph=np.nanmedian(s-np.nanmedian(s)-q*T); res=s-np.nanmedian(s)-q*T-ph
            near=[dC[max(0,u-4):u+1].max() for u in up]; base=[dC[max(0,i-4):i+1].max() for i in range(5,len(C),3)]
            print('            worst call of the last five before a miss: %.1f ms off, anywhere: %.1f | our thread hears of the frame on the screen after the refresh: 50/95/99.9 %%: %.2f %.2f %.2f, at a miss %.2f'%(np.median(near) if near else 0,np.median(base),*(np.nanpercentile(res,[50,95,99.9])-np.nanpercentile(res,1)),(np.nanmedian(res[up])-np.nanpercentile(res,1)) if len(up) else 0))
