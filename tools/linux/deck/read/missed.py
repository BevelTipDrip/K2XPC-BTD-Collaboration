"""Gamescope's own refresh log against ours.  py -3.14 missed.py RUN [RUN ..]   needs <captures>/deck/st-gamescope.txt (journalctl -o short-monotonic, vblank_debug 1)
Every refresh that got no new picture: did gamescope say "missed vblank" there, how long had it needed; and when came the image back to us (rows 7)?"""
import json,re,sys,numpy as np
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)]); say=[]; last=None
for l in open('../captures/deck/st-gamescope.txt',encoding='utf-8',errors='replace'):
    m=re.match(r'\[\s*([\d.]+)\]',l); 
    if not m: continue
    t=float(m[1])*1e3
    if 'missed vblank' in l: last=t
    k=re.search(r'rollingMaxDrawTime: ([\d.]+)ms lastDrawTime: ([\d.]+)ms lastOffset: ([\d.]+)ms - drawTime: ([\d.]+)ms offset: ([\d.]+)ms',l)
    if k: say.append((t,last is not None and t-last<3,*map(float,k.groups()))); last=None
say=np.array(say,dtype=float)
for n in sys.argv[1:]:
    j=json.load(open('../captures/deck/%s.json'%n)); raw=open('../captures/deck/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW); k1=r[r['kind']==1]; k1=k1[np.argsort(k1['frame'],kind='stable')]; k4=r[r['kind']==4]; sh=dict(zip(k4['frame'].tolist(),(k4['v'][:,0]/1e6).tolist())); p=k1['v'].astype(np.int64); X=np.array([sh.get(int(x),np.nan) for x in k1['frame']]); g=r['v'][r['kind']==7].astype(np.int64)
    for s in j['stretches']:
        a,b=s['from']/1e6,s['to']/1e6; m=(p[:,3]/1e6>a)&(p[:,3]/1e6<b); F=p[m,0]/1e6; C=p[m,3]/1e6; S=X[m]; w=C-F; up=np.where(np.diff(S)>25)[0]+1; z=say[(say[:,0]>a)&(say[:,0]<b)]; miss=z[z[:,1]>0]; wait=(g[:,1]-g[:,0])/1e6; ga=g[:,1]/1e6; q=(ga>a)&(ga<b)
        print('== %s %s: %.0f s, %d refreshes without a new picture; gamescope says "missed vblank" %d times; its drawing time, ms: middle %.2f, longest %.2f; it wakes %.2f to %.2f ms before the refresh'%(n,s['view'],(b-a)/1e3,len(up),len(miss),np.median(z[:,5]) if len(z) else 0,z[:,5].max() if len(z) else 0,z[:,6].min() if len(z) else 0,z[:,6].max() if len(z) else 0))
        print('   from asking for an image to having it, ms: middle %.1f, 95 %% %.1f, longest %.1f'%((np.median(wait[q]),np.percentile(wait[q],95),wait[q].max()) if q.any() else (0,0,0)))
        for u in up[:12]:
            t=S[u]-16.67; d=miss[:,0]-t if len(miss) else np.array([]); k=np.argmin(np.abs(d)) if len(d) else -1; c=np.where((C>t-20)&(C<t+130))[0]; late=[i for i in c if w[i]>np.median(w[max(0,i-9):max(1,i-2)])+7]; print('   refresh without a picture at %6.2f s | gamescope: %s | then a frame done late: %s'%((t-a)/1e3,('missed, %.1f ms from it, had drawn %.2f ms'%(d[k],miss[k,5])) if k>=0 and abs(d[k])<60 else 'nothing','%.0f ms after, %.1f ms later than usual'%(C[late[0]]-t,w[late[0]]-np.median(w[max(0,late[0]-9):late[0]-2])) if late else 'no'))
