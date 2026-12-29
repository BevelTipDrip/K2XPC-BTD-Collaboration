"""A session played by hand on the Deck, in pieces: settings, screen, power, and the spikes by the step they begin in.  py -3.14 session.py FILE.pace [seconds a piece]"""
import sys,numpy as np
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)])
raw=open(sys.argv[1],'rb').read(); r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW); step=float(sys.argv[2]) if len(sys.argv)>2 else 20
k1=r[r['kind']==1]; k1=k1[np.argsort(k1['frame'],kind='stable')]; p=k1['v'].astype(np.int64); F=p[:,0]/1e6; C=p[:,3]/1e6; w=C-F; t0=F[0]; k5=r[r['kind']==5]['v'].astype(np.int64); q=r[r['kind']==6]['v'].astype(np.int64); names=['fps','msaa','height','shadows','lod','post']
sets=[((x[0]/1e6-t0)/1e3,names[x[1]],int(x[2]) if x[2]<2**62 else int(x[2])-2**64) for x in k5]
dF=np.r_[0,np.diff(F)]; dC=np.r_[0,np.diff(C)]; t=(F-t0)/1e3; now={}
print('%d frames, %.0f s'%(len(F),t[-1])); print('from s | fps msaa height | fps got | power W, chip MHz (10/50/90 %), busy | processor MHz | spikes: game late, card late, both | longest from the game, call')
i=0
for a in np.arange(0,t[-1],step):
    ch=[s for s in sets if a<=s[0]<a+step]
    for s in sets:
        if s[0]<a+step/2: now[s[1]]=s[2]
    m=(t>=a)&(t<a+step)
    if m.sum()<60: continue
    f=np.where(m)[0]; med=np.median(dF[f]); mw=np.median(w[f]); u=q[(q[:,0]/1e6>=t0+a*1e3)&(q[:,0]/1e6<t0+(a+step)*1e3)]; g=c=b=0; last=-9
    for k in f[6:]:
        if (dF[k]>med+7 or dC[k]>med+7) and k-last>6:
            last=k; late=dF[k-1:k+1].max()>med+5; card=w[k]>mw+5; g+=late and not card; c+=card and not late; b+=late and card
    print('%5.0f  | %4s %3s %5s | %6.1f  | %4.1f  %5.0f %5.0f %5.0f  %3.0f %% | %5.0f | %3d %3d %3d | %5.0f %5.0f  %s'%(a,now.get('fps'),now.get('msaa'),now.get('height'),1000/np.mean(dF[f]),u[:,3].mean()/1e3 if len(u) else 0,*(np.percentile(u[:,1],[10,50,90]) if len(u) else (0,0,0)),u[:,2].mean() if len(u) else 0,u[:,4].mean() if len(u) else 0,g,c,b,dF[f].max(),dC[f].max(),'; '.join('%s=%s'%s[1:] for s in ch)[:60]))
