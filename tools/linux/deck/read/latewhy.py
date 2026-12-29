"""Turning: what made a refresh go without a picture?  py -3.14 latewhy.py RUN VIEW   For each repeat: the game's commands late, the card slow, or neither."""
import json,sys,numpy as np
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)]); n,view=sys.argv[1:3]; j=json.load(open('../captures/deck/%s.json'%n)); raw=open('../captures/deck/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW)
k1=r[r['kind']==1]; k1=k1[np.argsort(k1['frame'],kind='stable')]; k4=r[r['kind']==4]; sh=dict(zip(k4['frame'].tolist(),(k4['v'][:,0]/1e6).tolist())); p=k1['v'].astype(np.int64); F=p[:,0]/1e6; C=p[:,3]/1e6; X=np.array([sh.get(int(x),np.nan) for x in k1['frame']]); g=np.sort(r['v'][r['kind']==3][:,0].astype(np.int64))/1e6; g=g[np.r_[True,np.diff(g)>4]]
s=[x for x in j['stretches'] if x['view']==view][0]; a,b=s['from']/1e6,s['to']/1e6; m=(C>a)&(C<b); F,C,X=F[m],C[m],X[m]; i=np.searchsorted(g,F-2)-1; w=F-g[np.maximum(i,0)]; w[w>40]=np.nan; dC=np.r_[16.7,np.diff(C)]; dF=np.r_[16.7,np.diff(F)]; up=np.where(np.diff(X)>25)[0]+1; med=np.nanmedian(w); mc=np.median(C-F); q=r['v'][r['kind']==6].astype(np.int64)
print('%s %s: start to commands done, ms: middle %.1f, 95 %% %.1f, 99 %% %.1f | commands to call: middle %.1f, 95 %% %.1f'%(n,view,med,np.nanpercentile(w,95),np.nanpercentile(w,99),mc,np.percentile(C-F,95))); c=dict(game=0,card=0,neither=0)
for k in up:
    z=slice(max(0,k-1),k+1); game=np.nanmax(dF[z])>20.5; card=np.max((C-F)[z])>mc+3.5; c['game' if game else 'card' if card else 'neither']+=1
print('  of %d repeats: the game\'s commands late %d, the card or the call late %d, neither %d; seconds: %s'%(len(up),c['game'],c['card'],c['neither'],' '.join('%.0f'%((C[k]-a)/1e3) for k in up[:40])))
