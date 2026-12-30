# do the pictures handed over off the beat belong to frames whose input wait missed the beat?
import re,sys,json,numpy as np
B='../captures/'
for n in sys.argv[1:]:
    L=open(B+'auto/%s.log'%n,encoding='utf-8',errors='replace').read(); J=json.load(open(B+'auto/%s.json'%n))
    t=0; late=[]
    for m in re.finditer(r'lat (?:setflip|cam|flip) (\d+)|jit: (late), camera ([\d.]+)',L):
        if m[1]: t=int(m[1])*100
        else: late.append((t,float(m[3])))
    lt=np.array([x for x,_ in late],np.int64)
    R=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',(5,))]); raw=open(B+'auto/%s.pace'%n,'rb').read(); r=np.frombuffer(raw[:len(raw)//48*48],R); c=np.sort(r[r['kind']==1]['v'][:,3].astype(np.int64))
    for z in J['stretches']:
        a,b=z['from']+5e8,z['to']; q=c[(c>a)&(c<b)]; g=np.diff(q)/1e6; T=np.median(g); inl=lt[(lt>a)&(lt<b)]
        off=[i for i in range(len(g)) if abs(g[i]-T)>.5]; hit=sum(any((x>q[i+1]-45e6)&(x<q[i+1]) for x in inl) for i in off)
        print('%-8s %-9s %5d pictures | missed the beat %3d | handed over >0.5 ms off %3d, of these behind a missed beat within 45 ms: %d (by chance %.1f)'%(n,z['view'],len(q),len(inl),len(off),hit,len(off)*min(1,len(inl)*45/((b-a)/1e6))))
