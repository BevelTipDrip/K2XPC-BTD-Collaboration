# seq.py LOG [FIRST [COUNT]]: what happened in order, without the noise: main-thread waits (start..end), first starts of job programs, queue waits, labels, flips (KZ_TIMELINE)
import re,sys
ev=[]
for l in open(sys.argv[1],errors='replace'):
    m=re.search(r'timeline\s*([\d.]+) ms\s+\(\+\s*-?[\d.]+\) (.{14}) (\w+) (\w+)',l)
    if m: ev.append((float(m[1]),m[2].strip(),int(m[3],16)&(0xffff if m[2][:3] in('wws','elf') else ~0),int(m[4],16)))
ev.sort(); fl=[e[0] for e in ev if e[1]=='flip']; k=int(sys.argv[2]) if len(sys.argv)>2 else 5; n=int(sys.argv[3]) if len(sys.argv)>3 else 2; a,b=fl[k],fl[k+n]
out=[]; run={}; mw=None
def endrun(w):
    s,e,c,t,ws=run.pop(w); out.append((s,'      %-6s %.2f ms in %d jobs until %.3f on %d workers'%(w,t,c,e-a,len(ws))))
for t,w,x,y in ev:
    if t<a-1 or t>b: continue
    if w[:3] in('wws','elf'):
        s=t-y/1e6
        if w in run and s-run[w][1]>.5: endrun(w)
        if w in run: r=run[w]; r[1]=max(r[1],t); r[0]=min(r[0],s); r[2]+=1; r[3]+=y/1e6; r[4].add(x)
        else: run[w]=[s,t,1,y/1e6,{x}]
    elif w in('main call','main import'):
        k2=x&0xffffff
        if mw and mw[2]==k2 and t-y/1e6-mw[1]<.02: mw[1]=t
        else:
            if mw and mw[1]-mw[0]>.04: out.append((mw[0],'MAIN waits %.3f ms until %.3f at %06X'%(mw[1]-mw[0],mw[1]-a,mw[2])))
            mw=[t-y/1e6,t,k2]
    elif w in('flip','user command','user signal','copy starts','copy done','handler done','set aside','wait for job','job done','settle') or (w in('late label','release 6C') and x&0xfff in(0x4b0,0x490)): out.append((t,'== %s %X %X'%(w,x,y)))
for w in list(run): endrun(w)
out.sort(); print('\n'.join('%8.3f %s'%(t-a,s) for t,s in out if t>=a))
