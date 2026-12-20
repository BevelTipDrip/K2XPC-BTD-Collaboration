import sys,struct; sys.path.insert(0,'tools/post'); sys.path.insert(0,'tools/bench')
from postcap import load
MOD={0xD7FE00:'fuzzy',0xD69D00:'hblur',0xD6CE80:'vblur',0xD66000:'modulate',0xD5C580:'zero',0xD61F00:'upsample',0xD7AA80:'motion',0xD7D100:'dof',0xD60280:'downsample',0xD6FC00:'capture',0xD72E80:'integrate',0xD78F00:'vignette',0xD75780:'ilr',0xD5DF80:'grain',0xDA2C80:'?'}
def shape(w): return (w>>24,w>>16&255,w>>12&15,w>>8&15,w&255) # w,h,border x,border y,bytes
def parse(n):
    r=[]
    for ea,hi,b in n.jobs:
        o=dict(inp=[],par=None,mod=None); c=0
        while c+8<=len(b):
            v=struct.unpack_from('>Q',b,c)[0]; t=v>>41&7; c+=8
            if t==5: break
            if t==2:
                e=v&0xffffffff; s=v>>37&15; q=v>>50&0x3fff; lst=v>>46&1; inn=v>>47&1
                if s==0: o['mod']=MOD.get(e&0xfffff0,hex(e)) if e else o['mod']
                elif lst==0 and False: pass
                else: o['inp' if True else '']=o['inp']+[(s,e,v>>32)]
        o['user']=struct.unpack('>8I',b[-32:]); r.append(o)
    return r
if __name__=='__main__':
    C=load(sys.argv[1] if len(sys.argv)>1 else 'build/runs/postcapL/0.bin')
    for k,n in enumerate(C['nodes']):
        J=parse(n); u=J[0]['user']; s=[]
        for st,e,f in J[0]['inp']:
            if not e: continue
            if st==7: s.append('param %08X'%e); continue
            L=n.bufs.get(e&~15); rows=struct.unpack('>6I',L[:24]) if L else None; s.append('in%d %X rows %s'%(st,f,[hex(x) for x in rows] if rows else None))
        outs=[j['user'][7] for j in J]
        print(k,J[0]['mod'],'mask %X'%struct.unpack('>I',n.raw[40:44]),'flags %X'%u[0],'in %s %s out %s stride %X @%08X'%(shape(u[1]),shape(u[2]),shape(u[5]),u[6],min(outs)),'|',' | '.join(s))
