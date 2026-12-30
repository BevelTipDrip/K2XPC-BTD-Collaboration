# iweval.py pc|deck RUN..: pictures handed over (and, where recorded, shown) against their beat: how many off by over 0.5, 1 and 2 ms and by half a frame, 1 % and 0.1 % low, longest; flips too late for the beat; from the read of the input to the hand-over
import sys,re,json,os,numpy as np
R=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',(5,))]); B='../captures/'+('auto/' if sys.argv[1]=='pc' else 'deck/')
for n in sys.argv[2:]:
    try: J=json.load(open(B+n+'.json')); L=open(B+n+'.log',encoding='utf-8',errors='replace').read(); raw=open(B+n+'.pace','rb').read()
    except OSError as e: print(n,'missing'); continue
    r=np.frombuffer(raw[:len(raw)//48*48],R); ca=np.sort(r[r['kind']==1]['v'][:,3].astype(np.int64)); sh=np.sort(r[r['kind']==4]['v'][:,0].astype(np.int64))
    cam=np.array([int(x)*100 for x in re.findall(r'\] lat cam (\d+)',L)],np.int64); t=0; late=[]
    for m in re.finditer(r'lat (?:setflip|cam|flip) (\d+)|jit: (late), camera',L):
        if m[1]: t=int(m[1])*100
        else: late.append(t)
    late=np.array(late,np.int64)
    for z in J['stretches']:
        a,b=z['from']+3e8,z['to']; o=[]
        for w,x in (('handed',ca),('shown',sh)):
            q=x[(x>a)&(x<b)]; g=np.diff(q)/1e6
            if len(g)<60: continue
            T=np.median(g); d=np.abs(g-T); o.append('%s %5d off>.5 %4d >1 %4d >2 %4d >half %3d | 1%% %5.1f .1%% %5.1f longest %5.1f'%(w,len(g),(d>.5).sum(),(d>1).sum(),(d>2).sum(),(d>T/2).sum(),1000/np.percentile(g,99),1000/np.percentile(g,99.9),g.max()))
        c=cam[(cam>a)&(cam<b)]; c=c[np.r_[True,np.diff(c)>1.5e6]] if len(c) else c
        print('%-14s %-11s %s | late %d'%(n,z['view'],' || '.join(o),((late>a)&(late<b)).sum()))
