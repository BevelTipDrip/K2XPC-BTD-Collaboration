# the present calls of the user's session with RTSS at 30, in pieces of ten seconds, against the game's own FRAME RATE 30
import json,numpy as np
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)])
def calls(f): raw=open(f,'rb').read(); r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW); p=r['v'][r['kind']==1].astype(np.int64); return np.sort(p[p[:,3]>0][:,3])/1e6
def line(n,d): m=np.median(d); e=np.abs(d-m); print('%-34s %5d calls, middle %.2f ms | off by >0.25 ms %5.1f %%  >1 ms %5.1f %%  >2 ms %5.1f %% | 99 %% %6.2f, longest %6.1f ms'%(n,len(d),m,(e>.25).mean()*100,(e>1).mean()*100,(e>2).mean()*100,np.percentile(d,99),d.max()))
c=calls('../captures/frames/native-20261228-205839.pace'); d=np.diff(c); t=(c[1:]-c[0])/1e3
i=0; k=0
while i+300<len(d) and k<16:
    x=d[i:i+300]
    if 32.5<np.median(x)<34.2: line('RTSS 30, at %4.0f s'%t[i],x); k+=1; i+=300
    else: i+=60
for n in ('ah30-0','ai30-5','ak30','tn-30'):
    c=calls('../captures/auto/%s.pace'%n); j=json.load(open('../captures/auto/%s.json'%n))
    for s in j['stretches']: x=c[(c>s['from']/1e6)&(c<s['to']/1e6)]; line("the game's 30: %s %s"%(n,s['view']),np.diff(x))
