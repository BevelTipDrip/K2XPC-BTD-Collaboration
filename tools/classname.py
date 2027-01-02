"""classname.py ADDR..: which class of the game a function belongs to, by the engine's own type records: the first function of a class's table of virtual functions returns its record, whose word at +52 is the name.
Prints CLASS+PLACE for each function that is in such a table (several classes: inherited), "-" for one that is not.  From kb/. Reads EBOOT.elf and generated/ppu, writes nothing. Made 2027-01-01."""
import collections, glob, re, struct, sys
b=open('../Game Files/BCUS98116-[Killzone2]/BCUS98116/USRDIR/EBOOT.elf','rb').read(); ph=struct.unpack('>Q',b[32:40])[0]; n=struct.unpack('>H',b[56:58])[0]; SEG=[]
for i in range(n):
    t,fl,off,va,pa,fs,ms,al=struct.unpack('>IIQQQQQQ',b[ph+i*56:ph+i*56+56])
    if t==1 and fs: SEG.append((va,va+fs,off,fl))
def u32(a):
    for lo,hi,o,f in SEG:
        if lo<=a<=hi-4: return struct.unpack('>I',b[o+a-lo:o+a-lo+4])[0]
    return None
def text(a):
    for lo,hi,o,f in SEG:
        if lo<=a<hi: e=b.find(b'\0',o+a-lo); s=b[o+a-lo:e]; return s.decode('latin1') if 2<len(s)<200 and all(32<=c<127 for c in s) else None
rec={}
for p in glob.glob('../K2XPC-BTD-Collaboration/generated/ppu/ppu_*.cpp'):
    t=open(p,errors='ignore').read()
    for m in re.finditer(r'^PPU_FUNC\((?:sub|orig)_([0-9A-F]{8})\) \{(.{0,420}?)^\}',t,re.M|re.S):
        k=re.findall(r'r\[3\] = \(s64\)(?:\(s32\))?(-?\d+);\s*(?://[^\n]*)?\n\s*(?:L\.)?r\[3\] = (?:L\.)?r\[3\] \+ \(s64\)(?:\(s32\))?(-?\d+);',m[2])
        if len(k)==1 and m[2].count('\n')<9:
            r=int(k[0][0])+int(k[0][1]); q=u32(r+52) if r>0 else None; nm=q and text(q)
            if nm and re.match(r'^[A-Za-z]\w+$',nm): rec[int(m[1],16)]=nm
print(len(rec),'type functions'); F=collections.defaultdict(list)
lo,hi=min(a for a,_,_,_ in SEG),0
W=[]
for a,z,o,f in SEG:
    for x in range(a,z-4,4): W.append((x,struct.unpack('>I',b[o+x-a:o+x-a+4])[0]))
w=dict(W)
for x,v in W:
    f=w.get(v)
    if f in rec and w.get(x-4,1)==0:
        i=0
        while i<160:
            g=w.get(w.get(x+4*i,0))
            if g is None or not 0x10000<g<0xE00000: break
            F[g].append((rec[f],4*i)); i+=1
for a in sys.argv[1:]: print(a, ' '.join('%s+%d' % t for t in F.get(int(a, 16), [])[:8]) or '-', '(%d)' % len(F.get(int(a, 16), [])))
