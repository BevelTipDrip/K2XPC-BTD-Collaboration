"""Which of the memory that the task chain of a frame reads changes from frame to frame, and in which part of the frame.

    py -3.14 kb/tools/k2xchanges.py record <earlier .waits made with KZ_WAITS_TOUCH=1>     (starts the game by k2xauto: PC free only)
    py -3.14 kb/tools/k2xchanges.py read smoky|light

record: one automatic run with the footprint recorded, while this program reads the running game's memory from outside, 4 MB at a time,
1.5 s each, every 0.3 ms, and keeps which 64-byte lines changed (captures/auto/changes.pkl). The earlier file only names the regions (whole MB):
addresses differ from run to run. read: the changes of lines that at least half of this run's own recorded chains read from outside the
chain, by phase: chain start to its end, and from there to the next start. A line is seen for a share of the time only: rates are scaled,
a line that changes seldom can be missed. Written 2026-12-23 (cpu-one-frame-ahead). Needs numpy.
"""
import sys,os,ctypes,threading,time,re,subprocess,pickle,json,collections,numpy as np; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); sys.dont_write_bytecode=True
import k2xauto as A,k2xtouch as T,k2xjobs as K
OUT=os.path.join(A.OUT,'changes.pkl')
def lines(f):
    names,e=K.load(f); cs=T.chains(names,e); out=[]
    for c in cs:
        r=np.unique(np.concatenate([np.concatenate([np.arange(a>>6,((a+n-1)>>6)+1) for a,n in zip(*x[4]['read'])] or [np.empty(0,np.int64)]) for x in c])); w=[np.concatenate([np.arange(a>>6,((a+n-1)>>6)+1) for a,n in zip(*x[4]['write'])] or [np.empty(0,np.int64)]) for x in c]
        out.append(np.setdiff1d(r,np.unique(np.concatenate(w))))
    return out
def record(earlier):
    mbs=np.unique(np.concatenate(lines(earlier))>>14); print(len(mbs),'MB to watch')
    G=[mbs[i:i+4] for i in range(0,len(mbs),4)]
    k=ctypes.windll.kernel32; k.OpenProcess.restype=ctypes.c_void_p
    def th(): A.run('changes',{'KZ_ASIDE':'1','KZ_RAY_SPLIT':'32','KZ_LIGHTS_EARLY':'1','KZ_WAITS_TOUCH':'1'},max(24,3*len(G)),('smoky','light'),jobs=True)
    t=threading.Thread(target=th); t.start(); pid=None
    while not pid and t.is_alive():
        time.sleep(1); o=subprocess.run(['tasklist','/FI','IMAGENAME eq K2XPC.exe','/FO','CSV','/NH'],capture_output=True,text=True).stdout; m=re.search(r'"K2XPC.exe","(\d+)"',o,re.I); pid=int(m[1]) if m else None
    h=k.OpenProcess(0x0410,False,pid)
    class MBI(ctypes.Structure): _fields_=[('b',ctypes.c_void_p),('ab',ctypes.c_void_p),('ap',ctypes.c_uint32),('p',ctypes.c_uint16),('r',ctypes.c_size_t),('s',ctypes.c_uint32),('pr',ctypes.c_uint32),('ty',ctypes.c_uint32)]
    g=ctypes.c_size_t()
    def rd(ea,buf,off,n): return k.ReadProcessMemory(ctypes.c_void_p(h),ctypes.c_void_p(base+ea),ctypes.c_void_p(buf.ctypes.data+off),ctypes.c_size_t(n),ctypes.byref(g))
    time.sleep(5); base=None; a=0; m=MBI(); z=np.zeros(4,np.uint8)
    while k.VirtualQueryEx(ctypes.c_void_p(h),ctypes.c_void_p(a),ctypes.byref(m),ctypes.sizeof(m)):
        x=m.b or 0
        if m.s==0x1000 and m.r>=0x10000:
            base=x-0x10000
            if rd(0x10000,z,0,4) and z.tobytes()==b'\x7fELF': break
            base=None
        a=x+m.r
        if a>=1<<47: break
    print('guest memory found:',base is not None); time.sleep(28); out=[]; i=0
    while t.is_alive() and base:
        q=G[i%len(G)]; i+=1; bufs=[np.zeros(len(q)<<20,np.uint8) for _ in range(2)]; have=False; pt=0; end=time.perf_counter()+1.5; j=0
        while time.perf_counter()<end:
            b=bufs[j&1]; t0=time.perf_counter_ns(); ok=all([rd(int(x)<<20,b,r<<20,1<<20) for r,x in enumerate(q)]); t1=time.perf_counter_ns()
            if not ok:
                if not t.is_alive(): break
                time.sleep(.05); have=False; continue
            if have:
                d=np.flatnonzero((b.view(np.uint64)!=bufs[(j&1)^1].view(np.uint64)).view(np.uint64)); 
                out.append((pt,t1,((q[d>>14]<<14)+(d&0x3FFF)).astype(np.uint32)))
            have=True; pt=t0; j+=1
    t.join(); pickle.dump((G,out),open(OUT,'wb')); print(len(out),'samples, step p50 %.2f ms'%(np.median([b-a for a,b,_ in out])/2e6))
