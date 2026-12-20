# cyc.py LOG: one line of averages for the frame's coupled loops (KZ_TIMELINE): how long the queue really waits for post effects, post effect time, GPU idle time
import re,sys,numpy as np
ev=[]
for l in open(sys.argv[1],errors='replace'):
    m=re.search(r'timeline\s*([\d.]+) ms\s+\(\+\s*-?[\d.]+\) (.{14}) (\w+) (\w+)',l)
    if m: ev.append((float(m[1]),m[2].strip(),int(m[3],16)&(0xffff if m[2][:3] in('wws','elf') else ~0),int(m[4],16)))
ev.sort(); fl=[e[0] for e in ev if e[1]=='flip']; n=len(fl)-1
w=[];s=None;sets=0
for t,k,x,y in ev:
    if k=='settle': s=t; sets+=1
    if k=='job done' and s is not None: w.append(t-s); s=None
j=[];s=None
for t,k,x,y in ev:
    if k=='wait for job' and x&0xff==0xdc: s=t
    if k=='job done' and x&0xff==0xdc and s: j.append(t-s); s=None
sg=[e[0] for e in ev if e[1]=='user signal']; jd=[e[0] for e in ev if e[1]=='job done' and (e[2]&0xff)==0x4c or e[1]=='job done' and (e[2]&0xfff00)==0xa8400 or e[1]=='job done' and (e[2]>>8&0xff)in(0x84,0x82,0x86,0x88)]
post=[]; tail=[]
for a,b in zip(sg,sg[1:]):
    d=[x for x in jd if a<x<b]
    if d: post.append(d[-1]-a); tail.append(b-d[-1])
g=sorted((t-x/1e3,t) for t,k,x,y in ev if k=='gpu batch' and x<60000); busy=0; e=0
for a,b in g:
    a=max(a,e); 
    if b>a: busy+=b-a; e=b
print('frame %.2f ms | queue waits for post effects %.2f ms a frame (%d of %d frames), for job DC %.2f | user signal to post effects done %.2f, from there to the next signal %.2f | GPU busy %.2f ms'%((fl[-1]-fl[0])/n,sum(w)/n,len(w),n,sum(j)/n,np.mean(post) if post else 0,np.mean(tail) if tail else 0,busy/n))
