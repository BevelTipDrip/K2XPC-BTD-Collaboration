# xr.py ADDR...: code that builds each address (lis/addi), and data words that hold it
import struct,sys,bisect
d=open('../BCES00081/USRDIR/EBOOT.elf','rb').read()
ph=struct.unpack('>Q',d[32:40])[0];seg=[]
for i in range(struct.unpack('>H',d[56:58])[0]):
    p=d[ph+i*56:ph+i*56+56];t=struct.unpack('>I',p[:4])[0];o,v=struct.unpack('>QQ',p[8:24]);f=struct.unpack('>Q',p[32:40])[0]
    if t==1:seg.append((v,o,f))
W=struct.unpack('>%dI'%((0xBBA45C-0x10200)//4),d[0x200:0x200+0xBBA45C-0x10200])
import re
want={int(a,16) for a in sys.argv[1:]};lis={}
hit={w:[] for w in want}
for i,w in enumerate(W):
    op=w>>26;a=0x10200+i*4
    if w&0xffffffff==0x4E800020:lis={};continue
    if op==15 and (w>>16&31)==0: lis[w>>21&31]=(w&0xffff)<<16
    elif op==14 or 32<=op<=55:
        ra=w>>16&31
        if ra in lis:
            lo=w&0xffff;lo-=0x10000 if lo>=0x8000 else 0
            t=(lis[ra]+lo)&0xffffffff
            if t in hit:hit[t].append('%X:%s'%(a,{14:'addi',32:'lwz',36:'stw',34:'lbz',38:'stb',48:'lfs',52:'stfs'}.get(op,op)))
            if op==14:lis[w>>21&31]=t
    elif op==24:
        ra=w>>21&31
        if ra in lis:
            t=lis[ra]|w&0xffff
            if t in hit:hit[t].append('%X:ori'%a)
for t in sorted(hit):
    b=struct.pack('>I',t);data=[]
    for v,o,f in seg:
        k=d.find(b,o,o+f)
        while k>=0 and len(data)<12:data.append('%X'%(v+k-o));k=d.find(b,k+1,o+f)
    print('%X code %s data %s'%(t,hit[t][:14],data))
