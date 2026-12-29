# what a fixed beat would do with the frames as they were recorded: done at C; handed over at grid + offset, with the frame's own place on the grid; late: done after that. For each constant delay after the middle of "done"
import json,numpy as np,sys
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)]); T=1000/60.003
print('run / view: share of frames done too late for a beat that lies so many ms behind the usual moment, and how even the calls would be (share over 2 ms off; now -> then)')
for n in sys.argv[1:]:
    j=json.load(open('../captures/deck/%s.json'%n)); raw=open('../captures/deck/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW); p=r['v'][r['kind']==1].astype(np.int64)
    for st in j['stretches']:
        m=(p[:,3]>st['from'])&(p[:,3]<st['to']); C=p[m,3]/1e6; k=np.arange(len(C)); 
        # the frame's place on the grid: a slow line through the times (it takes the jumps of a whole refresh as they are)
        q=np.round((C-C[0])/T); q=np.maximum.accumulate(q+np.arange(len(q))*1e-9); base=C[0]+q*T; ph=C-base; ph=ph-np.median(ph)
        o=[]
        for D in (2,4,6,10,16.7):
            t=np.maximum(C,base+np.median(C-base)+D); d=np.abs(np.diff(t)-np.round(np.diff(t)/T)*T); o.append('%4.1f: %4.1f %% late, %4.1f %% uneven'%(D,(ph>D).mean()*100,(d>2).mean()*100))
        d0=np.diff(C); d0=np.abs(d0-np.round(d0/T)*T); print('%-9s %-5s now %4.1f %% | %s'%(n,st['view'],(d0>2).mean()*100,' | '.join(o)))
