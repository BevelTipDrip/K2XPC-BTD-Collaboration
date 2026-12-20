# spustacks.py FILE [TOP]: where one SPU program spends its time (KZ_SPU_STACKS): the function it is in, and for runtime and Windows code the program's function that called it
import sys,subprocess,collections,json,os
L=open(sys.argv[1],errors='replace').read().split('\n'); top=int(sys.argv[2]) if len(sys.argv)>2 else 30
mods=[]; S=[]
for l in L[1:]:
    if l.startswith('module'): p=l.split(None,3); mods.append((int(p[1],16),int(p[2],16),p[3]))
    elif l.strip(): S.append([int(x,16) for x in l.split()])
def mod(a):
    for i,(b,n,p) in enumerate(mods):
        if b<=a<b+n: return i
    return -1
want=collections.defaultdict(set)
for s in S:
    for i,a in enumerate(s):
        m=mod(a); a2=a if i==0 else a-1
        if m in(0,1): want[m].add(a2-mods[m][0])
sym={}
for m,r in want.items():
    r=sorted(r); out=subprocess.run(['llvm-symbolizer','--obj='+mods[m][2],'--relative-address','--no-inlines','-C','--output-style=JSON'],input=''.join('0x%x\n'%x for x in r),capture_output=True,text=True).stdout
    for x,l in zip(r,out.strip().split('\n')):
        try: j=json.loads(l)['Symbol'][0]; sym[m,x]=(j['FunctionName'].split('(')[0],j.get('Line',0))
        except Exception: sym[m,x]=('?',0)
def name(a,i):
    m=mod(a)
    if m in(0,1): return sym[m,(a if i==0 else a-1)-mods[m][0]][0]
    return 'ntdll' if m==2 else 'windows'
leaf=collections.Counter(); owner=collections.Counter(); kind=collections.Counter(); via=collections.Counter()
for s in S:
    n=name(s[0],0); leaf[n]+=1; own=next((name(a,i) for i,a in enumerate(s) if mod(a)==0 and 'gen_' in name(a,i)),'?'); owner[own]+=1
    k='program' if 'gen_' in n else 'game module' if mod(s[0])==0 else 'runtime' if mod(s[0])==1 else 'windows'; kind[k]+=1
    if k!='program': via[n+'  <-  '+own.split('::')[-1]]+=1
N=len(S); print('%d samples, %s'%(N,L[0])); print('  '.join('%s %.0f%%'%(k,100*v/N) for k,v in kind.most_common()))
for t,c in (('in',leaf),('charged to the program\'s function',owner),('outside, called by',via)):
    print('--',t)
    for k,v in c.most_common(top): print('  %5.1f%%  %s'%(100*v/N,k[:120]))
