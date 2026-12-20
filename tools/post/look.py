"""look.py NODE JOB OFFSET..: the formula of the output at these byte offsets of a job's output tile (first frame captured in build/runs/postcapL + ls)"""
import sys,glob,struct; sys.path.insert(0,'tools/post'); sys.path.insert(0,'tools/bench')
from spusym import *; from postcap import load
FILES=sorted(glob.glob('build/runs/ls/*')); CAP=None
def cap():
    global CAP
    if CAP is None: CAP=load('build/runs/postcapL/0.bin')
    return CAP
IDX=sorted(set(int(f.replace('\\','/').split('/')[-1][:2]) for f in FILES))
def job(node,k):
    f=[x for x in FILES if int(x.replace('\\','/').split('/')[-1][:2])==node][k]; d=open(f,'rb').read(); u=struct.unpack('>I',d[0x1350:0x1354])[0]&0x3ffff
    n=cap()['nodes'][IDX.index(node)] if node in IDX else None
    for ea,hi,b in n.jobs:
        if b[-32:]==d[u:u+32]: S=sets(b); return f,d,n,b,S,u
    b=n.jobs[0][2]; return f,d,n,b,sets(b),u
def trace(node,k,stop=6000000):
    f,d,n,b,S,u=job(node,k); w=struct.unpack('>8I',d[u:u+32])
    reg=[('S%d'%q,a,a+c*m) for q,(a,c,m) in S.items() if q>1]
    J=Job(f,reg,stop); J.sets=S; J.user=w; J.node=n; return J,f
if __name__=='__main__':
    node,k=int(sys.argv[1]),int(sys.argv[2]); J,f=trace(node,k)
    print(f,'user',' '.join('%08X'%x for x in J.user),'sets',{q:(hex(a),hex(c),m) for q,(a,c,m) in J.sets.items()}); print(J.count,'instructions; pixel-dependent branches',{hex(a):v for a,v in J.forks.items()},'rows written',len(J.puts),'first',[hex(x) for x in J.puts[0]] if J.puts else '', 'calls',len(J.calls))
    for o in sys.argv[3:]:
        row,x=o.split(',') if ',' in o else ('0',o); a=J.puts[int(row)][0]+int(x.split(':')[0]); sz=int(x.split(':')[1]) if ':' in x else 4; print('--- row %s byte %s'%(row,x)); print(J.show(a,sz))
