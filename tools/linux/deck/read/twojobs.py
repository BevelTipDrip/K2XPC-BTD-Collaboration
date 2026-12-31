# dcmp.py A B: two Deck runs with jobs: ms a frame by program, all threads, main thread, drawing thread, frames
import sys,struct,json,numpy as np; sys.path.insert(0,'tools'); import k2xjobs as J
T=J.T; K=dict(J.KIND); K.update({q:64+i for i,q in enumerate(J.W.COUNTERS)}); I=lambda q:q.astype(np.int64); R=[]
for f in sys.argv[1:3]:
    names,e=J.load('../captures/deck/%s.waits'%f); fr=e['frame']; hi=int(fr.max()); e=e[(fr>=hi-1800)&(fr<hi-60)]; fl=np.sort(I(e['t0'][e['kind']==K['FLIP']])); n=len(fl)-1; d=np.diff(fl)/1e6; ms=(I(e['t1'])-I(e['t0']))/1e6
    job=e['kind']==K['JOB']; jb=e[job]; w=ms[job].copy(); o=np.argsort(jb['t0'],kind='stable'); jb=jb[o]; w=w[o]; rest=np.isin(e['kind'],(K['SPU_SLEEP'],K['SPU_SPIN'])); F=max(len(np.unique(jb['frame'])),1)
    for th in np.unique(jb['thread']):
        i=np.where(jb['thread']==th)[0]; r=rest&(e['thread']==th); s0=e['t0'][r]; sm=ms[r]
        if len(s0): at=np.searchsorted(jb['t0'][i],s0,'right')-1; ok=(at>=0)&(s0<jb['t1'][i][np.maximum(at,0)]); np.subtract.at(w,i[at[ok]],sm[ok])
    P={names[x] if x<len(names) else str(x):(w[jb['name']==x].sum()/F,(jb['name']==x).sum()/F) for x in np.unique(jb['name'])}; s=lambda q,ad=None:ms[(e['kind']==K[q])&((e['a']==ad) if ad is not None else True)].sum()/n; c=lambda q:e['a'][e['kind']==K[q]].astype(float).sum()/n; b=lambda q:e['bytes'][e['kind']==K[q]].astype(float).sum()/n
    R.append((P,dict(frame=d.mean(),p99=np.percentile(d,99),longest=d.max(),drawing=d.mean()-s('QUEUE_STAGE')-s('GPU_WAIT'),main_waits=s('MAIN_WAIT'),recorder=s('RECORD'),draws=c('UP_VS_CONST'),copies=c('UP_VERTEX_MAIN'),MB=b('UP_VERTEX_MAIN')/1e6,all_jobs=sum(v[0] for k,v in P.items() if 'own share' not in k and 'helped' not in k))))
a,b=R; print('%-22s %9s %9s'%('ms a frame',*sys.argv[1:3])); [print('%-22s %9.2f %9.2f'%(k,a[1][k],b[1][k])) for k in a[1]]
print(); [print('%-22s %6.2f (%5.1f runs)  %6.2f (%5.1f)   %+.2f'%(k[:22],*a[0].get(k,(0,0)),*b[0].get(k,(0,0)),b[0].get(k,(0,0))[0]-a[0].get(k,(0,0))[0])) for k in sorted(a[0],key=lambda q:-a[0][q][0])[:22]]
