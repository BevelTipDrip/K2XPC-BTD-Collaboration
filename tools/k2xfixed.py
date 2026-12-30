# k2xfixed.py RUN ...: on a screen with a fixed refresh: how many new pictures each refresh found (one is right), and how long before it they came. Runs of k2xauto.py with K2X_REFRESH=1 and KZ_PACE_LOG=<captures>/auto/RUN.pace (2026-12-30)
import sys,json,numpy as np
R=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',(5,))])
for n in sys.argv[1:]:
    J=json.load(open('../captures/auto/%s.json'%n)); raw=open('../captures/auto/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//48*48],R); c=np.sort(r[r['kind']==1]['v'][:,3].astype(np.int64))/1e6
    v=np.load('../captures/auto/%s.refresh.npy'%n).astype(np.float64); v=v/(1e6 if v[-1]/1e6>c[0]*.5 and abs(v[-1]/1e6-c[-1])<1e6 else 1e4); v=np.sort(v.ravel())
    for z in J['stretches']:
        a,b=z['from']/1e6+500,z['to']/1e6; e=v[(v>a)&(v<b)]
        if len(e)<50: print(n,z['view'],'refreshes there:',len(e),v[:2],a); continue
        T=np.median(np.diff(e)); g=np.round((e-e[0])/T); e=e[0]+np.arange(int(g[-1])+1)*(e[-1]-e[0])/g[-1]; k=np.searchsorted(c,e); per=np.diff(k); before=e[1:]-c[np.clip(k[1:]-1,0,len(c)-1)]
        print('%-8s %-9s %5d refreshes of %.3f ms | none %d, one %d, two or more %d | the newest picture came before the refresh by: at first %.1f, at the end %.1f ms'%(n,z['view'][:9],len(per),(e[-1]-e[0])/(len(e)-1),(per==0).sum(),(per==1).sum(),(per>1).sum(),np.median(before[:60]),np.median(before[-60:])))
