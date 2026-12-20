# spill.py SAMPLES: share of the time in translated SPU code that goes into moving registers to and from the context around calls (needs KZ_SPU_LINES and KZ_SAMPLE)
import sys,subprocess,collections,json,re
mods=[];S=[]
for l in open(sys.argv[1],errors='replace'):
    p=l.split(None,3)
    if p[0]=='module': mods.append((int(p[1],16),int(p[2],16),p[3].strip()))
    elif p[0]!='thread': S.append(int(p[1],16))
b,n,path=next(m for m in mods if m[2].lower().endswith('k2xpc_game.dll'))
c=collections.Counter(a-b for a in S if b<=a<b+n); r=sorted(c)
out=subprocess.run(['llvm-symbolizer','--obj='+path,'--relative-address','--no-inlines','-C','--output-style=JSON'],input=''.join('0x%x\n'%x for x in r),capture_output=True,text=True).stdout.strip().split('\n')
src={}; T=collections.Counter(); X=collections.Counter()
for x,l in zip(r,out):
    try: j=json.loads(l)['Symbol'][0]
    except Exception: continue
    m=re.search(r'gen_(\w+)::',j['FunctionName'] or '')
    if not m: continue
    f=j['FileName']; 
    if f not in src: src[f]=open(f,errors='ignore').read().split('\n')
    k=j['Line']; s=src[f][k-1] if 0<k<=len(src[f]) else ''
    T[m[1]]+=c[x]
    if s.startswith('E_') or s.count('c.r[')>=2 or 'uint32_t f_' in s: X[m[1]]+=c[x]
tot=sum(T.values()); print('all SPU code: %.0f%% of %d samples move registers'%(100*sum(X.values())/tot,tot))
for k,v in T.most_common(26): print('%-8s %5.1f%% of SPU time, of that %3.0f%% moving registers'%(k,100*v/tot,100*X[k]/v))
