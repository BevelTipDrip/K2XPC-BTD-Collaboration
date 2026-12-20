import re,glob,struct,sys,bisect
s=''.join(open(f).read() for f in glob.glob('generated/ppu/*table*.cpp'))
F=sorted({int(x,16) for x in re.findall(r'sub_([0-9A-Fa-f]{8})',s)})
d=open('../BCES00081/USRDIR/EBOOT.elf','rb').read()
W=struct.unpack('>%dI'%((0xBBA45C-0x10200)//4),d[0x200:0x200+0xBBA45C-0x10200])
import capstone as C
md=C.Cs(C.CS_ARCH_PPC,C.CS_MODE_64|C.CS_MODE_BIG_ENDIAN)
fn=lambda a:F[bisect.bisect_right(F,a)-1]
if sys.argv[1]=='callers':
    t0=int(sys.argv[2],16)
    for i,w in enumerate(W):
        if w>>26==18 and not w&2:
            o=w&0x3fffffc;o-=(o&0x2000000)<<1
            if 0x10200+i*4+o==t0:print('%06X in %06X'%(0x10200+i*4,fn(0x10200+i*4)))
else:
    for a in sys.argv[2:]:
        a=fn(int(a,16));e=F[bisect.bisect_right(F,a)];print('=== %06X..%06X'%(a,e))
        for p in range(a,min(e,a+4*int(sys.argv[1])),4):
            w=W[(p-0x10200)//4];t=next(md.disasm(struct.pack('>I',w),p),None);print('%06X %08X %s'%(p,w,t.mnemonic+' '+t.op_str if t else '?'))
