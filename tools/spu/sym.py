"""A symbolic executor for translated SPU programs: runs a function of generated/spu/<program>_*.cpp with registers and memory that are names instead of numbers, and gives the exact formula of each result, in the order in which
the program does its operations. With the same order, and rounding toward zero, AVX2 gives the same bits: that is how wws24 was written anew (docs/spu-rewrite.md, card animation-native; made by a sub-agent, 2026-12-28).

    K2X_SPU=wws24 K2X_GENERATED=<checkout>/generated/spu K2X_LS=<local store of a job, 256 KB, from a tape>     then: from sym import Sym
It is a tool to work with, not finished: it knows the instructions that wws24 uses. The local store of a job holds data of the game: never into git."""
import glob, os, re, struct, sys
PROGRAM, D = os.environ.get('K2X_SPU', 'wws24'), os.environ.get('K2X_GENERATED', 'K2XPC-BTD-Collaboration/generated/spu')
INS={}
for f in sorted(glob.glob(os.path.join(D, PROGRAM + "_*.cpp"))):
    for l in open(f, encoding="utf-8"):
        m=re.search(r'// ([0-9a-f]{5}) ([a-z]\w*.*)$',l)
        if m:
            t=m[2].replace('$','').strip(); op=t.split()[0]; a=[x.strip() for x in t[len(op):].split(',')] if len(t)>len(op) else []
            INS[int(m[1],16)]=(op,a)
LS0=open(os.environ['K2X_LS'],'rb').read() if os.environ.get('K2X_LS') else bytes(1 << 18)
M32=0xffffffff
def s32(x): x&=M32; return x-(1<<32) if x>>31 else x
def i2f(x):
    if (x>>23&255)==0: return 0.0
    return struct.unpack('>f',struct.pack('>I',x))[0]
