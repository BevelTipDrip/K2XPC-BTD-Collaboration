# queue.py RUN ..: how many refreshes a done frame waits (handover to screen), when that grows (a refresh without a new frame) and when it shrinks, and what the game does there
import json,numpy as np,sys
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)]); T=1000/60.003
for n in sys.argv[1:]:
    j=json.load(open('../captures/deck/%s.json'%n)); raw=open('../captures/deck/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW)
    k1=r[r['kind']==1]; k4=r[r['kind']==4]; sh=dict(zip(k4['frame'].tolist(),(k4['v'][:,0]/1e6).tolist())); p=k1['v'].astype(np.int64); X=np.array([sh.get(int(x),np.nan) for x in k1['frame']]); q=r['v'][r['kind']==6].astype(np.int64)
    for st in j['stretches']:
        m=(p[:,3]>st['from'])&(p[:,3]<st['to']); F=p[m,0]/1e6; C=p[m,3]/1e6; B=p[m,4]/1e6; s=X[m]; lead=s-C; dF=np.diff(F); dC=np.diff(C); dS=np.diff(s)
        up=np.where(dS>25)[0]+1; long=np.where(dC>25)[0]+1; both=sum(any(abs(int(a)-int(b))<=1 for b in up) for a in long); after=[min([C[l]-C[u] for l in long if l>u] or [np.nan]) for u in up]
        i=long[:3]
        print('%-9s %-5s waits %2.0f ms (5 to 95 %%: %2.0f to %2.0f) | refreshes missed %2d | long handovers %2d, of them at a miss %d; after a miss they come in ms: %s | at a long handover: lead before %s after %s, game interval %s'%(n,st['view'],np.nanmedian(lead),*np.nanpercentile(lead,[5,95]),len(up),len(long),both,' '.join('%.0f'%x for x in after[:6]),' '.join('%.0f'%lead[x-1] for x in i),' '.join('%.0f'%lead[x] for x in i),' '.join('%.0f'%dF[max(0,x-2):x+1].max() for x in i)))
