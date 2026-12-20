# dw.py ADDR COUNT: data words with strings, function descriptors marked
import struct,sys
d=open('../BCES00081/USRDIR/EBOOT.elf','rb').read()
ph=struct.unpack('>Q',d[32:40])[0];seg=[]
for i in range(struct.unpack('>H',d[56:58])[0]):
    p=d[ph+i*56:ph+i*56+56];t=struct.unpack('>I',p[:4])[0];o,v=struct.unpack('>QQ',p[8:24]);f=struct.unpack('>Q',p[32:40])[0]
    if t==1:seg.append((v,o,f))
def rd(a,k):
    for v,o,f in seg:
        if v<=a<v+f:return d[o+a-v:o+a-v+k]
    return b''
def desc(w):
    b=rd(w,8)
    if len(b)==8:
        x,y=struct.unpack('>II',b)
        if 0x10200<=x<0xBBA45C and y in(0xEB2958,0xEBA958) or (0x10200<=x<0xBBA45C and 0xEB0000<=y<0xED0000 and not x&3):return '-> fn %X'%x
        s=rd(w,60).split(b'\0')[0]
        if len(s)>2 and all(32<=c<127 for c in s):return '"%s"'%s.decode()
    return ''
if __name__=='__main__':
    a,n=int(sys.argv[1],16),int(sys.argv[2])
    for k in range(n):
        w=struct.unpack('>I',rd(a+k*4,4))[0];print('%X: %08X %s'%(a+k*4,w,desc(w)))
