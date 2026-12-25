"""Where one SPU program spends its time, by block of its code: the label the hottest lines stand under, the function, and how much of it is in helpers (transfers) that the block calls.

    KZ_SPU_STACKS=47,15,wws01,out.txt      in the environment of a run of a build with line tables (KZ_SPU_LINES), then
    py -3.14 kb/tools/k2xhot.py out.txt wws01 20      needs llvm-symbolizer in the PATH

k2xwhere.py says what kind of work it is, this one where. A block whose time is in helpers is not worth translating better. Written 2026-12-25 (cards particle-vertex, spu-clear).
"""
if len(__import__('sys').argv) < 4:
    raise SystemExit(__doc__)
import sys,subprocess,collections,re,json,bisect
L=open(sys.argv[1],errors='replace').read().split('\n'); prog=sys.argv[2]
m=[l.split(None,3) for l in L[1:8] if l.startswith('module')]; mods=[(int(x[1],16),int(x[2],16),x[3]) for x in m]; b,n,p=mods[0]; c=collections.Counter(); tot=0; outside=collections.Counter()
for l in L[1:]:
    if not l or l.startswith('module'): continue
    tot+=1; a=[int(x,16) for x in l.split()]
    for i,x in enumerate(a[:10]):
        if b<=x<b+n: c[(x-b-(1 if i else 0),i>0)]+=1; break
r=sorted({k[0] for k in c}); o=subprocess.run(['llvm-symbolizer','--obj='+p,'--relative-address','-C','--output-style=JSON'],input=''.join('0x%x\n'%x for x in r),capture_output=True,text=True).stdout.strip().split('\n')
S={}
for x,l in zip(r,o):
    try: S[x]=json.loads(l)['Symbol'][-1]
    except Exception: pass
files={}; B=collections.Counter(); F=collections.Counter(); inb=collections.Counter()
for (x,sub),v in c.items():
    s=S.get(x); 
    if not s or 'gen_'+prog not in s['FunctionName']: outside[(s or {}).get('FunctionName','?')[:50]]+=v; continue
    f,k=s['FileName'],s['Line']; fn=re.search(r'f_[0-9a-f]{5}',s['FunctionName'])[0]; F[fn]+=v
    if f not in files: files[f]=open(f,encoding='utf-8',errors='replace').read().split('\n')
    T=files[f]; pc=None
    for q in range(min(k,len(T))-1,max(0,k-400),-1):
        z=re.match(r'\s*L_([0-9a-f]{5}):',T[q])
        if z: pc=z[1]; break
        if T[q].startswith('uint32_t f_'): pc=re.search(r'f_([0-9a-f]{5})',T[q])[1]; break
    B[(pc,fn)]+=v; inb[(pc,fn)]+=v if sub else 0
print(tot,'samples; in',prog,sum(B.values()),'(with the helpers it calls)'); acc=0
for (pc,fn),v in B.most_common(int(sys.argv[3])): acc+=v; print('  block %s in %s %5.1f %%  (sum %4.1f)%s'%(pc,fn,100*v/tot,100*acc/tot,'  helpers %.0f %%'%(100*inb[(pc,fn)]/v) if inb[(pc,fn)]*5>v else ''))
print('functions:',', '.join('%s %.1f'%(a,100*v/tot) for a,v in F.most_common(14))); print('elsewhere:',', '.join('%s %.1f'%(a,100*v/tot) for a,v in outside.most_common(8)))
