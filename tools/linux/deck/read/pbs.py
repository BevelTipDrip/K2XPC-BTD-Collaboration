import json,numpy as np,sys
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)])
print('%-9s %-6s %6s | %-52s | %-26s | %s'%('run','view','fps','present call: middle; off by >0.25 / >1 / >2 ms','99 %, 99.9 %, longest ms','monitor (rows 2): the same shares'))
for n in sys.argv[1:]:
    j=json.load(open('../captures/auto/%s.json'%n)); raw=open('../captures/auto/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW); p=r['v'][r['kind']==1].astype(np.int64); v=np.sort(r['v'][r['kind']==2][:,0].astype(np.int64))/1e6
    for s in j['stretches']:
        a,b=s['from'],s['to']; m=(p[:,3]>a)&(p[:,3]<b); c=np.sort(p[m,3])/1e6; d=np.diff(c); f=np.diff(np.sort(p[m,0])/1e6); w=(p[m,3]-p[m,0])/1e6; q=np.diff(v[(v>a/1e6)&(v<b/1e6)])
        sh=lambda x:'%5.1f %5.1f %5.1f %%'%tuple((np.abs(x-np.median(x))>k).mean()*100 for k in (.25,1,2)) if len(x)>50 else '-'
        print('%-9s %-6s %6.1f | %6.2f ms; %s                | %6.2f %6.2f %6.2f       | %5.2f ms: %s | commands to call %4.1f ms (95 %%: %4.1f)'%(n,s['view'],1000/d.mean(),np.median(d),sh(d),np.percentile(d,99),np.percentile(d,99.9),d.max(),np.median(q) if len(q) else 0,sh(q),np.median(w),np.percentile(w,95)))
