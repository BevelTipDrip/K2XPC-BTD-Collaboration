# straight code of an SPU module as formulas of single numbers: run with real addresses and named contents of memory
import sys,struct; sys.path.insert(0,'<workspace>/spu-work/sound/tools/spurecomp'); sys.dont_write_bytecode=True
from spu_isa import *
M=0xffffffff
def f32(w): return struct.unpack('>f',struct.pack('>I',w))[0]
class Flat:
    def __init__(s,img,regions,base=0): # regions: name -> (address, words). base: where the module lies
        s.img=open('<scratch>/agent-mix/%s.img'%img,'rb').read(); s.reg={}; s.mem={}; s.regions=regions; s.nodes=[]; s.ids={}; s.stored={}; s.base=base
    def node(s,*k):
        if k not in s.ids: s.ids[k]=('n',len(s.nodes)); s.nodes.append(k)
        return s.ids[k]
    def word(s,a):
        a&=0x3fffc
        if a in s.mem: return s.mem[a]
        for n,(b,c) in s.regions.items():
            if b<=a<b+c*4: v=s.node('in',n,(a-b)//4); s.mem[a]=v; return v
        if a<len(s.img): return struct.unpack_from('>I',s.img,a)[0]
        raise Exception('reads %05X'%a)
    def r(s,n):
        if n not in s.reg: s.reg[n]=[s.node('reg',n,k) for k in range(4)]
        return s.reg[n]
    def bytes(s,v):
        o=[]
        for x in v: o+=[x>>24&255,x>>16&255,x>>8&255,x&255] if isinstance(x,int) else [(x,k) for k in range(4)]
        return o
    def words(s,b):
        o=[]
        for i in range(0,16,4):
            q=b[i:i+4]
            if all(isinstance(x,int) for x in q): o.append(q[0]<<24|q[1]<<16|q[2]<<8|q[3])
            elif isinstance(q[0],tuple) and all(isinstance(x,tuple) and x[0]==q[0][0] and x[1]==k for k,x in enumerate(q)): o.append(q[0][0])
            else: o.append(s.node('mix',tuple(q)))
        return o
    def op2(s,n,a,b):
        o=[]
        for x,y in zip(a,b):
            if isinstance(x,int) and isinstance(y,int):
                o.append({'a':x+y,'sf':y-x,'and':x&y,'or':x|y,'xor':x^y,'andc':x&~y,'ceq':-1 if x==y else 0}[n]&M)
            else: o.append(s.node(n,x,y))
        return o
    def run(s,pc,end,trace=False):
        while pc!=end:
            w=struct.unpack_from('>I',s.img,pc)[0]; i=decode(w,pc); n=i.name; R=s.r; nx=pc+4
            if n in('nop','lnop') or n.startswith('hbr'): pc=nx; continue
            def I(v): return v if v<1<<(31) else v
            if n=='il': v=[(i.imm-0x10000 if i.imm>>15&1 else i.imm)&M]*4
            elif n=='ila': v=[i.imm]*4
            elif n=='ilhu': v=[i.imm<<16]*4
            elif n=='ilh': v=[i.imm<<16|i.imm]*4
            elif n=='iohl': v=[x|i.imm for x in R(i.rt)]
            elif n=='fsmbi': v=s.words([255*(i.imm>>15-k&1) for k in range(16)])
            elif n=='ai': v=[(x+i.imm)&M if isinstance(x,int) else s.node('ai',x,i.imm) for x in R(i.ra)]
            elif n=='andi': v=[x&i.imm&M for x in R(i.ra)]
            elif n=='ori': v=list(R(i.ra)) if i.imm==0 else [x|i.imm for x in R(i.ra)]
            elif n=='sfi': v=[(i.imm-x)&M for x in R(i.ra)]
            elif n=='shli': v=[x<<i.imm&M for x in R(i.ra)]
            elif n=='clgti': v=[M if x>i.imm else 0 for x in R(i.ra)]
            elif n in('a','sf','and','or','xor','andc','ceq'): v=s.op2(n,R(i.ra),R(i.rb))
            elif n in('fa','fs','fm'): v=[s.node(n,x,y) for x,y in zip(R(i.ra),R(i.rb))]
            elif n in('fma','fms','fnms'): v=[s.node(n,x,y,z) for x,y,z in zip(R(i.ra),R(i.rb),R(i.rc))]
            elif n in('lqd','lqx','lqa','lqr'):
                a=R(i.ra)[0]+i.imm*16 if n=='lqd' else R(i.ra)[0]+R(i.rb)[0] if n=='lqx' else absaddr(i) if n=='lqa' else pcrel(i)
                a&=0x3fff0; v=[s.word(a+4*k) for k in range(4)]
            elif n in('stqd','stqx'):
                a=(R(i.ra)[0]+(i.imm*16 if n=='stqd' else R(i.rb)[0]))&0x3fff0
                for k,x in enumerate(R(i.rt)): s.mem[a+4*k]=x; s.stored[a+4*k]=x
                pc=nx; continue
            elif n in('cwd','cdd','cwx'):
                a=(R(i.ra)[0]+(R(i.rb)[0] if n=='cwx' else i.imm if i.imm<64 else i.imm-128))&15; b=[16+k for k in range(16)]; c={'w':4,'d':8}[n[1]]; a&=~(c-1)
                for k in range(c): b[a+k]=(0 if c==8 else 0)+k if c==4 else k
                v=s.words(b)
            elif n=='shufb':
                m=s.bytes(R(i.rc)); x=s.bytes(R(i.ra))+s.bytes(R(i.rb)); v=s.words([x[k&31] if k<0x80 else 0 if k<0xc0 else 255 if k<0xe0 else 128 for k in m])
            elif n in('rotqby','rotqbyi','shlqbyi'):
                k=(R(i.rb)[0] if n=='rotqby' else i.imm)&15; b=s.bytes(R(i.ra)); v=s.words(b[k:]+(b[:k] if n!='shlqbyi' else [0]*k))
            elif n=='selb':
                v=[]
                for x,y,z in zip(R(i.ra),R(i.rb),R(i.rc)): v.append(y if z==M else x if z==0 else s.node('selb',x,y,z))
            elif n in('br',): pc=target(i); continue
            elif n in('brsl',): s.reg[i.rt]=[nx,0,0,0]; pc=target(i); continue
            elif n in('brz','brnz'): x=R(i.rt)[0]; assert isinstance(x,int),hex(pc); pc=target(i) if (x==0)==(n=='brz') else nx; continue
            elif n=='bi': pc=R(i.ra)[0]&0x3fffc; continue
            else: raise Exception('%05X %s'%(pc,text(i)))
            s.reg[i.rt]=v; pc=nx
    # what is needed for these results, as C++
    def code(s,outs,names,ops,ind='    ',lit=None):
        need={}; order=[]
        def go(x):
            if isinstance(x,int) or x[1] in need: return
            k=s.nodes[x[1]]; need[x[1]]=0
            for y in k[1:]:
                if isinstance(y,tuple) and y and y[0]=='n': go(y)
            order.append(x[1])
        for x in outs: go(x)
        nm={}; L=[]
        def ref(x):
            if isinstance(x,int): return (lit or (lambda v:'all(%s)'%fl(v)))(x)
            return nm[x[1]]
        for k in order:
            q=s.nodes[k]
            if q[0]=='in': nm[k]=names(q[1],q[2]); continue
            nm[k]='t%d'%len(L); L.append('%s = %s'%(nm[k],ops(q,ref)))
        return L,ref
def fl(v): return ('%.9g'%f32(v))+('f' if '.' in '%.9g'%f32(v) or 'e' in '%.9g'%f32(v) else '.f')
