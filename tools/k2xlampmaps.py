"""k2xlampmaps.py FILE.kzc: the lamps' shadow maps of each recorded frame (from clear to clear, 256 x 256 at 2D30000): how many, and how many of their draws are word for word as in the frame before. In kb; some 40 s for four frames. Made 2027-01-02."""
import sys,struct,collections; sys.path.insert(0,'../K2XPC-line/tools'); from rsxdump import records
R={}; frames=[]; cur=None; maps=[]; seq=[]; draws=0; target=None; total=0; totals=[]
def close():
    global cur
    if cur is not None and cur['draws']: maps.append(cur)
    cur=None
for t,a,c,p,m in records(sys.argv[1]):
    if t==3: close(); frames.append(maps); totals.append(total); maps=[]; total=0; continue
    if t!=1: continue
    if a==0x1D94:
        if c==1 and R.get(0x210)==R.get(0x214) and R.get(0x200,0)>>16==256: close(); cur=dict(z=R.get(0x214,0),seq=[],cuts=[],draws=0,state=(R.get(0xA00),R.get(0xA04)))
        else: close()
    elif cur is not None and a in (0x210,0x214,0x200,0x204) and c!=R.get(a): close()
    if a==0x1808 and c: total+=1
    if cur is not None:
        cur['seq'].append((a,c))
        if a==0x1808 and not c: cur['draws']+=1; cur['cuts'].append(len(cur['seq']))
    R[a]=c
print('frames',len(frames),'draws in each',totals)
for f,M in enumerate(frames): print('frame %d: %d depth-only maps, %d draws: '%(f,len(M),sum(x['draws'] for x in M)),' '.join('%X/%dx%d:%d'%(x['z'],(x['state'][0] or 0)>>16,(x['state'][1] or 0)>>16,x['draws']) for x in M)[:900])
def parts(x):
    o=[];a=0
    for c in x['cuts']: o.append(tuple(x['seq'][a:c])); a=c
    return o
for f in range(1,len(frames)):
    A,B=frames[f-1],frames[f]; same=0; sd=0; nd=0; diff=collections.Counter(); best=[]
    P=[(collections.Counter(parts(x)),x) for x in A]
    for x in B:
        q=parts(x); nd+=len(q); whole=any(x['seq']==y['seq'] for y in A); same+=whole; n=max((sum((collections.Counter(q)&c).values()) for c,_ in P),default=0); sd+=n; best.append('%d/%d'%(n,len(q)))
        if not whole:
            y=max(P,key=lambda z:sum((collections.Counter(q)&z[0]).values()))[1]
            if len(y['seq'])==len(x['seq']):
                for (a,c),(a2,c2) in zip(x['seq'],y['seq']):
                    if (a,c)!=(a2,c2): diff[a]+=1
    print('frame %d against %d: %d of %d maps word for word the same; draws the same as in the best matching map: %d of %d | each: %s'%(f,f-1,same,len(B),sd,nd,' '.join(best))); print('     where the words differ (method: times):',' '.join('%X:%d'%z for z in diff.most_common(14)))
