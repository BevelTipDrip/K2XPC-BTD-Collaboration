"""How even the turning comes into upstream's pictures, from its own KZ_PACE_LOG: the time up to which the mouse counts in a picture against the time between it and the one before. Ours: k2xhand.py.  py -3.14 tools/k2xhand_upstream.py RUN [RUN ..]   from kb/. Made 2027-01-01."""
import json,sys,numpy as np
B='../captures/auto/'; ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',(5,))])
def upstream(n):
    d=np.frombuffer((lambda r:r[:len(r)//24*24])(open(B+n+'.pace','rb').read()),'<u8').reshape(-1,3); k=(d[:,0]>>32).astype(int); t=d[:,1].astype(np.int64); v=d[:,2].astype(np.int64); took={}; c=0; out=[]
    for w,x,y in zip(k,t,v):
        if w==12: c=x
        elif w==2 and y: took[y]=c; c=0
        elif w==9 and y and took.get(y): out.append((x,took[y]))
    return np.array(out,dtype=np.int64)
def ours(n):
    raw=open(B+n+'.pace','rb').read(); r=np.frombuffer(raw[:len(raw)//48*48],ROW); h=r[r['kind']==10]['v'].astype(np.int64); start=np.sort(r[r['kind']==3]['v'][:,0].astype(np.int64)); call=np.sort(r[r['kind']==1]['v'][:,3].astype(np.int64)); m=min(len(start),len(call)); return h,start,call
for n in sys.argv[1:]:
    J=json.load(open(B+n+'.json')); log=open(B+n+'.log',encoding='utf-8',errors='replace').read()
    if 'BTD Edition' in log: print(n,'ours: read with tools/k2xhand.py'); continue
    a=upstream(n)
    for z in J['stretches']:
        q=a[(a[:,0]>=z['from'])&(a[:,0]<=z['to'])]; dt,dc=np.diff(q[:,0])/1e6,np.diff(q[:,1])/1e6; ok=(dt<50)&(dt>0)&(dc<100); off=np.abs(dt-dc)[ok]
        print('%-14s %-10s upstream: %5d pictures; the turn in a picture is off from its time by over 0.5 ms in %4.1f %%, over 1 ms in %4.1f %%; worst 1 %% %.2f ms; the mouse is %.1f ms old when it is handed over'%(n,z['view'],ok.sum(),100*(off>.5).mean(),100*(off>1).mean(),np.percentile(off,99),np.median(q[:,0]-q[:,1])/1e6))
