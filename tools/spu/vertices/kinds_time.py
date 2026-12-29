import subprocess,sys,os,collections
sys.path.insert(0,r'<scratch>\particles\w01')
from stats import rows
S=os.path.dirname(os.path.abspath(__file__)); X=S+r'\build\svc\tapes\K2XPC.exe'
def per(tape,native,cold=False):
    env={k:v for k,v in os.environ.items() if not k.startswith('KZ_')}; env.update(KZ_NATIVE='0',KZ_ROUNDS='12',KZ_PER='1',KZ_GAME_MODULE=r'<workspace>\K2XPC-upstream\build\package\test-tapes\game\k2xpc_game.dll')
    if native: env.update(KZ_TAPE_NEAR='0',KZ_VERTICES_NATIVE='1')
    if cold: env['KZ_TAPE_COLD']='1'
    o=subprocess.run([X,'--play-tapes',r'<workspace>\captures\tapes\%s.tapes'%tape,'wws01'],env=env,capture_output=True,text=True).stdout
    return {int(l.split()[1]):(float(l.split()[2]),float(l.split()[3])) for l in o.split('\n') if l.startswith('per ')}
def kind(r):
    k=[]
    k.append('lit' if r['L'] else 'plain'); k.append('fan' if r['fan']==1 else 'square'); k.append('stretched' if r['CBC'] else 'turned')
    if int(r['q'][2],16)&0x200: k.append('way')
    if int(r['q'][2],16)&0x400: k.append('bytes')
    return ' '.join(k)
if __name__ != "__main__": raise SystemExit
T=collections.defaultdict(lambda:[0,0,[],[],[],[]])
for tape in ('level2','tasks'):
    a=[per(tape,False) for _ in range(3)]; b=[per(tape,True) for _ in range(3)]; R=[r for r in rows if r['tape']==tape]
    for i,r in enumerate(R):
        t=T[kind(r)]; t[0]+=1; t[1]+=r['cnt']
        if all(i in x for x in a+b):
            for q,(src,c) in enumerate(((a,0),(a,1),(b,0),(b,1))): t[2+q].append(min(x[i][c] for x in src))
print('%-34s %5s %9s | translated least/first | native least/first'%('kind','jobs','particles')); tot=[[],[],[],[]]
for k,t in sorted(T.items(),key=lambda x:-x[1][0]):
    m=[sum(x)/max(1,len(x)) for x in t[2:]]; print('%-34s %5d %9d | %7.2f %7.2f | %7.2f %7.2f'%(k,t[0],t[1],*m)); [tot[q].extend(t[2+q]) for q in range(4)]
print('all', ['%.2f'%(sum(x)/len(x)) for x in tot])
