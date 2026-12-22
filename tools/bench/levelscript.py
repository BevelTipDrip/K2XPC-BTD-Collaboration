# levelscript.py LEVEL [FUNCTION-REGEX ..]: reads a campaign level's script (compiled Lua 5.1 with 32-bit numbers) out of the player's disc copy and prints the functions that match as rough
# pseudo code; without a regex, their names. LEVEL: visari_palace, salamun_bridge .. Start with "SM_MainFlow_.*": each mission is a set of state machines, OnEnter_N acts and Advance_FROM_TO_ID says
# what it waits for. Only reads. "unless X goto-next" / "if A == B then skip" jump over the line that follows. The opcodes after 9 are one higher than in plain Lua 5.1 (fix()).
import struct,zlib,sys,re,os
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..'))
f=open("../Killzone 2  BCES00081/PS3_GAME/USRDIR/data_ps3.psarc",'rb'); magic,ver,comp,toclen,entsz,nent,bsz,flags=struct.unpack('>4sI4sIIIII',f.read(32))
toc=f.read(toclen-32); E=[]
for i in range(nent):
    e=toc[i*entsz:(i+1)*entsz]; E.append((struct.unpack('>I',e[16:20])[0],int.from_bytes(e[20:25],'big'),int.from_bytes(e[25:30],'big')))
nb=(toclen-32-nent*entsz)//2; Z=struct.unpack('>%dH'%nb,toc[nent*entsz:nent*entsz+nb*2])
def read(i):
    idx,size,off=E[i]; out=bytearray(); f.seek(off); b=idx
    while len(out)<size:
        z=Z[b] or bsz; d=f.read(z)
        try: out+=zlib.decompress(d)
        except Exception: out+=d
        b+=1
    return bytes(out[:size])
names=read(0).decode(errors='replace').split('\n')
want='optimized.%s_optimized.core'%sys.argv[1].lower()
d=read(next(k+1 for k,n in enumerate(names) if n.lower().endswith(want))); h=d[d.index(b'\x1bLua'):]; NS=h[10]
class Rd:
    p=12
    def u8(s): s.p+=1; return h[s.p-1]
    def i(s): s.p+=4; return struct.unpack('>I',h[s.p-4:s.p])[0]
    def st(s):
        n=s.i(); s.p+=n; return h[s.p-n:s.p-1].decode('latin1') if n else None
    def num(s): s.p+=NS; return struct.unpack('>f' if NS==4 else '>d',h[s.p-NS:s.p])[0]
def fn(r):
    o={}; r.st(); o['line']=r.i(); r.i(); o['nup'],o['np'],_,_=r.u8(),r.u8(),r.u8(),r.u8(); n=r.i(); o['code']=struct.unpack('>%dI'%n,h[r.p:r.p+4*n]); r.p+=4*n; k=[]
    for _ in range(r.i()): t=r.u8(); k.append(None if t==0 else bool(r.u8()) if t==1 else r.num() if t==3 else r.st())
    o['k']=k; o['p']=[fn(r) for _ in range(r.i())]; n=r.i(); r.p+=4*n
    for _ in range(r.i()): r.st(); r.i(); r.i()
    for _ in range(r.i()): r.st()
    return o
m=fn(Rd())
OPS='MOVE LOADK LOADBOOL LOADNIL GETUPVAL GETGLOBAL GETTABLE SETGLOBAL SETUPVAL SETTABLE NEWTABLE SELF ADD SUB MUL DIV MOD POW UNM NOT LEN CONCAT JMP EQ LT LE TEST TESTSET CALL TAILCALL RETURN FORLOOP FORPREP TFORLOOP SETLIST CLOSE CLOSURE VARARG'.split()
def fix(f):
    f['code']=[(w&~63)|((w&63)-(1 if w&63>9 else 0)) for w in f['code']]
    for p in f['p']: fix(p)
