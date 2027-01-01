"""mainlong.py RUN: the main thread's long waits in the fight: by place, how many and how long; the waits of a frame taken together by place"""
import sys,json,collections,numpy as np; sys.path.insert(0,'tools'); import k2xjobs as J
K=J.KIND; n=sys.argv[1]; names,E=J.load('../captures/deck/%s.waits'%n); j=json.load(open('../captures/deck/%s.json'%n)); t0=j['stretches'][0]['from']; a=(E['t0'].astype('i8')-t0)/1e6; b=(E['t1'].astype('i8')-t0)/1e6
m=(E['kind']==K['MAIN_WAIT'])&(a>1000)&(a<46000); d=b-a; P=collections.defaultdict(list)
for i in np.flatnonzero(m): P[int(E['a'][i])].append((d[i],a[i]))
print(n,'| place: waits over 4 ms (longest ms at s) | all waits there, ms in 45 s'); 
for k,v in sorted(P.items(),key=lambda q:-sum(x for x,_ in q[1] if x>4))[:7]:
    L=sorted((x for x in v if x[0]>4),reverse=True); print('   %6X: %2d%s | %5.0f'%(k,len(L),' ('+', '.join('%.1f at %.2f'%(x,t/1e3) for x,t in L[:5])+')' if L else '',sum(x for x,_ in v)))