import math
class Sym:
    def __init__(s,regs,mem=None,rom=(0x4000,0x16210)):
        s.r={k:v for k,v in regs.items()}; s.mem=dict(mem or {}); s.rom=rom; s.nodes=[]; s.ids={}; s.stores=[]; s.names={}; s.reads={}
    def node(s,*k):
        if k in s.ids: return s.ids[k]
        n=('n',len(s.nodes)); s.nodes.append(k); s.ids[k]=n; return n
    def reg(s,n):
        n=int(n)
        if n not in s.r: s.r[n]=[s.node('reg',n,i) for i in range(4)]
        return s.r[n]
    # bytes
    def bts(s,v):
        o=[]
        for x in v:
            if isinstance(x,int): o+=[x>>24&255,x>>16&255,x>>8&255,x&255]
            else:
                k=s.nodes[x[1]]
                if k[0]=='bytes': o+=list(k[1])
                else: o+=[('b',x,i) for i in range(4)]
        return o
    def lanes(s,b):
        o=[]
        for i in range(0,16,4):
            q=b[i:i+4]
            if all(isinstance(x,int) for x in q): o.append(q[0]<<24|q[1]<<16|q[2]<<8|q[3])
            elif all(not isinstance(x,int) and x[1]==q[0][1] and x[2]==k for k,x in enumerate(q) ) if not isinstance(q[0],int) else False: o.append(q[0][1])
            else: o.append(s.node('bytes',tuple(q)))
        return o
    def load(s,a):
        a&=0x3fff0
        if a in s.mem: return s.mem[a]
        if s.rom[0]<=a<s.rom[1]: return list(struct.unpack('>4I',LS0[a:a+16]))
        v=[s.node('mem',a+4*i) for i in range(4)]; s.mem[a]=v; return v
    def store(s,a,v): a&=0x3fff0; s.mem[a]=v; s.stores.append((a,v))
    def L(s,name,*vs,**kw): # lanewise
        o=[]
        for q in zip(*vs):
            if name in F1 and all(isinstance(x,int) for x in q): o.append(F1[name](*q))
            elif name=='fi' and isinstance(q[1],tuple) and s.nodes[q[1][1]][:2]==('frest',q[0]): o.append(tof(1/ff(q[0])) if isinstance(q[0],int) and q[0] else s.node('recip',q[0]))
            elif name=='fi' and isinstance(q[1],tuple) and s.nodes[q[1][1]][:2]==('frsqest',q[0]): o.append(s.node('rsqrt',q[0]))
            elif name in('fm',) and 0 in q: o.append(0)
            elif name=='fma' and (q[0]==0 or q[1]==0): o.append(q[2])
            elif name=='fnms' and (q[0]==0 or q[1]==0): o.append(q[2])
            elif name=='selb':
                a,b,c=q
                if c==0: o.append(a)
                elif c==M32: o.append(b)
                elif a==b: o.append(a)
                else: o.append(s.node('sel',a,b,c))
            elif name=='and' and 0 in q: o.append(0)
            elif name=='and' and M32 in q: o.append(q[0] if q[1]==M32 else q[1])
            elif name=='or' and 0 in q: o.append(q[0] if q[1]==0 else q[1])
            else: o.append(s.node(name,*q))
        return o
    def run(s,pc,stop,maxn=100000,trace=False,branch=None,force=None):
        n=0
        while pc not in stop:
            n+=1
            if n>maxn: raise Exception('too long')
            op,a=INS[pc]; nx=pc+4; g=s.reg
            if force and pc in force: s.r[int(a[0])]=[force[pc]]*4; pc=nx; continue
            def imm(k): return int(a[k],0)
            def dst(v): s.r[int(a[0])]=v
            if op in('nop','lnop','hbrr','hbra','hbr','heqi','heq'): pass
            elif op in('lqd','stqd'):
                m=re.match(r'(-?\w+)\((\d+)\)',a[1]); b=g(m[2])[0]
                if not isinstance(b,int): raise Exception('sym addr at %x %s'%(pc,s.show(b)))
                ad=b+int(m[1],0)
                if op=='lqd': dst(s.load(ad))
                else: s.store(ad,g(a[0]))
            elif op in('lqx','stqx'):
                x,y=g(a[1])[0],g(a[2])[0]
                if not(isinstance(x,int) and isinstance(y,int)): raise Exception('sym addr at %x: %s + %s'%(pc,s.show(x),s.show(y)))
                if op=='lqx': dst(s.load(x+y))
                else: s.store(x+y,g(a[0]))
            elif op=='lqr': dst(s.load(imm(1)))
            elif op=='stqr': s.store(imm(1),g(a[0]))
            elif op=='ila': dst([imm(1)&M32]*4)
            elif op=='il': dst([s16(imm(1))&M32]*4)
            elif op=='ilhu': dst([(imm(1)&0xffff)<<16]*4)
            elif op=='ilh': dst([(imm(1)&0xffff)*0x10001]*4)
            elif op=='iohl': dst([x|(imm(1)&0xffff) for x in g(a[0])])
            elif op=='fsmbi':
                v=imm(1); dst(s.lanes([255 if v>>(15-i)&1 else 0 for i in range(16)]))
            elif op=='fsmb':
                v=g(a[1])[0]
                if not isinstance(v,int): raise Exception('fsmb sym')
                dst(s.lanes([255 if v>>(15-i)&1 else 0 for i in range(16)]))
            elif op in ('fsm','fsmh'):
                v=g(a[1])[0]
                if not isinstance(v,int): raise Exception('%s sym at %x'%(op,pc))
                dst([M32 if v>>(3-i)&1 else 0 for i in range(4)] if op=='fsm' else s.lanes(sum([[255,255] if v>>(7-i)&1 else [0,0] for i in range(8)],[])))
            elif op=='shufb':
                m=g(a[3]); x=s.bts(g(a[1]))+s.bts(g(a[2])); mb=s.bts(m); o=[]
                if any(not isinstance(z,int) for z in m):
                    pk=lambda K:s.lanes([0 if q&0xc0==0x80 else 255 if q&0xe0==0xc0 else 128 if q&0xe0==0xe0 else x[q&31] for q in s.bts([K,0,0,0])[:4]]+[0]*12)[0]
                    out=[]
                    for z in m:
                        if isinstance(z,int): out.append(pk(z)); continue
                        k=s.nodes[z[1]]
                        if k[0]=='sel' and isinstance(k[1],int) and isinstance(k[2],int): out.append(s.node('sel',pk(k[1]),pk(k[2]),k[3]))
                        else: raise Exception('sym mask at %x %s'%(pc,s.show(m)))
                    dst(out); pc=nx; continue
                for q in mb:
                    if not isinstance(q,int): raise Exception('sym mask at %x %s'%(pc,s.show(m)))
                    o.append(0 if q&0xc0==0x80 else 255 if q&0xe0==0xc0 else 128 if q&0xe0==0xe0 else x[q&31])
                dst(s.lanes(o))
            elif op=='selb': 
                A,B,C=g(a[1]),g(a[2]),g(a[3])
                if all(isinstance(x,int) for x in C):
                    ab,bb,cb=s.bts(A),s.bts(B),s.bts(C)
                    if all(x in(0,255) for x in cb): dst(s.lanes([bb[i] if cb[i] else ab[i] for i in range(16)]))
                    else: dst(s.L('selb',A,B,C))
                else: dst(s.L('selb',A,B,C))
            elif op in('rotqbyi','rotqby','shlqbyi','shlqby','rotqmbyi','rotqmby','rotqbybi','shlqbybi','rotqmbybi'):
                k=imm(2) if op.endswith('i') and not op.endswith('bi') else g(a[2])[0]
                if not isinstance(k,int): raise Exception('sym rot at %x: %s'%(pc,s.show(k)))
                if op.endswith('bybi'): k=(k>>3)
                b=s.bts(g(a[1]))
                if op.startswith('rotqm'): k=(-k)&31; o=[0]*min(k,16)+b[:max(0,16-k)]
                elif op.startswith('rot'): k&=15; o=b[k:]+b[:k]
                else: k&=31; o=b[min(k,16):]+[0]*min(k,16)
                dst(s.lanes(o))
            elif op=='rotqbii' or op=='shlqbii' or op=='rotqmbii':
                k=imm(2)
                if k==0: dst(g(a[1]))
                else:
                    v=g(a[1])
                    if not all(isinstance(x,int) for x in v): raise Exception('bits')
                    q=v[0]<<96|v[1]<<64|v[2]<<32|v[3]
                    if op=='rotqbii': q=(q<<k|q>>(128-k))&((1<<128)-1)
                    elif op=='shlqbii': q=q<<k&((1<<128)-1)
                    else: q>>=(-k)&7
                    dst([q>>96&M32,q>>64&M32,q>>32&M32,q&M32])
            elif op in('cwd','cbd','chd','cdd','cwx','cbx','chx','cdx'):
                if op[2]=='d':
                    m=re.match(r'(-?\w+)\((\d+)\)',a[1]) if '(' in a[1] else None
                    p=(int(m[1],0)+g(m[2])[0]) if m else g(a[1])[0]+imm(2)
                else: p=g(a[1])[0]+g(a[2])[0]
                p&=15; o=list(range(16,32))
                if op[1]=='w': p&=12; o[p:p+4]=[0,1,2,3]
                elif op[1]=='h': p&=14; o[p:p+2]=[2,3]
                elif op[1]=='b': o[p]=3
                else: p&=8; o[p:p+8]=list(range(8))
                dst(s.lanes(o))
            elif op in('br','brz','brnz','brhz','brhnz','biz','binz','bi','brsl','bisl','brasl','bihz','bihnz'):
                if op=='br': nx=int(a[0],0)
                elif op in('brsl',): dst([nx,0,0,0]); nx=int(a[1],0)
                elif op=='bi':
                    t=g(a[0])[0]
                    if not isinstance(t,int): raise Exception('sym bi at %x'%pc)
                    nx=t
                else:
                    v=g(a[0])[0]
                    if not isinstance(v,int):
                        if branch and pc in branch: t=branch[pc]
                        else: raise Exception('sym branch at %x: %s'%(pc,s.show(v)))
                    else:
                        if 'h' in op: v&=0xffff
                        t=(v==0)==(not 'nz' in op)
                    if t: nx=int(a[1],0) if op.startswith('br') else g(a[1])[0]
            elif op in('ai','andi','ori','xori','ceqi','cgti','clgti','sfi','shli','roti','rotmi','rotmai','mpyi','mpyui','ahi','ceqhi','cghi','shlhi','rothi','rothmi','rotmahi','andbi','orbi','ceqbi','cgtbi','clgtbi','sfhi','cgthi','clgthi','andhi','orhi','rothmi'):
                k=imm(2); f=F1.get(op); o=[]
                for x in g(a[1]):
                    if isinstance(x,int): o.append(f(x,k)&M32)
                    elif op in('ori','ai','shli','roti','rotmi','xori') and k&(0xffffffff if op!='rotmi' else 31)==0: o.append(x)
                    elif op=='andi' and k==0: o.append(0)
                    elif op=='andi' and k==-1: o.append(x)
                    else: o.append(s.node(op,x,k))
                dst(o)
            elif op in F1 or op in FS:
                vs=[g(x) if re.fullmatch(r'\d+',x) and not (op in('cflts','cfltu','csflt','cuflt') and i==1) else [int(x,0)]*4 for i,x in enumerate(a[1:])]
                dst(s.L(op,*vs))
            elif op in('xshw','xsbh','xswd','rdch','wrch','stopd','gbb','gbh','gb'): raise Exception('%s at %x'%(op,pc))
            else: raise Exception('unknown %s %s at %x'%(op,a,pc))
            if trace: print('%x %s %s -> %s'%(pc,op,a,[s.show(x) for x in s.r.get(int(a[0]),[])] if a and a[0].isdigit() else ''))
            pc=nx
        return pc
    def show(s,x,d=3):
        if isinstance(x,list): return '['+', '.join(s.show(y,d) for y in x)+']'
        if isinstance(x,int): return fmt(x)
        if x[0]=='b': return '%s.b%d'%(s.show(x[1],d),x[2])
        if x in s.names: return s.names[x]
        k=s.nodes[x[1]]
        if d==0: return 'n%d'%x[1]
        return k[0]+'('+','.join(s.show(y,d-1) if isinstance(y,tuple) and y and y[0] in('n','b') else '('+' '.join(s.show(z,d-1) if not isinstance(z,int) else str(z) for z in y)+')' if isinstance(y,tuple) else (fmt(y) if isinstance(y,int) and k[0] not in('mem','reg') else ('%x'%y if k[0]=='mem' else str(y))) for y in k[1:])+')'
    def dag(s,roots,names=None):
        s.names=dict(names or {}); use={}; order=[]
        def walk(x):
            if not isinstance(x,tuple) or x[0]=='b' and walk(x[1]) : return
            if x[0]=='b': return
            use[x]=use.get(x,0)+1
            if use[x]>1 or x in s.names: return
            for y in s.nodes[x[1]][1:]:
                if isinstance(y,tuple):
                    if y and y[0] in('n','b'): walk(y)
                    else:
                        for z in y: walk(z)
            order.append(x)
        roots=[(n+'.'+'xyzw'[i],y) for n,v in roots if isinstance(v,list) for i,y in enumerate(v)]+[(n,v) for n,v in roots if not isinstance(v,list)]
        for n,v in roots: walk(v)
        for x in order:
            k=s.nodes[x[1]]
            if k[0] in('mem','reg'): continue
            if use[x]>1: 
                t=s.show(x,50); nm='t%d'%len(s.names); print('  %s = %s'%(nm,t)); s.names[x]=nm
        for n,v in roots: print('%s = %s'%(n,s.show(v,50)))
