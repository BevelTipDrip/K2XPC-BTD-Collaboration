"""wattread.py RUN (from the kb folder): a Deck run with watts.py beside it, by 4 s: where the 15 W go, clocks, busy threads, and the refreshes without a new picture"""
import sys,json,numpy as np
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)]); n=sys.argv[1]; step=float(sys.argv[2]) if len(sys.argv)>2 else 4
N=['t','all','cpu','core','gfx','soc','gclk','uclk','fclk','cclk','thr','ind','busy','temp']; R=[]
for l in open('../captures/deck/%s.watts'%n):
    p=l.split()
    if l[0]!='#' and len(p)==14: R.append([float(int(x,16)) if i in(10,11) else float(x) for i,x in enumerate(p)])
W=np.array(R); c={k:i for i,k in enumerate(N)}; j=json.load(open('../captures/deck/%s.json'%n)); raw=open('../captures/deck/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW); S=np.sort(r['v'][r['kind']==4][:,0].astype('i8')); k1=r[r['kind']==1]; call=np.sort(k1['v'][:,3].astype('i8')); fl=np.sort(k1['v'][:,0].astype('i8'))
for s in j['stretches']:
    print('---',s['view'],'  watts: all | cores, chip, rest || MHz: chip, memory, cores || threads busy || missed, frame work uneven (commands read: p95, longest ms) || limits')
    for q in np.arange(s['from'],s['to']-1.5e9,step*1e9):
        w=W[(W[:,0]>=q)&(W[:,0]<q+step*1e9)]; e=np.diff(S[(S>=q)&(S<q+step*1e9)])/1e6; d=np.diff(fl[(fl>=q)&(fl<q+step*1e9)])/1e6
        if len(w)<4: continue
        m=w.mean(0); print('%4.0f s  %4.1f | %4.1f %4.1f %4.1f || %4.0f %4.0f %4.0f || %.1f || %2d  %5.1f %5.1f || %s'%((q-s['from'])/1e9,m[c['all']],m[c['cpu']],m[c['gfx']],m[c['all']]-m[c['cpu']]-m[c['gfx']],m[c['gclk']],m[c['uclk']],m[c['cclk']],m[c['busy']],(e>1.5*np.median(e)).sum(),np.percentile(d,95),d.max(),' '.join('%x:%d%%'%(int(x),100*(w[:,c['ind']]==x).mean()) for x in np.unique(w[:,c['ind']]))[:60]))
