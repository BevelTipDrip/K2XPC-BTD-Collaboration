"""wsum.py RUN..: the way to the bridge in one line each: watts, clocks, busy threads, game's own threads, refreshes missed (seconds 12 to 62 of the way)"""
import sys,json,collections,numpy as np
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)])
for n in sys.argv[1:]:
    R=[]
    for l in open('../captures/deck/%s.watts'%n,errors='replace'):
        p=l.split()
        try:
            if l[0]!='#' and len(p)==14: R.append([float(int(x,16)) if i in(10,11) else float(x) for i,x in enumerate(p)])
        except ValueError: pass
    W=np.array(R); j=json.load(open('../captures/deck/%s.json'%n)); s=j['stretches'][0]; a,b=s['from']+12e9,s['from']+62e9; w=W[(W[:,0]>=a)&(W[:,0]<b)].mean(0)
    raw=open('../captures/deck/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW); S=np.sort(r['v'][r['kind']==4][:,0].astype('i8')); e=np.diff(S[(S>=a)&(S<b)])/1e6; T=np.median(e); c=collections.Counter()
    for name,v in s['threads']: c['SPU workers' if name.startswith('SPURS') else name]+=v
    print('%-8s all %4.1f W, cores %.2f, chip %.2f | chip %4.0f MHz, cores %4.0f | threads busy: Deck %.2f, game %.2f (workers %.2f, main %.2f, queue %.2f, reader %.2f, recorder %.2f, presenter %.2f) | missed in 50 s: %d'%(n,w[1],w[2],w[4],w[6],w[9],w[12],sum(c.values()),c['SPU workers'],c['main'],c['gpu queue'],c['gpu reader'],c['gpu recorder'],c['gpu presenter'],(e>1.5*T).sum()))
