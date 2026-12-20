# fnof.py ADDR [FROM TO]: the recompiled PPU function that contains ADDR (its C++), and who calls it
import sys,glob,re
a=int(sys.argv[1],16); best=None
for p in sorted(glob.glob('generated/ppu/ppu_*.cpp')):
    t=open(p).read()
    for m in re.finditer(r'^PPU_FUNC\((?:sub|orig)_([0-9A-F]+)\) \{',t,re.M):
        v=int(m[1],16)
        if v<=a and (best is None or v>best[0]): best=(v,p,m.start())
v,p,i=best; t=open(p).read(); L=t[i:t.index('\n}\n',i)+2].split('\n')
print('// %s, %d lines'%(p,len(L)))
lo,hi=(int(sys.argv[2]),int(sys.argv[3])) if len(sys.argv)>3 else (0,10**9)
print('\n'.join(l.strip() for l in L[lo:hi]))
for q in sorted(glob.glob('generated/ppu/ppu_*.cpp')):
    cur=None
    for l in open(q):
        m=re.match(r'PPU_FUNC\((\w+)\)',l); cur=m[1] if m else cur
        if re.search(r'\b(?:sub|orig)_%08X\(ctx'%v,l) and cur and not cur.endswith('%08X'%v): print('// called from',cur,re.sub(r'\s+',' ',l.strip())[:60])
