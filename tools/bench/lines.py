# lines.py SAMPLES THREAD [TOP]: the source lines one thread spends its time on (KZ_SAMPLE), with the function; and the same added up per function with everything inlined into it
import sys,subprocess,collections,json,os,linecache,bisect
path,want=sys.argv[1:3]; top=int(sys.argv[3]) if len(sys.argv)>3 else 60; mods=[];ids=set();S=collections.Counter()
L=open(path,errors='replace').read().split('\n')
for l in L:
    p=l.split(None,3)
    if p and p[0]=='module': mods.append((int(p[1],16),int(p[2],16),p[3].strip()))
    elif p and p[0]=='thread' and want in l: ids.add(p[1])
for l in L:
    p=l.split()
    if len(p)==2 and p[0] in ids: S[int(p[1],16)]+=1
mods.sort(); st=[m[0] for m in mods]; n=sum(S.values()); lines=collections.Counter(); text={}; W=collections.defaultdict(dict)
for r,c in S.items():
    i=bisect.bisect_right(st,r)-1; m=mods[i] if i>=0 and r<mods[i][0]+mods[i][1] else None
    b=os.path.basename(m[2]) if m else '?'
    if b.lower() in('kz2.exe','k2xpc.exe','k2xpc_game.dll'): W[m[2]][r-m[0]]=c
    else: lines[b]+=c
for mp,R in W.items():
    rv=sorted(R); o=subprocess.run(['llvm-symbolizer','--obj='+mp,'--relative-address','--inlines','-C','--output-style=JSON'],input=''.join('0x%x\n'%r for r in rv),capture_output=True,text=True).stdout
    for r,l in zip(rv,o.strip().split('\n')):
        fr=json.loads(l).get('Symbol') or [{}]
        ours=next((f for f in fr if 'runtime' in (f.get('FileName') or '').replace('\\','/') and 'Microsoft' not in f.get('FileName','')),fr[-1])
        f=ours.get('FileName') or '?'; k='%s:%d %s'%(os.path.basename(f),ours.get('Line') or 0,(ours.get('FunctionName') or '?')[:40]); lines[k]+=R[r]; text[k]=linecache.getline(f,ours.get('Line') or 0).strip()[:230]
for k,c in lines.most_common(top): print('%5.1f%%  %-62s %s'%(100*c/n,k,text.get(k,'')))
