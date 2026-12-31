# writes the two transforms as C++ from the module's own code
import re,sys
from flat import *
def ops(q,r):
    if q[0] in('fa','fs','fm'):
        a,b=r(q[1]),r(q[2])
        if q[0]=='fm' and '1.f' in (a,b): return a if b=='1.f' else b
        return '%s(%s, %s)'%({'fa':'plus','fs':'less','fm':'by'}[q[0]],a,b)
    if q[0]=='fma': return 'fma(%s, %s, %s)'%tuple(r(x) for x in q[1:])
    if q[0]=='fms': return 'fms(%s, %s, %s)'%tuple(r(x) for x in q[1:])
    if q[0]=='fnms': return 'fnms(%s, %s, %s)'%tuple(r(x) for x in q[1:])
    if q[0]=='xor' and q[2]==0x80000000: return 'neg(%s)'%r(q[1])
    raise Exception(q)
def pack(L,width=230):
    out=[];cur=''
    for l in L:
        if len(cur)+len(l)>width: out.append(cur+';'); cur=''
        cur+=(', ' if cur else 'const W ')+l
    if cur: out.append(cur+';')
    return out
def alias(L): # leave out what is only another name
    m={}; o=[]
    for l in L:
        n,e=l.split(' = ',1); e=re.sub(r'\bt\d+\b',lambda k:m.get(k[0],k[0]),e)
        if re.fullmatch(r't\d+',e): m[n]=e; continue
        o.append(n+' = '+e)
    return o,m
def long36():
    s=Flat('wws31',{'T':(0x20000,0x4000),'X':(0x18000,20),'P':(0x19000,20),'N':(0x1A000,20),'W':(0x1B000,40),'O':(0x1C000,0x300),'S':(0x1D000,0x400)})
    for r,a in ((3,0x20000),(4,0x18000),(5,0x19000),(6,0x1A000),(7,0x1B000),(8,0x1C000),(1,0x1D800),(0,0x3FFF0)): s.reg[r]=[a,0,0,0]
    s.run(0x68C0,0x3FFF0); out=[s.mem[0x1C000+0x80*t] for t in range(18)]; new=[s.mem[0x1A000+4*t] for t in range(18)]
    names=lambda n,k: {'X':'x[%d]','P':'p[%d]','W':'w[%d]'}.get(n,'?')%k if n!='T' else 'c[%d]'%(k-0x2d00//4)
    L,ref=s.code(out+new,names,ops,lit=lambda v:{0x3f800000:'1.f'}[v]); return L,[ref(x) for x in out],[ref(x) for x in new]
def short36():
    s=Flat('wws31',{'T':(0x20000,0x4000),'X':(0x18000,20),'P':(0x19000,20),'N':(0x1A000,20),'W':(0x1B000,40),'O':(0x1C000,0x300),'S':(0x1D000,0x400)})
    for r,a in ((3,0x20000),(4,0x18000),(5,0x19000),(6,0x1A000),(7,0x1B000),(8,0x1C000),(1,0x1D800),(0,0x3FFF0)): s.reg[r]=[a,0,0,0]
    s.run(0x57C8,0x3FFF0); out=[s.mem[0x1C000+0x80*t] for t in range(18)]; new=[s.mem[0x1A000+4*t] for t in range(18)]
    names=lambda n,k: {'X':'x[%d]','P':'p[%d]','W':'w[%d]'}.get(n,'?')%k if n!='T' else 'c[%d]'%(k-0x2d00//4)
    L,ref=s.code(out+new,names,ops,lit=lambda v:{0x3f800000:'1.f',0:'zero'}[v]); return L,[ref(x) for x in out],[ref(x) for x in new]
def dct32():
    s=Flat('wws31',{'T':(0x20000,0x4000),'X':(0x18000,40),'A':(0x19000,0x110),'B':(0x1A000,0x110),'S':(0x1D000,0x400)})
    for r,a in ((3,0x20000),(4,0x19000),(5,0x1A000),(6,0x18000),(1,0x1D800),(0,0x3FFF0)): s.reg[r]=[a,0,0,0]
    s.run(0x7788,0x3FFF0); names=lambda n,k: {'X':'x[%d]'}.get(n,'?')%k if n!='T' else 'c[%d]'%(k-0x1df0//4)
    a=[s.mem[0x19000+64*k] for k in range(17)]; b=[s.mem[0x1A000+64*k] for k in range(16)]
    L,ref=s.code(a+b,names,ops,lit=lambda v:{0x3f800000:'1.f'}[v]); return L,[ref(x) for x in a],[ref(x) for x in b]
def func(head,f,oa,ob):
    L,a,b=f(); L,m=alias(L); a=[m.get(x,x) for x in a]; b=[m.get(x,x) for x in b]
    r=[head+' {']+['    '+l for l in pack(L)]
    cur='    '+' '.join('%s = %s;'%(oa%k,x) for k,x in enumerate(a)); r.append(cur); r.append('    '+' '.join('%s = %s;'%(ob%k,x) for k,x in enumerate(b))); r.append('}'); return '\n'.join(r),len(L)
if __name__=='__main__':
    t=''
    for h,f,a,b in (('void eighteen(W* o, W* n, const W* x, const W* p, const W* c, const W* w)',long36,'o[%d]','n[%d]'),('void three_times_six(W* o, W* n, const W* x, const W* p, const W* c, const W* w)',short36,'o[%d]','n[%d]'),('void thirty_two(W* a, W* b, const W* x, const W* c)',dct32,'a[%d]','b[%d]')):
        s,n=func(h,f,a,b); t+=s+'\n'; print(h.split('(')[0],n)
    open('trans.inc','w',newline='\n').write(t)
