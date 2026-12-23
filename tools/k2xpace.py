"""Frame pacing on both sides of a frame limiter that holds the frame in the present call (RTSS, a driver's limit).

    py -3.14 kb/tools/k2xpace.py <name of the run> <label>:<from s>:<to s> ...      (in kb; a KZ_WAITS file in ../captures/waits)
    py -3.14 kb/tools/k2xpace.py <name of the run>                                  (draws every 10 s: which stretch is which view)

KZ_FRAMES, KZ_TRANSFERS and k2xframes.py take the time of a flip on the queue thread, before vkQueuePresent. With a limit in
force that is not what leaves the game: the limiter evens it out inside the call. 'present returns' is what comes after it.
Without a limit both are the same. 'main starts': the main thread goes from waiting (for the tasks of the last
frame, 627CC, or for the card's side, 48B18) to at least 1 ms of work. 'card finishes': the end of the last batch handed over before
the present call. The user, 2026-12-23: "we should be looking both at when frames start, finish, and when presented is declared. For
actual perception of smoothness, even present calls is usually the deciding factor". Seconds count from the first flip. Written 2026-12-23 (gpu-half-busy-uneven-frames). Needs numpy.
"""
import sys,os,glob,csv,collections,numpy as np; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); sys.dont_write_bytecode=True
import k2xjobs as K; k=K.KIND; P=np.percentile
def st(d,md=None):
    md=np.median(d); c=np.abs(np.diff(d)); return 'p50 %.2f  p1 %.2f  p99 %.2f  p99.9 %.2f | 1%% low %.1f  0.1%% low %.1f | change p99 %.2f | sd %.2f | over p50+0.9: %.1f a sec'%(md,P(d,1),P(d,99),P(d,99.9),1000/P(d,99),1000/P(d,99.9),P(c,99),d.std(),(d-md>0.9).sum()/(d.sum()/1000))
def go(f,parts):
    names,e=K.load(sorted(glob.glob('../captures/waits/%s*.waits'%f))[-1]); e=e[np.isin(e['kind'],[1,k['MAIN_WAIT'],k['PRESENT'],k['QUEUE_JOB'],k['GPU_DRAWS'],k['SUBMIT']])]; e=e[np.argsort(e['t0'],kind='stable')]; fl=e[e['kind']==1]; ft=fl['t0'].astype(np.int64); t0=int(ft[0]); pr=e[e['kind']==k['PRESENT']]; a0=pr['t0'].astype(np.int64); a1=pr['t1'].astype(np.int64)
    R=list(csv.DictReader(open(sorted(glob.glob('../captures/transfers/%s*.csv'%f))[-1]))); dr=np.array([float(r['draws']) for r in R]); sec=np.cumsum([float(r['frame_ms']) for r in R])/1000
    sb=e[e['kind']==k['SUBMIT']]; gd=e[e['kind']==k['GPU_DRAWS']]; ends=dict(zip(gd['a'].tolist(),gd['t1'].tolist())); i=np.searchsorted(sb['t0'].astype(np.int64),a0)-1; gf=np.array([ends.get(int(sb['a'][x]),0) if x>=0 else 0 for x in i],np.int64)
    M=e[e['kind']==k['MAIN_WAIT']]; main=collections.Counter(M['thread'].tolist()).most_common(1)[0][0]; M=M[M['thread']==main]; Y=M[np.isin(M['a'],[0x627CC,0x48B18])]; y0=Y['t0'].astype(np.int64); y1=Y['t1'].astype(np.int64); go_=y1[np.r_[y0[1:]-y1[:-1]>1000000,True]]
    print('##',f); 
    if not parts:
        for s in np.arange(0,sec[-1],10): m=(sec>=s)&(sec<s+10); print('   %3d s: %4.0f draws'%(s,np.median(dr[m])),end=';')
        print(); return
    for lab,a,b in parts:
        A,B=t0+a*1e9,t0+b*1e9; m=(a0>=A)&(a0<B); n=m.sum(); print('  %s, %d-%d s, %.0f draws, %d frames'%(lab,a,b,np.median(dr[(sec>=a)&(sec<b)]),n)); q=go_[(go_>=A)&(go_<B)]; g=gf[m]; g=g[g>0]; print('     main starts        : '+st(np.diff(q)/1e6)+(' (%d)'%len(q) if abs(len(q)/n-1)<0.02 else ' (%d of %d found: do not use this line)'%(len(q),n))); print('     card finishes      : '+st(np.diff(g)/1e6)+' (%d)'%len(g)); d=(a1[m][:len(gf[m])]-gf[m])[gf[m]>0]/1e6; print('     from the card being done to present returning: p1 %.2f p50 %.2f p99 %.2f ms'%tuple(P(d,(1,50,99)))); print('     flips on the queue : '+st(np.diff(ft[(ft>=A)&(ft<B)])/1e6)); print('     present begins     : '+st(np.diff(a0[m])/1e6)); print('     present returns    : '+st(np.diff(a1[m])/1e6))
        x=(a1-a0)[m]/1e6; w=M[(M['t0']>=A)&(M['t0']<B)]; g=lambda ad:((w['t1']-w['t0'])[w['a']==ad]).sum()/1e6/n; q=e[(e['kind']==k['QUEUE_JOB'])&(e['t0']>=A)&(e['t0']<B)]; print('     held in present p1 %.2f p50 %.2f p99 %.2f ms, under 0.2 ms: %.1f %% of frames; main waits 627CC %.2f, 48B18 %.2f ms a frame; queue waits for jobs %.2f'%(*P(x,(1,50,99)),100*(x<0.2).mean(),g(0x627CC),g(0x48B18),((q['t1']-q['t0']).sum())/1e6/n))
f=sys.argv[1]; go(f,[(x.split(':')[0],float(x.split(':')[1]),float(x.split(':')[2])) for x in sys.argv[2:]])
