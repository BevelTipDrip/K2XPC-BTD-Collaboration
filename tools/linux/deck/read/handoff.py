"""From the last commands of a frame to the screen, for any version, the author's too (its recordings hold only the call: it hands over right after the last commands).  py -3.14 handoff.py RUN [RUN ..]
Repeats a minute, and how old the picture is that the eye sees, over time (a picture that stays ages on). From the game's step on: latency.py."""
import json,sys,numpy as np
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)])
print('%-9s %-6s %5s %7s | %24s | %20s | %8s | %s'%('run','view','fps','shown','flip to screen 50 95 99','call to screen 50 95','rep/min','age from flip 50 95 99'))
for n in sys.argv[1:]:
    try: j=json.load(open('../captures/deck/%s.json'%n)); raw=open('../captures/deck/%s.pace'%n,'rb').read()
    except OSError as e: print(n,'-',e); continue
    r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW); kinds={int(k):int((r['kind']==k).sum()) for k in np.unique(r['kind'])}
    k1=r[r['kind']==1]; k1=k1[np.argsort(k1['frame'],kind='stable')]; k4=r[r['kind']==4]; sh=dict(zip(k4['frame'].tolist(),(k4['v'][:,0]/1e6).tolist()))
    p=k1['v'].astype(np.int64); F=p[:,0]/1e6; C=p[:,3]/1e6; X=np.array([sh.get(int(x),np.nan) for x in k1['frame']])
    for s in j['stretches']:
        a,b=s['from']/1e6,s['to']/1e6; m=(C>a)&(C<b); mm=m&np.isfinite(X)
        if mm.sum()<200:
            print('%-9s %-6s %5.1f   no shown times; rows %s; calls 50 99 max: %s'%(n,s['view'],m.sum()/((b-a)/1e3),kinds,np.round(np.percentile(np.diff(C[m]),[50,99,100]),1) if m.sum()>10 else '-')); continue
        f,c,x=(F if F.max()>1 else C)[mm],C[mm],X[mm]; ok=(x>=c)&(x-f<400); f,c,x=f[ok],c[ok],x[ok]; o=np.argsort(x); xs,fs=x[o],f[o]; d=np.diff(xs); T=np.arange(xs[0],xs[-1],1.0); k=np.searchsorted(xs,T,'right')-1; age=T-fs[k]
        print('%-9s %-6s %5.1f %6.0f%% | %8.1f%8.1f%8.1f | %10.1f%10.1f | %8.1f | %6.1f %6.1f %6.1f'%(n,s['view'],1e3*(len(xs)-1)/(xs[-1]-xs[0]),100*mm.sum()/m.sum(),*np.percentile(x-f,[50,95,99]),*np.percentile(x-c,[50,95]),(d>25).sum()/((b-a)/6e4),*np.percentile(age,[50,95,99])))
