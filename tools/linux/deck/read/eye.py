"""What reaches the screen and what the game goes through.  py -3.14 eye.py RUN [RUN ..]
hitches: refreshes that repeat a picture. echoes: hitches after which the game itself has a frame of over 25 ms within 0.2 s."""
import json,sys,numpy as np
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)]); T=1000/60.003
print('%-8s %-6s %4s | %8s | %8s | %17s | %14s | %18s | %s'%('run','view','s','hitches','echoes','game over 25 ms','calls over 25','call to screen, ms','left out'))
for n in sys.argv[1:]:
    try: j=json.load(open('../captures/deck/%s.json'%n)); raw=open('../captures/deck/%s.pace'%n,'rb').read()
    except OSError: print(n,'-'); continue
    r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW); k1=r[r['kind']==1]; k1=k1[np.argsort(k1['frame'],kind='stable')]; k4=r[r['kind']==4]; sh=dict(zip(k4['frame'].tolist(),(k4['v'][:,0]/1e6).tolist())); p=k1['v'].astype(np.int64); X=np.array([sh.get(int(x),np.nan) for x in k1['frame']]); lo=np.sort(r['v'][r['kind']==8][:,0].astype(np.int64))/1e6
    # the game's own frames: its flips, with those left out (they have no row 1): their moment is that of the row 8, a little before the flip
    F=p[:,0]/1e6
    for s in j['stretches']:
        a,b=s['from']/1e6,s['to']/1e6; m=(p[:,3]/1e6>a)&(p[:,3]/1e6<b); C=p[m,3]/1e6; S=X[m]; f=F[(F>a)&(F<b)]; q=(lo>a)&(lo<b); d=np.diff(f); u=np.where(d>25)[0]; lg=np.array([f[i+1] for i in u if not ((lo>f[i]-9)&(lo<f[i+1]+9)).any()]); z=np.where(np.diff(S)>25)[0]; hit=S[z+1]-T
        print('%-8s %-6s %4.0f | %8d | %8d | %17d | %14d | %18.0f | %d'%(n,s['view'],(b-a)/1e3,len(hit),sum(((lg>h-5)&(lg<h+200)).any() for h in hit) if len(lg) else 0,len(lg),(np.diff(C)>25).sum(),np.nanmedian(S-C),q.sum()))
