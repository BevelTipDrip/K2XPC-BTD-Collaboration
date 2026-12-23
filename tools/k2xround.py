"""The engine's round in a KZ_WAITS file: main thread alone, jobs up to the second pass's commands, jobs to the end; and which waits delay it.

    py -3.14 kb/tools/k2xround.py <file.waits> <from flip> <to flip>

Tied to update 1.29 of the game: 0627CC is where the main thread waits for all jobs of a frame, 048B18 where it waits for
the end-of-frame label E00104B0, xxxx60DC the place where the queue waits for the commands of the second drawing pass.
Written 2026-12-22 (work item gpu-half-busy-uneven-frames). Standard library only.
"""
import sys,collections,bisect,statistics as st; sys.path.insert(0,__import__('os').path.dirname(__import__('os').path.abspath(__file__))); sys.dont_write_bytecode=True
import k2xwaits as k
W,lo,hi=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]); names,ev=k.load(W); K=k.K; q=k.pct
t=sorted(e[0] for e in ev if e[3]==K['FLIP'] and lo<=e[4]<=hi); ev=[e for e in ev if t[0]<=e[0]<=t[-1]]
by=collections.defaultdict(list)
for e in ev: by[e[3]].append(e)
for v in by.values(): v.sort()
def grp(lr,gap):
    g=[]
    for e in by[K['MAIN_WAIT']]:
        if e[4]==lr:
            if g and e[0]-g[-1][1]<gap: g[-1][1]=e[1]
            else: g.append([e[0],e[1]])
    return g
A=grp(0x48B18,200000); G=grp(0x627CC,300000); L=[e[0] for e in by[K['LABEL_EARLY']] if e[4]==0xE00104B0]
J=[e for e in by[K['QUEUE_JOB']] if e[4]&0x3FFFF in(0x160DC,0x26580)]; je=[e[1] for e in J]; ab=[a[0] for a in A]
S=[]  # a round of main: done -> arrives -> label -> waits for jobs -> done
for g,h in zip(G,G[1:]):
    i=bisect.bisect_right(ab,g[1]); 
    if i>=len(A) or not g[1]<A[i][0]<h[0] or h[1]-g[1]>14e6: continue
    if i+1<len(A) and A[i+1][0]<h[0]: continue
    a=A[i]; x=bisect.bisect_right(je,a[0]); c=je[x] if x<len(je) and je[x]<h[1]+1e6 else None
    if c: S.append((g[1],a[0],a[1],h[0],h[1],c))
m=lambda f,z=S:[f(s)/1e6 for s in z]; y=m(lambda s:s[4]-s[0]); print(len(S),'whole rounds; p50 %.2f p95 %.2f p99 %.2f sd %.2f'%(q(y,50),q(y,95),q(y,99),st.pstdev(y)))
def part(nm,f):
    v=m(f); print('  %-58s p50 %.2f p95 %.2f sd %.2f  grows with the round %+.2f'%(nm,q(v,50),q(v,95),st.pstdev(v),st.covariance(v,y)/st.variance(y)))
part('1 main alone: jobs seen done -> it arrives at the label',lambda s:s[1]-s[0]); part('2 it arrives -> commands of the second pass written',lambda s:s[5]-s[1]); part('3 commands written -> all jobs done',lambda s:s[4]-s[5])
part('  main waits for the end-of-frame label (inside 2 and 3)',lambda s:s[2]-s[1]); part('  main waits for the last jobs (inside 3)',lambda s:s[4]-s[3])
w=m(lambda s:s[2]-s[1]); print('jobs done, after main ARRIVED: sd %.2f; after the LABEL: sd %.2f; does a longer label wait delay them? %+.2f (1 = fully)'%(st.pstdev(m(lambda s:s[4]-s[1])),st.pstdev(m(lambda s:s[4]-s[2])),st.covariance(m(lambda s:s[4]-s[1]),w)/st.variance(w)))
# labels of frame-memory blocks: do SPU programs ever look at one that is not there yet, and how long until it is stored?
H=sorted((e[1],e[0]) for e in by[K['LABEL_HELD']] if e[4]==0xE0010480); he=[h[0] for h in H]
P=by[K['LABEL_POLL']]; inside=0; rem=[]
for e in P:
    i=bisect.bisect_right(he,e[0])
    if i<len(H) and H[i][1]<e[0]: inside+=1; rem.append((H[i][0]-e[0])/1e3)
print('looks at the block label: %d; while one was held back: %.0f%%, stored p50 %.0f us later'%(len(P),100*inside/len(P),q(rem,50)))
th=collections.Counter(e[7] for e in P); print('by %d threads'%len(th)); g=[(b[0]-a[0])/1e3 for a,b in zip(P,P[1:])]; print('gap between any two looks: p50 %.0f p90 %.0f us'%(q(g,50),q(g,90)))
# rate of job runs: does a long frame hold more of them, or just more time?
c=[e for e in by[64+k.COUNTERS.index('SPU_RUN_NS')]]; ft=[]; 
for e in c:
    i=bisect.bisect_left(t,e[0])-1
    if 0<=i<len(t)-1: ft.append(((t[i+1]-t[i])/1e6,e[4],e[2]/1e6))
ft.sort(); z=len(ft)
for nm,x in(('shortest 10%',ft[:z//10]),('middle',ft[int(z*.4):int(z*.6)]),('longest 10%',ft[-z//10:])): print('  %-13s %.2f ms: %.0f job runs, %.0f a ms'%(nm,st.fmean(a[0] for a in x),st.fmean(a[1] for a in x),st.fmean(a[1]/a[0] for a in x)))
two=[(a+b) for a,b in zip([(q-p)/1e6 for p,q in zip(t,t[1:])],[(q-p)/1e6 for p,q in zip(t[1:],t[2:])])]
print('SPU sleeps on line 22F28380: p50 %.0f p99 %.0f us, %.1f a frame'%(q([(e[1]-e[0])/1e3 for e in by[K['SPU_SLEEP']] if e[4]==0x22F28380],50),q([(e[1]-e[0])/1e3 for e in by[K['SPU_SLEEP']] if e[4]==0x22F28380],99),sum(e[4]==0x22F28380 for e in by[K['SPU_SLEEP']])/(len(t)-1)))
