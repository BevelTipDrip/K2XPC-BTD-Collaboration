# PC runs: how even the present calls are, by the frame rate setting: fixed rates (no limiter at work), and 237 held by RTSS
import glob,json,re,os,numpy as np
ROW=np.dtype([('kind','<u4'),('frame','<u4'),('v','<u8',5)]); out=[]
for f in sorted(glob.glob('../captures/auto/*.pace'),key=os.path.getmtime):
    n=os.path.basename(f)[:-5]
    try: log=open('../captures/auto/%s.log'%n,encoding='utf-8',errors='replace').read(400000); j=json.load(open('../captures/auto/%s.json'%n))
    except (OSError,ValueError): continue
    m=re.search(r'port settings: \d+x\d+.*?, (-?\d+) fps',log); fps=int(m[1]) if m else None
    env={k:re.search(k+r'=([^,\s"\']+)',json.dumps(j)) for k in ('KZ_FPS','KZ_PRESENT_THREAD','KZ_EVEN_PACE','KZ_PRESENT_RESERVE')}; env={k:v[1].strip('"') for k,v in env.items() if v}
    if 'KZ_FPS' in env: fps=int(env['KZ_FPS'])
    raw=open(f,'rb').read(); r=np.frombuffer(raw[:len(raw)//ROW.itemsize*ROW.itemsize],ROW); p=r['v'][r['kind']==1].astype(np.int64)
    st=j.get('stretches') or []
    if not st and len(p)>2000: st=[{'view':'all','from':int(p[len(p)//2,3]),'to':int(p[-200,3])}]
    for s in st:
        a,b=s.get('from'),s.get('to')
        if a is None: continue
        m=(p[:,3]>a)&(p[:,3]<b); 
        if m.sum()<200: continue
        F=p[m,0]/1e6; C=p[m,3]/1e6; d=np.diff(C); g=np.diff(F); med=np.median(d); out.append((fps,n,s['view'],1000/d.mean(),med,(np.abs(d-med)>.25).mean()*100,(np.abs(d-med)>1).mean()*100,(np.abs(d-med)>2).mean()*100,np.percentile(np.abs(d-med),99),(np.abs(g-np.median(g))>1).mean()*100,env.get('KZ_PRESENT_THREAD','-')+env.get('KZ_PRESENT_RESERVE','')))
print('fps  run            view   avg    middle  | call off by >0.25 / >1 / >2 ms, 99 %        | game off by >1 ms | thread')
last=None; k=0
for o in sorted(out,key=lambda o:(o[0] if o[0] is not None else 99)):
    if o[0]!=last: last=o[0]; k=0
    k+=1
    if k<=(12 if o[0]!=-1 else 14) or o[1].startswith('pb-'): print('%3s  %-14s %-6s %6.1f %6.2f  | %5.1f %% %5.1f %% %5.1f %%  %5.2f ms            | %5.1f %%  | %s'%o)
