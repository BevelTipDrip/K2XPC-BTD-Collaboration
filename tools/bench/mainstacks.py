# mainstacks.py FILE [FROM_MS TO_MS [MIN_SHARE]]: where the engine's main thread is in that part of its loop: a call tree of the game's functions (KZ_MAIN_STACKS). Times in ms per loop.
import sys,re,glob,bisect,collections,os
A=[]
for p in glob.glob('generated/ppu/ppu_*.cpp'):
    for m in re.finditer(r'^PPU_FUNC\((?:sub|orig)_([0-9A-F]{8})\)',open(p,errors='ignore').read(),re.M): A.append(int(m[1],16))
A=sorted(set(A)); fn=lambda a:A[bisect.bisect_right(A,a)-1] if a>=A[0] else 0
lo=float(sys.argv[2]) if len(sys.argv)>2 else 0; hi=float(sys.argv[3]) if len(sys.argv)>3 else 99; least=float(sys.argv[4]) if len(sys.argv)>4 else .04
L=[l.split() for l in open(sys.argv[1])][1:]; loops=sum(1 for a,b in zip(L,L[1:]) if int(b[0])<int(a[0])) or 1
tot=sum(1 for l in L if int(l[0])<2e8); per=tot and 1/loops
import itertools
dt=None
tree=lambda:[0,collections.defaultdict(tree)]
root=tree(); n=0; leaf=collections.Counter()
wait=0
for l in L:
    ph=int(l[0])/1e6
    if not lo<=ph<hi: continue
    n+=1; st=[fn(int(x,16)) for x in l[2:]]; st=[a for a,_ in itertools.groupby(st)][::-1]; t=root; t[0]+=1
    for a in st: t=t[1][a]; t[0]+=1
print('%d loops, %d samples in this part, %.2f ms a loop'%(loops,n,0))
S=float(os.environ.get('MS','0')) or None                        # length of the part per loop: samples are spread evenly
span=S or (hi-lo if hi<90 else 1); k=span/max(1,n)
def show(t,d):
    for a,c in sorted(t[1].items(),key=lambda q:-q[1][0]):
        if c[0]*k>=least: print('%6.2f %s%X'%(c[0]*k,'  '*d,a)); show(c,d+1)
show(root,0)
