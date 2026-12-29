"""When in the refresh our calls come, and which phase goes with a repeat: from our own recording alone.  py -3.14 when.py RUN [RUN ..]
The refresh is taken from the shown times (rows 4; their earliest phase within two seconds)."""
import json,sys,numpy as np
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)]); T=1000/60.003
print('calls by ms BEFORE the next refresh, % of all:'); print('%-9s'%'','  '.join('%3d'%-x for x in range(-16,0)),'| within 2 ms of the middle')
for n in sys.argv[1:]:
    try: j=json.load(open('../captures/deck/%s.json'%n)); raw=open('../captures/deck/%s.pace'%n,'rb').read()
    except OSError: continue
    r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW); s=j['stretches'][0]; a,b=s['from']/1e6,s['to']/1e6; S=np.sort(r[r['kind']==4]['v'][:,0].astype(np.int64))/1e6; S=S[(S>a)&(S<b)]; C=np.sort(r[r['kind']==1]['v'][:,3].astype(np.int64))/1e6; C=C[(C>a)&(C<b)]; out=[]
    for x in np.arange(a,b,2000):
        z=S[(S>=x)&(S<x+2000)]; c=C[(C>=x)&(C<x+2000)]
        if len(z)<60 or not len(c): continue
        w=np.exp(2j*np.pi*z/T); mid=np.angle(w.mean())/(2*np.pi)*T; d=((z-mid+T/2)%T)-T/2; e=mid+np.percentile(d,3); out+=list(-((e-c)%T))
    o=np.array(out); h=np.histogram(o,np.arange(-16.67,.01,1.0417))[0]; m=np.median(o); print('%-9s'%n,'  '.join('%3.0f'%(100*v/len(o)) for v in h),'| %.0f %% (middle %.1f)'%((np.abs(o-m)<2).mean()*100,m))
