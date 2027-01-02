"""missed.py RUN..: for each refresh without a new picture: was the queue thread late with the frame (so the processor's side), or was it handed over in time and shown late (the card, the compositor)?
Behind the beat: against an even beat through the eight frames before. Needs KZ_PACE_LOG with KZ_PACE_SHOWN=1. The column "done" of the recorder is 0 on the Deck: it is not used.  From kb/. Made 2027-01-01."""
import sys,json,numpy as np
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)])
for n in sys.argv[1:]:
    p='../captures/deck/%s'%n; j=json.load(open(p+'.json')); s=j['stretches'][0]; raw=open(p+'.pace','rb').read(); r=np.frombuffer(raw[:len(raw)//48*48],ROW); k1,k4=r[r['kind']==1],r[r['kind']==4]
    v=k1['v'].astype(np.int64)/1e6; w=(v[:,3]>s['from']/1e6)&(v[:,3]<s['to']/1e6); at=dict(zip(k4['frame'].tolist(),(k4['v'][:,0]/1e6).tolist())); X=np.array([at.get(int(q),np.nan) for q in k1['frame'][w]]); v=v[w]; g=~np.isnan(X); X,v=X[g],v[g]
    e=np.diff(X); m=np.round(e/np.median(e))-1; bad=np.flatnonzero(m>0)+1; ok=np.flatnonzero(m==0)+1; ok=ok[ok>8]; bad=bad[bad>8]; flip,call=v[:,0],v[:,3]
    # how late the frame is against an even beat through the eight frames before it
    def off(t,i): b=t[i-8:i]; return t[i]-(b.mean()+np.median(np.diff(X))*4.5)
    A=np.array([[off(flip,i),off(call,i),call[i]-flip[i],X[i]-call[i]] for i in bad]); B=np.array([[off(flip,i),off(call,i),call[i]-flip[i],X[i]-call[i]] for i in ok[::7]]); md=np.median
    print('%-5s missed %2d | queue thread behind the beat by %.1f ms (usually %.1f) | handed over behind it by %.1f (%.1f) | from queue to hand-over %.1f (%.1f) | to the screen %.1f (%.1f)'%((n,len(bad))+sum(((md(A[:,c]),md(B[:,c])) for c in range(4)),())))
    d=A[:,2]-md(B[:,2]); print('      queue thread over 3 ms behind: %d; not, but the way from it to the hand-over over 3 ms longer: %d; neither (handed over in time, shown late): %d'%((A[:,0]>3).sum(),((A[:,0]<=3)&(d>3)).sum(),((A[:,0]<=3)&(d<=3)).sum()))
