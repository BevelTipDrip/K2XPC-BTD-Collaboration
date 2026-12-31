# exclusive time of each program (nested spans taken off), nested or not, and the gaps' distribution; job manager by workload over a long stretch
import struct,sys,numpy as np,collections
sys.dont_write_bytecode=True; sys.path.insert(0,'tools'); import k2xjobs as J
T=J.T;K=J.KIND;f,a,b=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]);h=open(f,'rb');h.read(8);_,nn=struct.unpack('<II',h.read(8));h.read(8);names=[]
for _ in range(nn): k,=struct.unpack('<I',h.read(4));names.append(h.read(k).decode('utf-8','replace'))
e=np.memmap(f,T,'r',offset=h.tell());fr=np.array(e['frame']);e=np.array(e[(fr>=a)&(fr<b)])
job=e['kind']==K['JOB'];n=len(np.unique(e['frame'][job]));N=np.array(names)
E=e[np.isin(e['kind'],(K['JOB'],K['MODULE'],K['SPU_SLEEP'],K['SPU_SPIN'],K['WORKER_SLEEP'],K['WORKER_LOCK'],34))]
excl=collections.Counter();nest=collections.Counter();cnt=collections.Counter();wait=collections.Counter();mg=collections.Counter();thr=collections.defaultdict(float)
G=collections.defaultdict(list)
for th in np.unique(E['thread']):
    q=E[E['thread']==th];q=q[np.lexsort((-q['t1'].astype('i8'),q['t0']))];st=[]
    A=q['t0'].astype('i8').tolist();B=q['t1'].astype('i8').tolist();Kd=q['kind'].tolist();Nm=q['name'].tolist();Wl=(q['a']>>16).tolist();last=None
    for t0,t1,kd,nm,wl in zip(A,B,Kd,Nm,Wl):
        while st and st[-1][1]<=t0: st.pop()
        key=names[nm] if kd==25 else 'module %d'%wl if kd==26 else 'w%d'%kd
        d=t1-t0;excl[key]+=d;cnt[key]+=1
        if st:
            excl[st[-1][2]]-=d; nest[(st[-1][2] if not st[-1][2].startswith('module') else 'module',key)]+=d
        if kd==25:
            if last and st and last[2]==id(st[-1]): G[(last[0],key)].append(t0-last[1])
            last=(key,t1,id(st[-1]) if st else 0)
        st.append([t0,t1,key])
print('%d frames; exclusive ms a frame, runs'%n)
for k,v in sorted(excl.items(),key=lambda q:-q[1])[:48]: print('  %-20s %7.3f ms %8.1f'%(k,v/n/1e6,cnt[k]/n))
print('all modules %.2f'%(sum(v for k,v in excl.items() if k.startswith('module'))/n/1e6),'jobs %.2f'%(sum(v for k,v in excl.items() if not k.startswith('module') and not k.startswith('w2') and not k.startswith('w3'))/n/1e6))
print('nested:');[print('  %s in %s %.2f'%(k[1],k[0],v/n/1e6)) for k,v in sorted(nest.items(),key=lambda q:-q[1]) if k[0]!='module'][:0]
for k,v in sorted(nest.items(),key=lambda q:-q[1])[:60]:
    if k[0]!='module' and v/n>2e3: print('  %s in %s %.3f'%(k[1],k[0],v/n/1e6))
for k in (('wws27','wws27'),('wws02','wws02'),('wws04','wws04'),('wws01','wws01'),('wws23','wws23'),('wws05','wws05'),('wws00','wws00'),('wws24','wws24')):
    g=np.array(G[k])/1e3
    if len(g): print(k,'%.1f a frame, us 1/10/50/90/99 %%'%(len(g)/n),np.percentile(g,[1,10,50,90,99]).round(2),'mean %.2f'%g.mean())
