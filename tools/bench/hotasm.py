# hotasm.py SAMPLES FUNCTION [MIN%]: the machine code of one function in the game module with the share of its samples at each instruction (KZ_SAMPLE). Only stretches with samples are shown.
import sys,subprocess,collections,os,re,bisect
path,fn=sys.argv[1:3]; least=float(sys.argv[3]) if len(sys.argv)>3 else .4; mods=[]; S=collections.Counter()
for l in open(path,errors='replace'):
    p=l.split(None,3)
    if not p: continue
    if p[0]=='module': mods.append((int(p[1],16),int(p[2],16),p[3].strip()))
    elif p[0]!='thread': S[int(p[1],16)]+=1
m=next(x for x in mods if os.path.basename(x[2]).lower()=='k2xpc_game.dll')
mapf=m[2]; rvas=sorted(r-m[0] for r in S if m[0]<=r<m[0]+m[1])
o=subprocess.run(['llvm-symbolizer','--obj='+mapf,'--relative-address','--no-inlines','-C','--output-style=JSON'],input=''.join('0x%x\n'%r for r in rvas),capture_output=True,text=True).stdout
import json
hit=[r for r,l in zip(rvas,o.strip().split('\n')) if fn in ((json.loads(l).get('Symbol') or [{}])[0].get('FunctionName') or '')]
if not hit: print('no samples'); sys.exit()
base=int(re.search(r'ImageBase:\s*(0x[0-9A-Fa-f]+)',subprocess.run(['llvm-readobj','--file-headers',mapf],capture_output=True,text=True).stdout)[1],16)
d=subprocess.run(['llvm-objdump','-d','--no-show-raw-insn','--x86-asm-syntax=intel','--start-address=0x%x'%(base+hit[0]-200),'--stop-address=0x%x'%(base+hit[-1]+64),mapf],capture_output=True,text=True).stdout
I=[]
for l in d.split('\n'):
    q=re.match(r'\s*([0-9a-f]+):\s+(.*)',l)
    if q: I.append((int(q[1],16)-base,q[2]))
n=sum(S[r+m[0]] for r in hit); print(fn,n,'samples, %d bytes'%(hit[-1]-hit[0])); c=[100*S[a+m[0]]/n for a,_ in I]; show=[any(x>=least for x in c[max(0,i-6):i+7]) for i in range(len(I))]; gap=False
for i,(a,t) in enumerate(I):
    if show[i]: print('%6.2f  %x  %s'%(c[i],a,t) if c[i] else '        %x  %s'%(a,t)); gap=True
    elif gap: print('   ...'); gap=False
