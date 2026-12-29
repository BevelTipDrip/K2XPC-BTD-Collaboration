"""From the game's step to the screen: the whole way, frame by frame, with how even it is.  py -3.14 latency.py RUN [RUN ..]
start: the game asks its clock for the frame's step (rows 3); shown: vkWaitForPresent (rows 4). Middle, 95 % and 99 % of the delay; repeats a minute; and the age of the picture: how old what the eye sees is, averaged over TIME (a picture that stays ages on)."""
import json,sys,numpy as np
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)])
print('%-9s %-6s %6s | %28s | %24s | %14s | %s'%('run','view','fps','start to screen, ms: mid 95 99','last commands to screen','repeats a min','age of the picture over time, ms: middle, 95 %'))
for n in sys.argv[1:]:
    try: j=json.load(open('../captures/deck/%s.json'%n)); raw=open('../captures/deck/%s.pace'%n,'rb').read()
    except OSError: print(n,'-'); continue
    r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW); k1=r[r['kind']==1]; k1=k1[np.argsort(k1['frame'],kind='stable')]; k4=r[r['kind']==4]; sh=dict(zip(k4['frame'].tolist(),(k4['v'][:,0]/1e6).tolist())); p=k1['v'].astype(np.int64); F=p[:,0]/1e6; C=p[:,3]/1e6; X=np.array([sh.get(int(x),np.nan) for x in k1['frame']]); g=np.sort(r['v'][r['kind']==3][:,0].astype(np.int64))/1e6; g=g[np.r_[True,np.diff(g)>4]] if len(g) else g
    for s in j['stretches']:
        a,b=s['from']/1e6,s['to']/1e6; m=(C>a)&(C<b)&np.isfinite(X)
        if m.sum()<200 or len(g)<200: print('%-9s %-6s no shown times or steps'%(n,s['view'])); continue
        f,x=F[m],X[m]; i=np.searchsorted(g,f-2)-1; st=g[np.maximum(i,0)]; ok=(f-st<45)&(x>f)&(x-st<250); st,f,x=st[ok],f[ok],x[ok]; L=x-st; o=np.argsort(x); xs,ss=x[o],st[o]; d=np.diff(xs); rep=(d>25).sum()/((b-a)/6e4)
        T=np.arange(xs[0],xs[-1],1.0); k=np.searchsorted(xs,T,'right')-1; age=T-ss[k]
        real=((np.median(x-C[m][ok]))>1.5)
        print('%-9s %-6s %6.1f | %9.1f %9.1f %8.1f | %24.1f | %14.1f | %8.1f %8.1f%s'%(n,s['view'],1e3/np.median(d) if len(d) else 0,*np.percentile(L,[50,95,99]),np.median(x-f),rep,*np.percentile(age,[50,95]),'' if real else '   (shown times not real)'))