def fmt(x):
    if -256<x<4096: return str(x)
    if 0x30000000<=x<0x50000000 or 0xb0000000<=x<0xd0000000: return '%.9gf'%i2f(x)
    return '0x%x'%(x&M32)
def b2(f): return lambda a,b:f(a,b)&M32
def rmi(a,k): k=(-k)&63; return 0 if k>31 else (a&M32)>>k
def rmai(a,k): k=(-k)&63; return (s32(a)>>min(k,31))&M32
def h(f): return lambda a,k:(f(a>>16&0xffff,k)&0xffff)<<16|(f(a&0xffff,k)&0xffff)
def by(f): return lambda a,k:sum((f(a>>q&255,k)&255)<<q for q in(24,16,8,0))
def s16(x): x&=0xffff; return x-65536 if x>>15 else x
F1={'a':b2(lambda a,b:a+b),'sf':b2(lambda a,b:b-a),'and':b2(lambda a,b:a&b),'or':b2(lambda a,b:a|b),'xor':b2(lambda a,b:a^b),'andc':b2(lambda a,b:a&~b),'nor':b2(lambda a,b:~(a|b)),'orc':b2(lambda a,b:a|~b),'nand':b2(lambda a,b:~(a&b)),
'ceq':lambda a,b:M32 if a==b else 0,'cgt':lambda a,b:M32 if s32(a)>s32(b) else 0,'clgt':lambda a,b:M32 if a>b else 0,
'ai':lambda a,k:a+k,'andi':lambda a,k:a&k,'ori':lambda a,k:a|k,'xori':lambda a,k:a^k,'ceqi':lambda a,k:M32 if a==(k&M32) else 0,'cgti':lambda a,k:M32 if s32(a)>k else 0,'clgti':lambda a,k:M32 if a>(k&M32) else 0,'sfi':lambda a,k:k-a,
'shli':lambda a,k:a<<(k&63),'roti':lambda a,k:(a<<(k&31)|a>>(32-(k&31))) if k&31 else a,'rotmi':rmi,'rotmai':rmai,'shl':b2(lambda a,b:a<<(b&63)),'rotm':rmi,'rotma':rmai,'rot':b2(lambda a,b:(a<<(b&31)|a>>(32-(b&31))) if b&31 else a),
'mpy':b2(lambda a,b:s16(a)*s16(b)),'mpyu':b2(lambda a,b:(a&0xffff)*(b&0xffff)),'mpyh':b2(lambda a,b:(a>>16)*(b&0xffff)<<16),'mpyi':lambda a,k:s16(a)*k,'mpyui':lambda a,k:(a&0xffff)*(k&0xffff),
'ahi':h(lambda x,k:x+k),'shlhi':h(lambda x,k:x<<(k&31)),'rothmi':h(lambda x,k:0 if (-k&31)>15 else x>>(-k&31)),'ceqhi':h(lambda x,k:0xffff if s16(x)==k else 0),'cgthi':h(lambda x,k:0xffff if s16(x)>k else 0),'clgthi':h(lambda x,k:0xffff if x>(k&0xffff) else 0),'andbi':by(lambda x,k:x&k),'orbi':by(lambda x,k:x|k),'ceqbi':by(lambda x,k:255 if x==(k&255) else 0),'andhi':h(lambda x,k:x&k),
'clz':lambda a:32-a.bit_length(),
'mpya':None}
F1={k:v for k,v in F1.items() if v}
def clz(a): return 32-a.bit_length()
from fractions import Fraction as Fr
def tof(x): # exact fraction -> single, toward zero
    if x==0: return 0
    sg=0x80000000 if x<0 else 0; x=abs(x); e=0
    import math
    e=x.numerator.bit_length()-x.denominator.bit_length()
    if Fr(2)**e>x: e-=1
    if e<-126: return 0
    m=int(x/Fr(2)**(e-23)); return sg|(e+127)<<23|(m&0x7fffff)
