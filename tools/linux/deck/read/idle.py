"""Misses by the minute, how they are spread, and the idle states over the run.  py -3.14 idle.py RUN [RUN ..]   (RUN.idle0, RUN.idle1: name, uses, us, disabled, summed over the processors)"""
import json,sys,numpy as np
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)]); T=1000/60.003
for n in sys.argv[1:]:
    j=json.load(open('../captures/deck/%s.json'%n)); raw=open('../captures/deck/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW); k4=r[r['kind']==4]; s=j['stretches'][0]; a,b=s['from']/1e6,s['to']/1e6; S=np.sort(k4['v'][:,0].astype(np.int64))/1e6; S=S[(S>a)&(S<b)]; d=np.diff(S); hit=S[1:][d>25]; m=(b-a)/6e4; q=r['v'][r['kind']==6].astype(np.int64); q=q[(q[:,0]/1e6>a)&(q[:,0]/1e6<b)]
        # 95 % range of a count (square root rule)
    k=len(hit); print('== %s: %d repeats in %.1f min = %.1f a minute (95 %%: %.1f to %.1f); by the minute: %s'%(n,k,m,k/m,(k-1.96*k**.5)/m,(k+1.96*k**.5)/m,' '.join(str(int(x)) for x in np.histogram(hit,np.arange(a,b+1,60000))[0])))
    g=np.diff(hit)/1e3; print('   between two: middle %.1f s, within half a second %d, longest calm %.0f s | chip %.1f W, %d MHz, processor %d MHz'%(np.median(g),(g<.5).sum(),g.max(),q[:,3].mean()/1e3,np.median(q[:,1]),np.median(q[:,4])))
    try:
        A,B=({l.split()[0]:list(map(int,l.split()[1:])) for l in open('../captures/deck/%s.idle%d'%(n,i))} for i in (0,1)); w=sum(B[x][1]-A[x][1] for x in B); print('   idle states over the whole run:',', '.join('%s %.0f %% of the idle time, %.0f times a second%s'%(x,100*(B[x][1]-A[x][1])/w,(B[x][0]-A[x][0])/(m*60+95),' (off on %d processors)'%B[x][2] if B[x][2] else '') for x in sorted(B)))
    except OSError: pass
