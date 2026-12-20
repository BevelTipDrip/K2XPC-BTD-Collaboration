# tl.py LOG: per frame averages of a KZ_TIMELINE=flip log: time in each SPU program, what the main thread waits for, queue waits, worker use.
import sys,re,collections
ev=[]
for l in open(sys.argv[1],errors='replace'):
    m=re.search(r'timeline\s*([\d.]+) ms\s+\(\+\s*-?[\d.]+\) (.{14}) (\w+) (\w+)',l)
    if m: ev.append((float(m[1]),m[2].strip(),int(m[3],16)&(0xffff if m[2][:3] in('wws','elf') else ~0),int(m[4],16)))
ev.sort(); fl=[e[0] for e in ev if e[1]=='flip']; n=len(fl)-1; a,b=fl[0],fl[-1]; ev=[e for e in ev if a<e[0]<=b]
print('%d frames, %.2f ms each'%(n,(b-a)/n))
P=collections.defaultdict(lambda:[0,0,0,set()]); W=collections.Counter(); M=collections.defaultdict(lambda:[0,0,0]); G=0
for t,w,x,y in ev:
    if w[:3] in('wws','elf') and x<32: p=P[w]; p[0]+=y/1e6; p[1]+=1; p[2]=max(p[2],y/1e6); p[3].add(x); W[x]+=y/1e6
    if w in('main call','main import'): k=(w,hex(x>>24),'%06X'%(x&0xffffff)); M[k][0]+=y/1e6; M[k][1]+=1; M[k][2]=max(M[k][2],y/1e6)
    if w=='gpu batch': G+=x/1e3 if x<60000 else 0
for w,p in sorted(P.items(),key=lambda q:-q[1][0])[:24]: print('%-8s %6.2f ms  x%-6.1f longest %.2f  on %s'%(w,p[0]/n,p[1]/n,p[2],sorted(p[3])))
print('all programs %.2f ms; workers busy:'%(sum(W.values())/n),' '.join('%d:%.0f%%'%(k,100*W[k]/(b-a)) for k in sorted(W)))
print('main waits %.2f ms'%(sum(m[0] for m in M.values())/n))
for k,m in sorted(M.items(),key=lambda q:-q[1][0])[:14]: print('  %-12s %-5s lr %s  %.2f ms x%.1f longest %.2f'%(*k,m[0]/n,m[1]/n,m[2]))
print('gpu %.2f ms'%(G/n))
q=collections.defaultdict(lambda:[0,0]); st=None
for t,w,x,y in ev:
    if w in('idle','wait for job','wait label'): st=(t,w,x)
    if w in('commands','job done','label held') and st: k=(st[1],'%X'%(st[2]&0xfffff)); q[k][0]+=t-st[0]; q[k][1]+=1; st=None
for k,v in sorted(q.items(),key=lambda q:-q[1][0])[:8]: print('queue %-13s %s %.2f ms x%.1f'%(*k,v[0]/n,v[1]/n))
