"""The refreshes without a new picture on the Deck, by second since each stretch began: single ones, or a burst?  py -3.14 tools/linux/deck/read/misswhen.py RUN [RUN ..]   from kb/; needs KZ_PACE_SHOWN=1. Made 2027-01-01."""
import json,sys,re,numpy as np
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)])
for n in sys.argv[1:]:
    j=json.load(open('../captures/deck/%s.json'%n)); raw=open('../captures/deck/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//48*48],ROW); k1,k4=r[r['kind']==1],r[r['kind']==4]
    at=dict(zip(k4['frame'].tolist(),(k4['v'][:,0]/1e6).tolist())); p=k1['v'].astype(np.int64); X=np.array([at.get(int(x),np.nan) for x in k1['frame']])
    for s in j['stretches']:
        m=(p[:,3]>s['from'])&(p[:,3]<s['to']); Y=X[m]; Y=Y[~np.isnan(Y)]; e=np.diff(Y); T=np.median(e); miss=np.maximum(np.round(e/T)-1,0); w=miss>0; t=(Y[1:][w]-s['from']/1e6)/1000; c={}
        for a,b in zip(t,miss[w]): c[int(a)]=c.get(int(a),0)+int(b)
        print('%-16s %-6s %5d: '%(n,s['view'],miss.sum()),' '.join('%ds:%d'%x for x in sorted(c.items())))