def read(view):
    r=json.load(open('%s/changes.json'%A.OUT)); st=[x for x in r['stretches'] if x['view']==view][0]; A0,A1=st['from'],st['to']
    names,e=K.load(os.path.join(A.WAITS,'auto-changes.waits')); k=K.KIND
    e=e[(e['t0']>=A0-20000000)&(e['t0']<=A1)&np.isin(e['kind'],[k['MAIN_WAIT'],k['JOB'],k['TOUCH'],k['TOUCH_RUN'],k['FLIP']])]; e=e[np.argsort(e['t0'],kind='stable')]
    cs=T.chains(names,e); U=[];W=[]
    ln=lambda p:np.unique(np.concatenate([np.arange(a>>6,((a+n-1)>>6)+1) for a,n in zip(*p)] or [np.empty(0,np.int64)]))
    for c in cs:
        w=np.unique(np.concatenate([ln(x[4]['write']) for x in c])); U.append(np.setdiff1d(np.unique(np.concatenate([ln(x[4]['read']) for x in c])),w)); W.append(w)
    u,n=np.unique(np.concatenate(U),return_counts=True); w=np.unique(np.concatenate(W)); u=u[n>=.5*len(cs)]; both=np.isin(u,w)
    print('==',view,len(cs),'chains recorded; lines read from outside in half of them or more: %d (%.0f KB, %d pages); of these written by some chain: %d'%(len(u),len(u)/16,len(np.unique(u>>6)),both.sum()))
    mw=e[e['kind']==k['MAIN_WAIT']]; print('main waits by place:',[(('%X'%a),int(c)) for a,c in zip(*np.unique(mw['a'],return_counts=True))][:8])
    site=max((a for a in np.unique(mw['a']) if a in (0x627CC,)),default=None); z=mw[mw['a']==site] if site else mw; z=z[(z['t1'].astype(np.int64)-z['t0'].astype(np.int64))>0]
    job=e[e['kind']==k['JOB']]; nm=np.array([names[int(x)] for x in job['name']]); s13=job['t0'][nm=='elf13'].astype(np.int64); s6=job['t1'][nm=='elf06'].astype(np.int64); s8=job['t1'][nm=='elf08'].astype(np.int64)
    ends=np.unique(np.r_[s6,s8]); ends=np.sort(ends); grp=np.r_[True,np.diff(s13)>2.5e6]; first=s13[grp]
    i=np.searchsorted(first,ends); ok=i>0; last={}; 
    for q,t in zip(i[ok]-1,ends[ok]): last[q]=max(last.get(q,0),t)
    F=[(first[q],last[q],first[q+1]) for q in sorted(last) if q+1<len(first) and first[q+1]-first[q]<15e6 and last[q]<first[q+1]]; F=np.array(F,np.int64)
    print(len(F),'frames with their jobs recorded: chain start to end p50 %.2f ms, end to the next start %.2f, frame %.2f'%tuple(np.median(x)/1e6 for x in (F[:,1]-F[:,0],F[:,2]-F[:,1],F[:,2]-F[:,0])))
    G,out=pickle.load(open(OUT,'rb')); out=[x for x in out if A0<=x[0] and x[1]<=A1]
    # phase of each sample: in the chain (0..1) or after it (1..2)
    got=np.zeros(20); tim=np.zeros(20); cnt=collections.Counter(); late=collections.Counter(); reg=collections.Counter(); regt=collections.Counter(); per=collections.defaultdict(float)
    gmb={int(m):gi for gi,q in enumerate(G) for m in q}; gt=np.zeros((len(G),20)); gl=np.zeros((len(G),20)); gp=np.zeros((len(G),20)); lineph=collections.defaultdict(list)
    for a,b,l in out:
        m=(a+b)//2; j=np.searchsorted(F[:,0],m,'right')-1
        if j<0 or m>=F[j,2]: continue
        s,c,x=F[j]; ph=int(10*(m-s)/(c-s)) if m<c else 10+int(10*(m-c)/(x-c)); ph=min(ph,19)
        gi=gmb[int(l[0])>>14] if len(l) else None
        h=l[np.isin(l,u)] if len(l) else l
        if gi is None: continue
        gt[gi,ph]+=1; gl[gi,ph]+=len(h); gp[gi,ph]+=len(np.unique(h>>6))
        for q in h.tolist(): lineph[q].append(ph)
    chain,alone=np.median(F[:,1]-F[:,0])/1e6,np.median(F[:,2]-F[:,1])/1e6; step=np.median([b-a for a,b,_ in out])/2e6
    rate=(gl/np.maximum(gt,1)).sum(0); print('lines of the chain\'s input that change, by phase (10 parts of the chain, 10 of the main thread alone), lines a frame:')
    fr=lambda ph:rate[ph]*((chain if ph<10 else alone)/10)/step
    print('  chain :',' '.join('%6.0f'%fr(p) for p in range(10)),' sum %.0f'%sum(fr(p) for p in range(10))); print('  alone :',' '.join('%6.0f'%fr(p) for p in range(10,20)),' sum %.0f'%sum(fr(p) for p in range(10,20)))
    print('different lines that ever changed: %d of %d; pages %d of %d'%(len(lineph),len(u),len({q>>6 for q in lineph}),len(np.unique(u>>6))))
    tot=(gl.sum(1)); print('by region:',' '.join('%s:%.0f%%'%('/'.join('%X'%x for x in G[i]),100*tot[i]/tot.sum()) for i in np.argsort(-tot)[:6]))
if __name__=='__main__':
    if len(sys.argv)!=3 or sys.argv[1] not in ('record','read'): sys.exit(__doc__)
    (record if sys.argv[1]=='record' else read)(sys.argv[2])
