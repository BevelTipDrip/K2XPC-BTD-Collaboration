"""progruns.py FILE.waits FROM TO (from the kb folder): every SPU program in a stretch of frames: ms and runs a frame, the middle, the 90 % and the longest run, waits inside. Made 2026-12-31."""
import sys,struct,numpy as np; sys.path.insert(0,'tools'); import k2xjobs as J
T=J.T; f,a,b=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]); h=open(f,'rb'); h.read(8); _,nn=struct.unpack('<II',h.read(8)); h.read(8); names=[]
for _ in range(nn): k,=struct.unpack('<I',h.read(4)); names.append(h.read(k).decode('utf-8','replace'))
e=np.memmap(f,T,'r',offset=h.tell()); fr=np.array(e['frame']); e=np.array(e[(fr>=a)&(fr<b)]); K=J.KIND; ms=(e['t1'].astype(np.int64)-e['t0'].astype(np.int64))/1e3; job=e['kind']==K['JOB']; n=len(np.unique(e['frame'][job])); rest=np.isin(e['kind'],(K['SPU_SLEEP'],K['SPU_SPIN']))
jb=e[job]; w=ms[job].copy(); o=np.argsort(jb['t0'],kind='stable'); jb=jb[o]; w=w[o]; full=w.copy()
for th in np.unique(jb['thread']):
    i=np.where(jb['thread']==th)[0]; r=rest&(e['thread']==th); s0=e['t0'][r]; sm=ms[r]
    if len(s0): at=np.searchsorted(jb['t0'][i],s0,'right')-1; ok=(at>=0)&(s0<jb['t1'][i][np.maximum(at,0)]); np.subtract.at(w,i[at[ok]],sm[ok])
tot={}; print('%d frames with jobs'%n); rows=[]
for x in np.unique(jb['name']):
    m=jb['name']==x; q=np.sort(w[m]); s=q.sum(); rows.append((s/n/1000,names[x] if x<len(names) else str(x),m.sum()/n,np.median(q),np.percentile(q,90),q.max(),(full[m].sum()-s)/n/1000,s and q[q>=20].sum()/s,len(np.unique(jb['a'][m])),len(np.unique(jb['b'][m]))))
for r in sorted(rows,reverse=True)[:26]: print('%-22s %6.2f ms a frame, %6.1f runs, middle %7.1f us, 90 %% %7.1f, longest %8.1f; waits inside %5.2f ms; in runs over 20 us %3.0f %%'%(r[1][:22],r[0],r[2],r[3],r[4],r[5],r[6],100*r[7]))
