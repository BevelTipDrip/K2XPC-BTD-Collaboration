"""The draw lists of a frame: the longest tenth of the rounds beside the middle ones, step by step.

    py -3.14 kb/tools/k2xlate.py <run of k2xauto.py> <view: 0 smoky, 1 light>          (from kb; the run needs KZ_WAITS_JOBS=1)

A round goes from the first elf13 (visibility) to the last elf06 (shadow lists). Only what differs by more than 0.03 is printed.
Written 2026-12-24 (main-thread-waits). Needs numpy.
"""
import sys,json,collections,numpy as np; sys.path.insert(0,__import__('os').path.dirname(__import__('os').path.abspath(__file__))); sys.dont_write_bytecode=True
import k2xjobs as K
r,v=sys.argv[1],int(sys.argv[2]); j=json.load(open('../captures/auto/%s.json'%r)); s=j['stretches'][v]; n,e=K.load('../captures/waits/auto-%s.waits'%r); k=K.KIND; e=e[(e['t0']>=s['from'])&(e['t0']<=s['to'])]
T0=lambda z:z['t0'].astype(np.int64); T1=lambda z:z['t1'].astype(np.int64)
J=e[e['kind']==k['JOB']]; J=J[np.argsort(J['t0'])]; nm=np.array(n+[''])[np.minimum(J['name'],len(n))]; t0,t1=T0(J),T1(J)
f=np.sort(T0(e[e['kind']==k['FLIP']])); M=e[e['kind']==k['MAIN_WAIT']]; q=e[e['kind']==K.W.K['TICK']]; tk=np.sort(T0(q))
DL=('elf13','elf11','elf07','elf08','elf09','elf06'); L=np.isin(nm,DL); a0,a1,an=t0[L],t1[L],nm[L]; who=(J['a']&0xffff)[L]; cyc=J['bytes'][L]
HV=~L&np.isin(nm,('elf00','elf01','elf02','elf04','wws04','elf14','elf15','elf18'))
g=np.flatnonzero(np.r_[True,(a0[1:]-np.maximum.accumulate(a1)[:-1])>150000]) # a gap of 0.15 ms: a new round
R=np.split(np.arange(len(a0)),g[1:]); rows=[]
for x in R:
    names=an[x]
    if 'elf08' not in names or 'elf06' not in names or 'elf13' not in names: continue
    b,z=a0[x].min(),a1[x].max(); o={'round':(z-b)/1e6}; p=f[np.searchsorted(f,b)-1]; o['starts after a flip']=(b-p)/1e6
    for w in DL:
        y=x[names==w]; o[w+': first start']=(a0[y].min()-b)/1e6 if len(y) else np.nan; o[w+': last end']=(a1[y].max()-b)/1e6 if len(y) else np.nan; o[w+': sum']=(a1[y]-a0[y]).sum()/1e6; o[w+': longest']=(a1[y]-a0[y]).max()/1e6 if len(y) else np.nan; o[w+': runs']=len(y)
    y=x[names=='elf08']; o['elf08: share of the time on a processor']=np.nan
    i=np.searchsorted(tk,b); o['ms since the tick']=(b-tk[i-1])/1e6 if i else np.nan
    u,w2=np.searchsorted(t0,b-3000000),np.searchsorted(t0,z); q0,q1=t0[u:w2],t1[u:w2]; ov=np.clip(np.minimum(q1,z)-np.maximum(q0,b),0,None)
    o['other jobs at the same time, workers']=ov[~L[u:w2]].sum()/(z-b); o['  of it physics, rays, AI']=ov[HV[u:w2]].sum()/(z-b)
    rows.append(o)
X=np.array([o['round'] for o in rows]); c=np.percentile(X,90); m0,m1=np.percentile(X,[40,60]); A=[o for o in rows if o['round']>=c]; B=[o for o in rows if m0<=o['round']<=m1]
print(r,s['view'],len(rows),'rounds; length p10 %.2f p50 %.2f p90 %.2f p99 %.2f ms'%tuple(np.percentile(X,[10,50,90,99])))
print('%-44s %8s %8s'%('','longest','middle'))
for w in rows[0]:
    a,b=np.nanmean([o[w] for o in A]),np.nanmean([o[w] for o in B])
    if abs(a-b)>.03 or w=='round': print('%-44s %8.2f %8.2f'%(w,a,b))
