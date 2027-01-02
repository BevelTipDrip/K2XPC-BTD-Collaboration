"""k2xpasses.py PREFIX ROUTE_START_S FROM SECONDS: the card's time by pass over route "stress" from the files of KZ_GPU_PASSES=FROM;SECONDS;PREFIX: the mean, and how much more with the trigger held all the time than never (a line through the windows). ROUTE_START_S: the log's "route: 0.5 s" less 0.5. In kb. Made 2027-01-02."""
import sys,re,os,numpy as np
pre,start,frm,sec=sys.argv[1],float(sys.argv[2]),float(sys.argv[3]),float(sys.argv[4]); iv=[];x=None
for q in (l.split() for l in open('../captures/routes/stress.route')):
    if q[0]=='k' and int(q[2])==512:
        if int(q[3]) and x is None: x=float(q[1])
        elif not int(q[3]) and x is not None: iv.append((x,float(q[1]))); x=None
W=[];T=[];D=[]
for i in range(40):
    f=pre+('.%d'%i if i else '')
    if not os.path.exists(f): break
    a=frm+i*sec-start; b=a+sec
    if a<0 or b>62: continue
    L=open(f).read().splitlines(); tot=float(L[0].split()[2]); p={}; dr={}
    for l in L[1:]:
        m=re.match(r'\s*([\d.]+) ms\s+x([\d.]+)\s+(.*)',l); k=m[3]; d=re.match(r'([\d.]+) draws\s+(.*)',k); key=re.sub(r'[0-9A-F]{8}','*',d[2]) if d else k; p[key]=p.get(key,0)+float(m[1]); dr[key]=dr.get(key,0)+(float(d[1]) if d else 0)
    W.append(sum(max(0,min(b,y)-max(a,x)) for x,y in iv)/sec); T.append((tot,p)); D.append(dr)
W=np.array(W); tot=np.array([t for t,_ in T]); print('%d windows of %.0f s; card %.2f ms a frame (%.2f to %.2f); share of the time with the trigger held: %s'%(len(W),sec,tot.mean(),tot.min(),tot.max(),' '.join('%.0f%%'%(100*w) for w in W))); print('each window, ms:',' '.join('%.2f'%t for t in tot)); A=np.c_[np.ones(len(W)),W]
def fit(v): return np.linalg.lstsq(A,v,rcond=None)[0]
print('all: without %.2f ms, with the trigger held %+.2f (correlation %.2f)'%(*fit(tot),np.corrcoef(W,tot)[0,1])); keys=sorted({k for _,p in T for k in p},key=lambda k:-np.mean([p.get(k,0) for _,p in T]))
print('%8s %8s %8s %7s  pass'%('ms','draws','+firing','corr.'))
for k in keys[:22]:
    v=np.array([p.get(k,0) for _,p in T]); d=np.mean([q.get(k,0) for q in D]); print('%8.3f %8.0f %+8.3f %7.2f  %s'%(v.mean(),d,fit(v)[1],np.corrcoef(W,v)[0,1] if v.std() else 0,k[:90]))
