"""The game's 15 Hz logic tick on the main thread as a tree of functions: how much of it computes and how much stands still.

    py -3.14 kb/tools/k2xticktree.py <captures/stacks/...-main.txt> [least ms a tick to print, 0.12]      (KZ_MAIN_STACKS; in kb: ../captures/...)

Takes the functions that run only around a tick (sub_004E6CD0, the physics step, marks it) and adds up their samples. "Standing" is
time outside the game's code; a loop of the game's own that reads memory again and again counts as computing (sub_003CB818 is one).
Unlike k2xtick.py it does not lump a tick's frame with the ones after it. Written 2026-12-23 (main-thread-waits). Needs numpy.
"""
import sys,bisect,collections,pickle,os,tempfile,numpy as np
A=pickle.load(open(os.path.join(tempfile.gettempdir(),'k2x-funcs.pkl'),'rb')); fn=lambda a:A[bisect.bisect_right(A,a)-1] if a>=A[0] else 0
f=open(sys.argv[1]); base=int(f.readline().split()[1],16); SIZE=0x4000000
P=[];R=[];K=[]
for l in f:
    l=l.split(); P.append(int(l[0])); R.append(int(l[1],16)); K.append([fn(int(x,16)) for x in l[2:]])
P=np.array(P); n=len(P); 
# absolute time: samples are about evenly spaced; the phase only goes back when the wait was seen
d=np.diff(P); step=np.median(d[(d>0)&(d<400000)])/1e6; t=np.zeros(n); dt=np.where((d>0)&(d<3e6),d,step*1e6)/1e6; t[1:]=np.cumsum(dt); print('%d samples, %.3f ms apart, %.1f s'%(n,step,t[-1]/1000))
T0=0x4E6CD0; has=np.array([T0 in k for k in K]); on=np.flatnonzero(has&~np.r_[False,has[:-1]]); st=[t[on[0]]]
for i in on[1:]:
    if t[i]-st[-1]>30: st.append(t[i])
st=np.array(st); print(len(st),'ticks, apart p50 %.1f ms'%np.median(np.diff(st)))
# functions that run only around a tick: phase after the start of a tick, -25..+25 ms
ph=np.array([x-st[min(max(np.searchsorted(st,x)-1,0),len(st)-1)] for x in t]); tot=collections.Counter(); 
hist=collections.defaultdict(lambda:np.zeros(24))
for k,x in zip(K,ph):
    b=int(x/66.4*24)%24
    for a in set(k): hist[a][b]+=1
only={a for a,h in hist.items() if h.sum()>=.05*len(st)/step and h.max()+np.sort(h)[-2]+np.sort(h)[-3]>.85*h.sum()}
sel=[i for i in range(n) if any(a in only for a in K[i])]; W=dt.mean() if 0 else step
print('in code that runs only in ticks: %.2f ms a tick'%(len(sel)*W/len(st)))
inside=lambda r:base<=r<base+SIZE
tree=collections.Counter(); stand=collections.Counter()
for i in sel:
    k=K[i][::-1]; j=next(q for q,a in enumerate(k) if a in only); path=[]
    for a in k[max(j-1,0):]:
        if not path or path[-1]!=a: path.append(a)
    for q in range(1,len(path)+1): tree[tuple(path[:q])]+=1; stand[tuple(path[:q])]+=not inside(R[i])
s=sum(not inside(R[i]) for i in sel)*W/len(st); print('of it standing (not in the game\'s code): %.2f ms'%s); lim=float(sys.argv[2]) if len(sys.argv)>2 else .12
def show(p,depth):
    c=sorted((x for x in tree if len(x)==len(p)+1 and x[:len(p)]==p),key=lambda x:-tree[x])
    for x in c:
        ms=tree[x]*W/len(st)
        if ms<lim: continue
        print('%s%08X %.2f ms (standing %.2f)'%('  '*depth,x[-1],ms,stand[x]*W/len(st))); show(x,depth+1)
show((),0)
