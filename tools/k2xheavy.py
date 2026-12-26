"""The longest 1 % of the frames of a moving view against the others: draws, time inside draw(), and who waits for whom.

    py -3.14 kb/tools/k2xheavy.py NAME ...      runs of k2xauto.py with --views smoky,swing and WITHOUT --jobs; in kb

"drawing thread has nothing to do" near 0 in the long frames means that the drawing thread is what they wait for. With --jobs the recorder itself stalls that
thread (card wait-audit). Written 2026-12-26 (docs/data/drawing-thread-2026-12-26.txt). Needs numpy.
"""
import sys,csv,json,collections,numpy as np; sys.path.insert(0,'tools'); sys.dont_write_bytecode=True
import k2xjobs as J; K=J.KIND
for n in sys.argv[1:]:
    names,e=J.load('../captures/waits/auto-%s.waits'%n); s=json.load(open('../captures/auto/%s.json'%n))['stretches'][1]
    R=[r for r in csv.DictReader(open('../captures/auto/%s.csv'%n)) if s['from']<=int(r['t_ns'])<=s['to']]; t=np.array([int(r['t_ns']) for r in R]); dr=np.array([int(r['draws']) for r in R]); f=np.array([float(r['frame_ms']) for r in R]); dm=np.array([float(r['draw_ms']) for r in R]); g=np.array([float(r['gpu_ms']) for r in R])
    x=e[(e['t0']>=s['from'])&(e['t0']<s['to'])]
    def per(sel):
        o=np.zeros(len(t)); k=np.searchsorted(t,x['t1'][sel].astype(np.int64)); d=(x['t1'][sel]-x['t0'][sel]).astype(float)/1e6; ok=k<len(t); np.add.at(o,k[ok],d[ok]); return o
    W={'drawing thread has nothing to do':per(x['kind']==K['QUEUE_STAGE']),'reader waits for a job\'s commands':per(x['kind']==K['QUEUE_JOB']),'main waits for the draw lists':per((x['kind']==K['MAIN_WAIT'])&(x['a']==0x627CC)),'main waits for the card\'s side':per((x['kind']==K['MAIN_WAIT'])&((x['a']==0x48B18)|(x['a']==0x47A68)))}
    tick=np.sort(x['t0'][x['kind']==K['TICK']].astype(np.int64)); q=np.searchsorted(tick,t)-1; ph=np.where(q>=0,(t-tick[np.maximum(q,0)])/1e6,99)
    hi=np.argsort(-f)[:len(f)//100]; heavy=dr>1900; print('== %s: %d frames; over 1,900 draws: %d (p50 %.2f p99 %.2f ms), under: %d (p50 %.2f p99 %.2f)'%(n,len(f),heavy.sum(),np.median(f[heavy]) if heavy.any() else 0,np.percentile(f[heavy],99) if heavy.any() else 0,(~heavy).sum(),np.median(f[~heavy]),np.percentile(f[~heavy],99)))
    print('   the longest 1 %%: %d of %d with over 1,900 draws; a piece of the logic within 9 ms before: %.0f %%, of all frames %.0f %%'%(heavy[hi].sum(),len(hi),100*(ph[hi]<9).mean(),100*(ph<9).mean()))
    A=(('the longest 1 %',hi),('over 1,900 draws',np.where(heavy)[0]),('the rest',np.where(~heavy)[0]))
    for lab,ix in A: print('   %-18s frame %.2f, draws %.0f, inside draw() %.2f, card %.2f ms | '%(lab,f[ix].mean(),dr[ix].mean(),dm[ix].mean(),g[ix].mean()),'; '.join('%s %.2f'%(k,v[ix].mean()) for k,v in W.items()))
