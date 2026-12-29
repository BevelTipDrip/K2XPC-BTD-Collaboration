import re,bisect,difflib
D="<workspace>/spu-work/animation/generated/spu/"
def load(x,n):
    INS={};F=[]
    for i in range(n):
        for l in open(D+'elf%s_0%d.cpp'%(x,i)):
            m=re.match(r'uint32_t f_([0-9a-f]+)\(',l)
            if m: F.append(int(m[1],16)); continue
            m=re.search(r'// ([0-9a-f]{5}) ([a-z]\w*.*)$',l)
            if m: INS[int(m[1],16)]=m[2].strip()
    F.sort(); A=sorted(INS); o={}
    for a in A:
        f=F[bisect.bisect_right(F,a)-1]; t=INS[a]; op=t.split()[0]
        if op in('hbrr','hbra','nop','lnop'): continue
        if op in('br','brz','brnz','brhz','brhnz','brsl'):
            q=t.split(','); T=int(q[-1].split()[-1],16); t=','.join(q[:-1])+(',%+x'%(T-f) if op!='brsl' and f<=T<f+0x3000 and op!='brsl' else ',X')
        if op in('lqr','stqr','lqa','stqa','ila'): t=re.sub(r',\s*\S+$',',K',t)
        o.setdefault(f,[]).append(t)
    return o
P={'06':load('06',3),'07':load('07',4),'08':load('08',4)}
if __name__=='__main__':
    import sys
    for a,b in(('06','08'),('07','08'),('06','07')):
        print('== elf%s against elf%s'%(a,b)); un=[]
        for f,s in P[a].items():
            best=max(((difflib.SequenceMatcher(None,s,t,False).ratio() if min(len(s),len(t))/max(len(s),len(t))>.6 else 0),g) for g,t in P[b].items())
            print('  %05x (%4d) %s %05x %.3f'%(f,len(s),'==' if best[0]==1 else '~ ',best[1],best[0]) if best[0]>.8 else '  %05x (%4d) -- %.2f %05x'%(f,len(s),best[0],best[1]))
