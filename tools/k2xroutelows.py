"""Frames handed over while a recorded route was played, from its start to its end, and in each view: average, 1 % and 0.1 % low (percentiles), longest, over 5 and 6 ms.  py -3.14 tools/k2xroutelows.py RUN [RUN ..]   from kb/; needs KZ_PACE_LOG.

k2xauto.py itself measures only what comes AFTER a route (the seconds the view is held): its table says nothing about the route. Made 2027-01-01."""
import json,sys,re,numpy as np
B='../captures/auto/'; R=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',(5,))])
for n in sys.argv[1:]:
    try: J=json.load(open(B+n+'.json'))
    except FileNotFoundError: continue
    raw=open(B+n+'.pace','rb').read(); r=np.frombuffer(raw[:len(raw)//48*48],R); c=np.sort(r[r['kind']==1]['v'][:,3].astype(np.int64)); log=open(B+n+'.log',encoding='utf-8',errors='replace').read()
    m=re.search(r'route: \d+ places, .* ([\d.]+) s',log); S=[]
    for z in J['stretches']:
        if z['view'].startswith('route/'): L=float(m.group(1)); S.append(('the route, %.0f s'%L,z['from']-int(L*1e9),z['from'])); S.append(('after it',z['from'],z['to']))
        else: S.append((z['view'],z['from'],z['to']))
    for name,a,b in S:
        q=c[(c>=a)&(c<=b)]; y=np.diff(q)/1e6; k=np.sort(y)[::-1]
        print('%-12s %-16s %6d frames, avg %5.1f, 1 %% %5.1f, 0.1 %% %5.1f, longest %5.1f, over 5 ms %4d, over 6 %3d; FATAL %d'%(n,name,len(y),1000/y.mean(),1000/np.percentile(y,99),1000/np.percentile(y,99.9),y.max(),(y>5).sum(),(y>6).sum(),log.count('FATAL')))
