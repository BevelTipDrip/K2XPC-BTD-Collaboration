import os,sys,struct,glob,re,bisect;sys.path.insert(0,os.environ['TEMP'])
import dw
W=struct.unpack('>%dI'%((0xBBA45C-0x10200)//4),dw.d[0x200:0x200+0xBBA45C-0x10200])
s=''.join(open(f).read() for f in glob.glob('generated/ppu/*table*.cpp'));F=sorted({int(x,16) for x in re.findall(r'sub_([0-9A-Fa-f]{8})',s)});FS=set(F)
fn=lambda a:F[bisect.bisect_right(F,a)-1]
def ws(a,n):b=dw.rd(a,n*4);return struct.unpack('>%dI'%(len(b)//4),b)
def desc(x):
    b=dw.rd(x,8)
    if len(b)==8:
        p,t=struct.unpack('>II',b)
        if 0x10200<=p<0xBBA45C and not p&3 and 0xEB0000<=t<0xED0000:return p
def addrs(f):
    i=bisect.bisect_left(F,f);e=F[i+1] if i+1<len(F) else f+400;lis={};o=[]
    for a in range(f,e,4):
        w=W[(a-0x10200)//4];op=w>>26
        if op==15 and not w>>16&31:lis[w>>21&31]=(w&0xffff)<<16
        elif op==14 and (w>>16&31) in lis:
            lo=w&0xffff;lo-=65536*(lo>=32768);t=lis[w>>16&31]+lo;lis[w>>21&31]=t;o.append(t)
        elif op==18:
            q=w&0x3fffffc;q-=(q&0x2000000)<<1;o.append(('call',a+q))
    return o
def vts(f,d=3,seen=None):
    seen=seen if seen is not None else set();r=[]
    if f in seen or f not in FS:return r
    seen.add(f)
    for y in addrs(f):
        if isinstance(y,tuple):
            if d:r+=vts(y[1],d-1,seen)
        elif 0xF40000<=y<0x1000000 and sum(1 for x in ws(y,8) if desc(x))>=4:r.append(y)
    return r
def names(pat):
    R={}
    for v,o,f in dw.seg:
        for m in re.finditer(rb'[\x20-\x7e]{3,60}\0',dw.d[o:o+f]):
            t=m.group()[:-1].decode()
            if re.fullmatch(pat,t):R[v+m.start()]=t
    return R
def refs(S):
    for v,o,f in dw.seg:
        a=struct.unpack('>%dI'%(f//4),dw.d[o:o+f//4*4])
        for i,x in enumerate(a):
            if x in S:yield x,v+i*4
if __name__=='__main__':
    N=names(sys.argv[1])
    for x,r in refs(N):
        fs=[desc(q) for q in ws(r-0x20,32)];fs=[q for q in fs if q]
        if fs:
            v=[]
            for q in fs[:3]:v+=vts(q,2)
            print(N[x],'desc %X'%r,['%X'%q for q in fs[:4]],'vt',['%X'%q for q in dict.fromkeys(v)][:6])
