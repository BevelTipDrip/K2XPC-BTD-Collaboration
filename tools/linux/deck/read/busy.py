# busy.py RUN VIEW: how busy the graphics chip was, sample by sample, against the frames in the same moment
import json,numpy as np,sys
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)])
for n in sys.argv[2:]:
    j=json.load(open('../captures/deck/%s.json'%n)); raw=open('../captures/deck/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW)
    p=r['v'][r['kind']==1].astype(np.int64); q=r['v'][r['kind']==6].astype(np.int64)
    for st in j['stretches']:
        if st['view']!=sys.argv[1]: continue
        m=(p[:,3]>st['from'])&(p[:,3]<st['to']); F=p[m,0]/1e6; C=p[m,3]/1e6; u=q[(q[:,0]>st['from'])&(q[:,0]<st['to'])]; t=u[:,0]/1e6; b=u[:,2]; w=C-F; dF=np.r_[16.7,np.diff(F)]; dC=np.r_[16.7,np.diff(C)]
        print('%s %s: %d samples of the chip, busy: 5/25/50/75/95 %%: %s; clock %d to %d; power %.1f to %.1f W'%(n,st['view'],len(b),' '.join('%.0f'%x for x in np.percentile(b,[5,25,50,75,95])),u[:,1].min(),u[:,1].max(),u[:,3].min()/1e3,u[:,3].max()/1e3))
        for lo,hi in ((0,60),(60,70),(70,80),(80,90),(90,101)):
            k=np.where((b>=lo)&(b<hi))[0]
            if not len(k): continue
            x=[]; 
            for i in k:
                z=(C>t[i]-120)&(C<=t[i]+10); 
                if z.sum(): x.append((w[z].mean(),w[z].max(),dF[z].max(),dF[z].min(),dC[z].max(),z.sum(),u[i,3]/1e3,u[i,4]))
            x=np.array(x); print('   busy %3d to %3d: %3d samples | commands to done %4.1f ms (worst %4.1f) | from the game: shortest %4.1f, longest %4.1f ms | handed over: longest %4.1f | frames in 130 ms %.2f | %.1f W, processor %4.0f MHz'%(lo,hi,len(k),x[:,0].mean(),x[:,1].mean(),x[:,3].mean(),x[:,2].mean(),x[:,4].mean(),x[:,5].mean(),x[:,6].mean(),x[:,7].mean()))
        print('   by the second, busy:',' '.join('%.0f'%b[(t>=t[0]+k*1000)&(t<t[0]+k*1000+1000)].mean() for k in range(int((t[-1]-t[0])/1000)))); print('   by the second, commands to done:',' '.join('%.1f'%w[(C>=t[0]+k*1000)&(C<t[0]+k*1000+1000)].mean() for k in range(int((t[-1]-t[0])/1000)))); print('   the first samples:',' '.join('%d'%x for x in b[:60]))
