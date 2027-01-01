import struct,sys
def jobs(path,only):
    f=open(path,'rb'); assert f.read(8)==b'K2XTAPE1'; n,pg,hs,cs=struct.unpack('<4I',f.read(16)); base=f.tell(); f.seek(base+pg*4096)
    out=[]
    for i in range(n):
        h=f.read(hs); ctx=f.read(cs); end=f.read(cs); name=h[:16].split(b'\0')[0].decode(); b,t,r,bk=struct.unpack_from('<4I',h,16); rest=h[32:]
        # state then tape,page[64] at the end
        tape_n=struct.unpack_from('<I',h,hs-4*65)[0]; pages=struct.unpack_from('<64I',h,hs-256); tape=f.read(tape_n)
        if name==only: out.append((pages,tape,b,t,ctx,end))
    res=[]
    for pages,tape,b,t,ctx,end in out:
        ls=bytearray()
        for p in pages: f.seek(base+p*4096); ls+=f.read(4096)
        res.append((bytes(ls),tape,b,t,ctx,end))
    return res
def w(ls,a): return struct.unpack_from('>I',ls,a)[0]
def fl(ls,a): return struct.unpack_from('>f',ls,a)[0]
def buf(ls,k):
    e=w(ls,0xDF0+(w(ls,0x12E0)&3)*64+k*4); return (ls[0x11B0+(e&0xff)]*(e>>16&0xff)+(e>>24))<<10
import os; T=os.path.join(os.path.dirname(os.path.abspath(__file__)),*['..']*4,'captures','tapes','')
