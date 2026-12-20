# mix.py SAMPLES: what kinds of host instructions the translated SPU code spends its time on, per program (KZ_SAMPLE). A sample lands on the instruction that waits, so read it as "time near such instructions".
import sys,subprocess,collections,os,re,json,bisect
mods=[];S=collections.Counter()
for l in open(sys.argv[1],errors='replace'):
    p=l.split(None,3)
    if not p: continue
    if p[0]=='module': mods.append((int(p[1],16),int(p[2],16),p[3].strip()))
    elif p[0]!='thread': S[int(p[1],16)]+=1
m=next(x for x in mods if os.path.basename(x[2]).lower()=='k2xpc_game.dll'); R={r-m[0]:c for r,c in S.items() if m[0]<=r<m[0]+m[1]}; rv=sorted(R)
o=subprocess.run(['llvm-symbolizer','--obj='+m[2],'--relative-address','--no-inlines','-C','--output-style=JSON'],input=''.join('0x%x\n'%r for r in rv),capture_output=True,text=True).stdout
fn={r:((json.loads(l).get('Symbol') or [{}])[0].get('FunctionName') or '') for r,l in zip(rv,o.strip().split('\n'))}
spu=[r for r in rv if 'kz::gen_' in fn[r]]; base=0x180000000; T={}
p=subprocess.Popen(['llvm-objdump','-d','--no-show-raw-insn','--x86-asm-syntax=intel','--start-address=0x%x'%(base+spu[0]),'--stop-address=0x%x'%(base+spu[-1]+16),m[2]],stdout=subprocess.PIPE,text=True); want=set(spu)
for l in p.stdout:
    i=l.find(':')
    if i>0:
        try: a=int(l[:i],16)-base
        except ValueError: continue
        if a in want: T[a]=l[i+1:].strip()
def kind(t):
    op=t.split()[0] if t else '?'; mem='ptr [' in t; rsp='[rsp' in t
    if op in('vpextrd','vmovd','vmovq','vextractps','vpextrb','vpextrw','vpextrq','vpinsrd'): return 'between vector and integer registers'
    if rsp and op.startswith(('vmov','mov')): return 'spills'
    if op=='vpshufb': return 'byte order (load, store)' if 'rip' in t else 'rotate by address' if mem else 'shuffles'
    if op.startswith(('vshuf','vperm','vpshuf','vpslldq','vpsrldq','vpalignr','vunpck','vpunpck','vbroadcast','vpbroadcast','vinsert','vblend','vpblend')): return 'shuffles'
    if op.startswith(('vfm','vfn','vadd','vsub','vmul','vdiv','vsqrt','vcmp','vmax','vmin','vcvt')): return 'float'
    if op.startswith('j') or op in('cmp','test','call','ret'): return 'branches, compares, calls'
    if op.startswith('v') and mem and op.startswith('vmov'): return 'loads and stores of local store'
    if op.startswith('v'): return 'integer vector'
    return 'integer'
tot=collections.Counter();per=collections.defaultdict(collections.Counter)
for r in spu: k=kind(T.get(r,'')); tot[k]+=R[r]; per[re.search(r'gen_(\w+)',fn[r])[1]][k]+=R[r]
n=sum(tot.values()); ks=[k for k,_ in tot.most_common()]; print('all %d samples: '%n+', '.join('%s %.0f%%'%(k,100*tot[k]/n) for k in ks))
for q,c in sorted(per.items(),key=lambda x:-sum(x[1].values()))[:14]: s=sum(c.values()); print('%-8s %5.1f%%  '%(q,100*s/n)+', '.join('%s %.0f%%'%(k.split(' (')[0][:22],100*c[k]/s) for k in ks if c[k]>.04*s))
