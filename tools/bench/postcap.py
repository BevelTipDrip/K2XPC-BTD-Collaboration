# Reads captures of the post effects (KZ_POST_CAPTURE): load(path) -> {'mem': bytearray of LO.., 'nodes': [...]}
import struct
LO=0x219C0000
class Node: pass
def load(path):
    d=open(path,'rb').read(); i=0; nodes=[]; mem=None; cur=None
    def w():
        nonlocal i
        v=struct.unpack_from('<I',d,i)[0]; i+=4; return v
    while True:
        t=chr(w())
        if t=='E': break
        if t=='M':
            ea=w(); n=w(); b=d[i:i+n]; i+=n
            if mem is None: mem=bytearray(b)
            else: cur.out.append((ea,b))
        elif t=='H': flip,mask,cnt=w(),w(),w()
        elif t=='N': cur=Node(); cur.ea=w(); cur.raw=d[i:i+64]; i+=64; cur.jobs=[]; cur.bufs={}; cur.out=[]; nodes.append(cur)
        elif t=='J': n=w(); ea=w(); hi=w(); cur.jobs.append((ea,hi,d[i:i+n])); i+=n
        elif t=='B':
            ea=w(); n=w()
            if n and ea>0x10000-16: cur.bufs[ea]=d[i:i+n]; i+=n
            else: i+=4
        else: raise Exception((t,i))
    return dict(mem=mem,nodes=nodes,flip=flip,mask=mask,cnt=cnt)
def cmds(b): # (type, set, fields)
    r=[]
    for c in range(0,len(b)-7,8):
        v=struct.unpack_from('>Q',b,c)[0]; ty=v>>41&7; r.append((ty,v))
        if ty==5: return r,b[c+8:] if (c+8)%16==0 else b[c+16:]
    return r,b''
def images(mem_or_bytes): pass
