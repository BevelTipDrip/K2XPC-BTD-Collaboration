# kinds.py EXE[:KZ_..] ..: time by kind of run, the least of N plays; warm least / first of a play
import subprocess,sys,os,re
S='<scratch>/visibility/exe/'; T='<workspace>/captures/tapes/tasks.tapes'
base={k:v for k,v in os.environ.items() if not k.startswith(('KZ_','TAPE_'))}; base.update(KZ_NATIVE='0',KZ_GAME_MODULE='<workspace>/K2XPC-upstream/build/package/test-tapes/game/k2xpc_game.dll',KZ_ROUNDS='12',KZ_TAPE_NEAR='0',TAPE_TIMES='1')
pic=[0,8,10,12,15,16,17,25,27,29,30,31,38,39]; sun=[5,7,13,19,20,24,26,28,32]; lamp=[i for i in range(40) if i not in pic+sun]
names=[a for a in sys.argv[1:] if not a.isdigit()]; n=int(next((a for a in sys.argv[1:] if a.isdigit()),'5')); R={}
for i in range(n):
    for x in names:
        exe,_,more=x.partition(':'); env=dict(base,**dict(e.split('=') for e in (more or 'KZ_VISIBILITY_NATIVE=1').split('+')))
        for l in subprocess.run([S+exe+'/K2XPC.exe','--play-tapes',T,'elf13'],env=env,capture_output=True,text=True).stdout.split('\n'):
            m=re.match(r'time (\d+) ([\d.]+) ([\d.]+)',l)
            if m: q=R.setdefault(x,{}).setdefault(int(m[1]),[1e9,1e9]); q[0]=min(q[0],float(m[2])); q[1]=min(q[1],float(m[3]))
for x in names: print('%-45s'%x,'; '.join('%s %.1f / %.1f'%(k,sum(R[x][i][0] for i in v)/len(v),sum(R[x][i][1] for i in v)/len(v)) for k,v in (('picture',pic),('sun',sun),('lamps',lamp),('all',range(40)))))
