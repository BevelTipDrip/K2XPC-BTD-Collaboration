"""The game's 15 Hz logic tick in the main thread's samples (KZ_MAIN_STACKS; profile-session.ps1 -Stacks): what it runs, and what it costs.

    py -3.14 kb/tools/k2xtick.py <captures/stacks/...-main.txt>      (in kb: ../captures/...)

Lists the functions of the game whose time comes back every 66.7 ms, takes the largest of them as the mark of a tick, and
compares the loops that have it with the others, by function (inclusive). The sampler stops the thread again and again: loops are
longer than in play, so read shares, not milliseconds. Written 2026-12-23 (gpu-half-busy-uneven-frames). Needs numpy, generated/.
"""
import sys,re,glob,bisect,collections,pickle,os,numpy as np
W=os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..')); pk=os.path.join(__import__('tempfile').gettempdir(),'k2x-funcs.pkl')
if os.path.exists(pk): A=pickle.load(open(pk,'rb'))
else:
    A=set()
    for p in glob.glob(W+'/K2XPC-BTD-Collaboration/generated/ppu/ppu_*.cpp'):
        for m in re.finditer(r'^PPU_FUNC\((?:sub|orig)_([0-9A-F]{8})\)',open(p,errors='ignore').read(),re.M): A.add(int(m[1],16))
    A=sorted(A); pickle.dump(A,open(pk,'wb'))
fn=lambda a:A[bisect.bisect_right(A,a)-1] if a>=A[0] else 0
loops=[[]]
for l in open(sys.argv[1]):
    if not l[0].isdigit(): continue
    l=l.split(); t=int(l[0])
    if loops[-1] and t<loops[-1][-1][0]: loops.append([])
    loops[-1].append((t,[fn(int(x,16)) for x in l[2:]],[int(x,16) for x in l[2:]]))
loops=loops[1:-1]; ln=np.array([x[-1][0]/1e6 for x in loops]); st=np.r_[0,np.cumsum(ln)][:-1]; n=len(loops); print('##',os.path.basename(sys.argv[1]),n,'loops, %.1f s; length p50 %.2f p90 %.2f p99 %.2f ms'%(ln.sum()/1000,*np.percentile(ln,(50,90,99))))
inc=[collections.Counter() for _ in loops]
for i,x in enumerate(loops):
    k=ln[i]/max(len(x),1)
    for t,f,_ in x:
        for a in set(f): inc[i][a]+=k
tot=collections.Counter(); 
for c in inc: tot.update(c)
per=np.arange(60,74,0.1); ph=np.exp(-2j*np.pi*st[:,None]/per[None,:]); res=[]
for a,v in tot.items():
    if v/n<0.02: continue
    y=np.array([c.get(a,0) for c in inc]); z=y-y.mean(); s=np.abs((z[:,None]*ph).sum(0))/np.sqrt((z*z).sum()+1e-12); res.append((s.max(),per[s.argmax()],a,v/n,(y>0.15).mean()))
res.sort(reverse=True); print('   functions with the strongest beat near 66.7 ms (strength, period, function, ms a loop on average, share of loops with it)')
for r in res[:26]: print('   %5.1f %5.1f  sub_%08X  %.3f  %3.0f %%'%(r[0],r[1],r[2],r[3],100*r[4]))
key=res[0][2]; best=[r for r in res if r[4]<0.4 and r[0]>0.8*res[0][0]]; key=max(best,key=lambda r:r[3])[2] if best else key
T=np.array([c.get(key,0)>0.15 for c in inc]); g=np.diff(st[T]); g=g[g>20]; print('   loops with sub_%08X: %d (%.0f %%), one to the next p50 %.1f ms; length %.2f against %.2f ms; it costs %.2f ms there'%(key,T.sum(),100*T.mean(),np.median(g),np.median(ln[T]),np.median(ln[~T]),np.mean([inc[i][key] for i in np.where(T)[0]])))
a=collections.Counter(); b=collections.Counter()
for i in range(n): (a if T[i] else b).update(inc[i])
na,nb=T.sum(),(~T).sum(); print('   inclusive ms, loops with it | without | more')
for f in sorted(a,key=lambda f:-(a[f]/na-b[f]/nb))[:34]: print('      sub_%08X %6.2f %6.2f %+6.2f'%(f,a[f]/na,b[f]/nb,a[f]/na-b[f]/nb))
