"""The big spikes of all runs with real shown times: a frame that is done some 10 ms later than usual although the game was on time. What came before it, and what after?"""
import glob,json,os,sys,numpy as np
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)]); tot={}
for f in sorted(glob.glob('../captures/deck/*.json'),key=os.path.getmtime):
    n=os.path.basename(f)[:-5]
    if n.split('-')[0] not in (sys.argv[1:] or ['sr','bt','ov','dm']): continue
    try: j=json.load(open(f)); raw=open(f[:-5]+'.pace','rb').read()
    except (OSError,ValueError): continue
    r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW); k1=r[r['kind']==1]; k1=k1[np.argsort(k1['frame'],kind='stable')]; k4=r[r['kind']==4]
    if len(k4)<1000: continue
    sh=dict(zip(k4['frame'].tolist(),(k4['v'][:,0]/1e6).tolist())); p=k1['v'].astype(np.int64); X=np.array([sh.get(int(x),np.nan) for x in k1['frame']])
    for s in j['stretches']:
        m=(p[:,3]>s['from'])&(p[:,3]<s['to']); F=p[m,0]/1e6; C=p[m,3]/1e6; S=X[m]; w=C-F; dF=np.r_[16.7,np.diff(F)]; dC=np.r_[16.7,np.diff(C)]
        rep=S[1:][np.diff(S)>25]           # when the screen showed a picture twice: the new one came at these times
        rep=rep-16.67                       # .. and the refresh it missed
        for i in range(6,len(w)-8):
            if w[i]>np.median(w[i-6:i])+9 and w[i-1]<np.median(w[i-6:i])+4 and dF[i]<22:
                d=C[i]-rep; d=d[(d>-20)]; before=d.min() if len(d) else 1e9; held=(dF[i+1:i+8]>25).any(); t=tot.setdefault(s['view'],[0,0,0,[],[]]); t[0]+=1; t[1]+=before<130; t[2]+=held; t[3].append(before if before<1e3 else np.nan); t[4].append(w[i]-np.median(w[i-6:i]))
print('view    late on the card, game on time | a refresh repeated in the 130 ms before | game held in the next 7 frames | the repeat came before the late call by, ms (middle) | later than usual by, ms (middle)')
for v,t in tot.items(): print('%-7s %8d %30d %36d %30.0f %40.1f'%(v,t[0],t[1],t[2],np.nanmedian(t[3]),np.median(t[4])))
