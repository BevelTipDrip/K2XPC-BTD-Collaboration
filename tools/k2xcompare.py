"""Ours against any other version, each view, and a route from its start to its end:  py -3.14 tools/k2xcompare.py [deck] RUN [RUN ..]   from kb/. Made 2027-01-01 for upstream's 1.3.1 (docs/data/upstream-1.3.1-2027-01-01.txt).

PC (k2xauto.py with K2X_REFRESH=1, KZ_PACE_LOG): the time between the calls that present (what RTSS shows), and the refreshes of the monitor, seen from outside: those without a new call since the one before show the same picture again. Refreshes alone say nothing:
with a fixed rate they are even whatever the game does. Deck (k2xdeck.py): the calls, and when each picture was on the screen (present-wait). Ours writes 48-byte rows (kinds 1 and 4), upstream's KZ_PACE_LOG 24-byte rows (9; 20 is our addition in branch test/upstream-131)."""
import json, re, sys
import numpy as np
a=sys.argv[1:]; deck=a[0]=='deck'; a=a[1:] if deck else a; B='../captures/deck/' if deck else '../captures/auto/'; ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',(5,))])
def rows(n,ours):
    raw=open(B+n+'.pace','rb').read()
    if ours: r=np.frombuffer(raw[:len(raw)//48*48],ROW); return np.sort(r[r['kind']==1]['v'][:,3].astype(np.int64)),np.sort(r[r['kind']==4]['v'][:,0].astype(np.int64))
    d=np.frombuffer(raw[:len(raw)//24*24],'<u8').reshape(-1,3); k=d[:,0]>>32; return np.sort(d[k==9][:,1].astype(np.int64)),np.sort(d[k==20][:,1].astype(np.int64))
def lows(y): return '%5.1f / %5.1f'%(1000/np.percentile(y,99),1000/np.percentile(y,99.9))
for n in a:
    try: J=json.load(open(B+n+'.json'))
    except FileNotFoundError: print(n,'not there'); continue
    log=open(B+n+'.log',encoding='utf-8',errors='replace').read(); ours='BTD Edition' in log; c,s=rows(n,ours); m=re.search(r'route: \d+ places, .* ([\d.]+) s',log); ref=None if deck else np.sort(np.load(B+n+'.refresh.npy'))
    for z in J['stretches']:
        x,y=z['from'],z['to']
        if z['view'].startswith('route/'): y=x; x-=int(float(m.group(1))*1e9)
        q=c[(c>=x)&(c<=y)]; d=np.diff(q)/1e6
        t='%-14s %-16s %s calls: avg %5.1f, 1 %% / 0.1 %% low %s, longest %5.1f ms, over 5 ms %4d'%(n,z['view'],'ours    ' if ours else 'upstream',1000/d.mean(),lows(d),d.max(),(d>5).sum())
        if deck:
            w=s[(s>=x)&(s<=y)]; e=np.diff(w)/1e6
            if len(e)>20: T=11.111; miss=int(np.maximum(np.round(e/T)-1,0).sum()); t+=' | shown: %d in %.0f s, refresh %.2f ms, without a new picture %d (%.1f %%), lows %s'%(len(w),(y-x)/1e9,T,miss,100*miss/(miss+len(w)),lows(e))
        else:
            w=ref[(ref>=x)&(ref<=y)]; k=np.diff(np.searchsorted(c,w)); t+=' | monitor: %.1f refreshes a second, without a new picture %d (%.1f %%), pictures never shown %d'%(1e3/np.mean(np.diff(w)/1e6),(k==0).sum(),100*(k==0).mean(),np.maximum(k-1,0).sum())
        print(t,'| FATAL',log.count('FATAL')) if log.count('FATAL') else print(t)
