import sys
from ssa import *
P=Prog(sys.argv[1],sys.argv[2],sys.argv[3]); d=sys.argv[4]
for f in P.fn + sorted(P.mid):
    try:
        with open(f'{d}/{'m' if f in P.mid else ''}{f:05X}.txt','w') as o: Fn(P,f).run(lambda x: print(x,file=o))
    except Exception as e: print(f'{f:05X}',repr(e)[:200])
