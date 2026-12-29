# who.py RUN ..: each refresh without a new frame: did the game's commands come late, or did the card take long (commands to done)?
import numpy as np,json,sys
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)])
print('%-9s %-6s %7s | %-26s | %-40s | %s'%('run','view','missed','game late / card long / both / neither','commands to done, ms: usual, at a miss','chip MHz: usual, within 0.3 s before a miss'))
for n in sys.argv[1:]:
    try: j=json.load(open('../captures/deck/%s.json'%n))
    except OSError: print(n,'-'); continue
    raw=open('../captures/deck/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW)
    k1=r[r['kind']==1]; k4=r[r['kind']==4]; sh=dict(zip(k4['frame'].tolist(),(k4['v'][:,0]/1e6).tolist())); p=k1['v'].astype(np.int64); s=np.array([sh.get(int(x),np.nan) for x in k1['frame']]); q=r['v'][r['kind']==6].astype(np.int64)
    for st in j['stretches']:
        m=(p[:,3]>st['from'])&(p[:,3]<st['to']); F=p[m,0]/1e6; C=p[m,3]/1e6; X=s[m] if np.isfinite(s[m]).any() else C; dF=np.diff(F); w=C-F; late=np.where(np.diff(X)>25)[0]+1; mw=np.median(w); c=dict(g=0,c=0,b=0,n=0)
        for i in late:
            a=max(0,i-2); g=dF[max(0,i-3):i].max()>20.5; k=w[a:i+1].max()>mw+3; c['b' if g and k else 'g' if g else 'c' if k else 'n']+=1
        u=q[(q[:,0]>st['from'])&(q[:,0]<st['to'])]; near=[x for i in late for x in u[(u[:,0]/1e6>C[i]-300)&(u[:,0]/1e6<=C[i])][:,1]]
        print('%-9s %-6s %4d    | %4d / %4d / %4d / %4d              | %5.1f  %5.1f                             | %5.0f  %s'%(n,st['view'],len(late),c['g'],c['c'],c['b'],c['n'],mw,np.mean([w[max(0,i-2):i+1].max() for i in late]) if len(late) else 0,u[:,1].mean() if len(u) else 0,'%5.0f'%np.mean(near) if near else '-'))