def ff(x):
    e=x>>23&255
    if e==0: return Fr(0)
    v=Fr((x&0x7fffff)|0x800000)*Fr(2)**(e-150); return -v if x>>31 else v
F1.update({'fa':lambda a,b:tof(ff(a)+ff(b)),'fs':lambda a,b:tof(ff(a)-ff(b)),'fm':lambda a,b:tof(ff(a)*ff(b)),'fma':lambda a,b,c:tof(ff(a)*ff(b)+ff(c)),'fms':lambda a,b,c:tof(ff(a)*ff(b)-ff(c)),'fnms':lambda a,b,c:tof(ff(c)-ff(a)*ff(b)),
'cuflt':lambda a,k:tof(Fr(a)/Fr(2)**(155-k)),'csflt':lambda a,k:tof(Fr(s32(a))/Fr(2)**(155-k)),'fi':lambda a,b:tof(1/ff(a)) if b==('rec',a) else None})
FS={'fa','fs','fm','fma','fms','fnms','frest','frsqest','fi','fcgt','fceq','fcmgt','fcmeq','cflts','cfltu','csflt','cuflt','cg','addx','bg','sfx','mpya','xsbh','xshw','fsm'}
CV=set()
F1['fcgt']=lambda a,b:M32 if i2f(a)>i2f(b) else 0
F1['fcmgt']=lambda a,b:M32 if abs(i2f(a))>abs(i2f(b)) else 0