fix(m)
def lit(x): return '"%s"'%x if isinstance(x,str) else 'nil' if x is None else str(x).lower() if isinstance(x,bool) else ('%g'%x)
def dis(f):
    """pseudo source: registers are written out where they are simple"""
    R={}; out=[]; k=f['k']; c=f['code']; tgt=set()
    for i,w in enumerate(c):
        op=w&63; sbx=(w>>14)-131071
        if op in(22,31,32): tgt.add(i+1+sbx)
    g=lambda r:R.get(r,'r%d'%r); rk=lambda x: lit(k[x-256]) if x>=256 else g(x)
    i=0
    while i<len(c):
        w=c[i]; op=w&63; A=w>>6&255; C=w>>14&511; B=w>>23&511; bx=w>>14; sbx=bx-131071; o=OPS[op]
        if i in tgt: out.append('  L%d:'%i); 
        def e(s): out.append('    %s'%s)
        if o=='MOVE': R[A]=g(B)
        elif o=='LOADK': R[A]=lit(k[bx])
        elif o=='LOADBOOL': R[A]='true' if B else 'false'; C and e('skip -> r%d=%s'%(A,R[A]))
        elif o=='LOADNIL':
            for r in range(A,B+1): R[r]='nil'
        elif o=='GETUPVAL': R[A]='up%d'%B
        elif o=='GETGLOBAL': R[A]=k[bx]
        elif o=='GETTABLE': x=rk(C); R[A]=g(B)+('.'+x[1:-1] if x[0]=='"' else '[%s]'%x)
        elif o=='SETGLOBAL': e('%s = %s'%(k[bx],g(A)))
        elif o=='SETUPVAL': e('up%d = %s'%(B,g(A)))
        elif o=='SETTABLE': x=rk(B); e('%s%s = %s'%(g(A),'.'+x[1:-1] if x[0]=='"' else '[%s]'%x,rk(C)))
        elif o=='NEWTABLE': R[A]='{}' if not(B or C) else 't%d'%i; (B or C) and e('t%d = {}'%i)
        elif o=='SELF': R[A+1]=g(B); R[A]=g(B)+':'+rk(C)[1:-1]
        elif 12<=op<=17: R[A]='(%s %s %s)'%(rk(B),'+-*/%^'[op-12],rk(C))
        elif o in('UNM','NOT','LEN'): R[A]={'UNM':'-','NOT':'not ','LEN':'#'}[o]+g(B)
        elif o=='CONCAT': R[A]='..'.join(g(r) for r in range(B,C+1))
        elif o=='JMP': e('goto L%d'%(i+1+sbx))
        elif o in('EQ','LT','LE'): e('if %s(%s %s %s) then skip'%('' if A==0 else 'not ',rk(B),{'EQ':'==','LT':'<','LE':'<='}[o],rk(C)))
        elif o=='TEST': e('if %s%s then skip'%('' if C==0 else 'not ',g(A))) if False else e('unless %s%s goto-next'%('' if C else 'not ',g(A)))
        elif o=='TESTSET': e('r%d = %s if %s%s'%(A,g(B),'' if C else 'not ',g(B))); R.pop(A,None)
        elif o in('CALL','TAILCALL'):
            n=B-1; a=[g(r) for r in range(A+1,A+1+n)] if B else ['...']; fnm=g(A)
            if ':' in fnm and a and fnm.startswith(a[0]+':'): a=a[1:]
            s='%s(%s)'%(fnm,', '.join(a))
            if o=='TAILCALL': e('return '+s)
            elif C==1: e(s)
            else:
                e('v%d = %s'%(i,s)); R[A]='v%d'%i
                for q in range(1,(C or 2)-1): R[A+q]='v%d_%d'%(i,q)
        elif o=='RETURN':
            if i<len(c)-1 or B!=1: e('return '+', '.join(g(r) for r in range(A,A+B-1)) if B else 'return ...')
        elif o=='FORLOOP' : e('forloop r%d'%A)
        elif o=='FORPREP': e('for r%d = %s, %s, %s'%(A+3,g(A),g(A+1),g(A+2))); R.pop(A+3,None)
        elif o=='TFORLOOP': e('for r%d,r%d in %s'%(A+3,A+4,g(A))); R.pop(A+3,None); R.pop(A+4,None)
        elif o=='SETLIST': e('%s << [%s]'%(g(A),', '.join(g(r) for r in range(A+1,A+B+1))))
        elif o=='CLOSURE': R[A]='fn%d'%bx; n=f['p'][bx]['nup']; i+=n
        i+=1
    return out
names_={}
def name(f): # which global gets which closure
    k=f['k']; c=f['code']; last={}; r={}
    for i,w in enumerate(c):
        op=w&63; A=w>>6&255; bx=w>>14
        if op==36: last[A]=bx
        elif op==7 and A in last: r[last.pop(A)]=k[bx]
    return r
def walk(f):
    n=name(f)
    for i,p in enumerate(f['p']): names_.setdefault(n.get(i,'?'),[]).append(p); walk(p)
walk(m)
for a in sys.argv[2:] or ['']:
    for n in names_:
        if not a: print(n)
        elif re.fullmatch(a,n):
            for f_ in names_[n]: print('function %s(np %d) line %d'%(n,f_['np'],f_['line'])); print('\n'.join(dis(f_)))
