import json,numpy as np,sys
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)]); T=1000/60.003
print('%-9s %-6s | calls off >2 ms | refreshes missed in 25 s | done to call, ms | call to screen, ms (middle) | together'%('run','view'))
for n in sys.argv[1:]:
    j=json.load(open('../captures/deck/%s.json'%n)); raw=open('../captures/deck/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW); k1=r[r['kind']==1]; k4=r[r['kind']==4]; sh=dict(zip(k4['frame'].tolist(),(k4['v'][:,0]/1e6).tolist())); p=k1['v'].astype(np.int64); X=np.array([sh.get(int(x),np.nan) for x in k1['frame']])
    for s in j['stretches']:
        m=(p[:,3]>s['from'])&(p[:,3]<s['to']); F=p[m,0]/1e6; C=p[m,3]/1e6; S=X[m]; d=np.diff(C); print('%-9s %-6s | %12.1f %%  | %22d   | %14.1f   | %18.1f          | %5.1f'%(n,s['view'],(np.abs(d-np.median(d))>2).mean()*100,(np.diff(S)>25).sum(),np.median(C-F),np.nanmedian(S-C),np.nanmedian(S-F)))
