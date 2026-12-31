S=<scratch>/agent-lights; R="<workspace>/spu-work/particles"; cd "$S"; mkdir -p cov; N="$2"; py -3.14 -B fuzz9.py on; cd "$R"; sed -i "s#\#include \"fuzz11.inc\"#\#include \"<scratch>/agent-lights/fuzz11.inc\"#" runtime/src/job_tapes.cpp; . ./env.sh; ninja -d keeprsp -j 4 -C build/svc kz2 2>&1 | grep -E "error|FAILED"; cd build/svc; ninja -t commands kz2 > "$S/cmds.txt"
py -3.14 -B - "<scratch>/agent-lights" $N <<'P'
import sys,re,subprocess
S=sys.argv[1]; L=open(S+'/cmds.txt').read().split('\n'); k=[l for l in L if l.strip()][-1]
i=k.index('lld-link.exe')+len('lld-link.exe'); args=k[i:]; args=args[:args.rindex('&&')] if '&&' in args else args
import os
m=re.search(r'@(\S+)',args)
if m: args=args.replace(m[0],open(m[1].strip('"')).read().replace('\n',' ')).replace('/','/')
for n in sys.argv[2:]:
    c=[l for l in L if re.search(r'runtime\\src\\%s\.cpp"?\s*$'%n,l) and ' -c ' in l][0]
    c=re.sub(r'/Fo\S*%s\.cpp\.obj'%n,lambda m:'/Fo"'+S+'/cov/'+n+'.obj"',c); c=re.sub(r'/Fd\S+','',c); c=c.replace(' -- ',' -fprofile-instr-generate -fcoverage-mapping -- ',1); r=subprocess.run(c,capture_output=True,text=True); print(n,r.returncode,r.stderr[-300:] if r.returncode else '')
    a='CMakeFiles\\kz2.dir\\runtime\\src\\'+n+'.cpp.obj'; assert a in args,n; args=args.replace(a,'"'+S+'/cov/'+n+'.obj"')
args=re.sub(r'/out:\S+','/out:"'+S+'/cov/K2XPC.exe"',args); args=re.sub(r'/implib:\S+','/implib:"'+S+'/cov/x.lib"',args); args=re.sub(r'/pdb:\S+','/pdb:"'+S+'/cov/x.pdb"',args)
args+=' "C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/Llvm/x64/lib/clang/19/lib/windows/clang_rt.profile-x86_64.lib" /include:__llvm_profile_runtime'
open(S+'/cov/l.rsp','w').write(args); r=subprocess.run(['lld-link.exe','@'+S+'/cov/l.rsp'],capture_output=True,text=True); print('link',r.returncode,(r.stdout+r.stderr)[-800:] if r.returncode else '')
P
cd "$S"; py -3.14 -B fuzz9.py off; cd cov; W="<workspace>"; for sd in 1 2; do LLVM_PROFILE_FILE="<scratch>/agent-lights/cov/$1$sd.profraw" KZ_NATIVE=0 KZ_GAME_MODULE="$W/K2XPC-upstream/build/package/test-tapes/game/k2xpc_game.dll" KZ_ROUNDS=1 KZ_TAPE_NEAR=0 KZ_LIGHTS_NATIVE=1 KZ_SCHEDULE_NATIVE=1 TAPE_FUZZ=20 FUZZ_SEED=$sd timeout 60 ./K2XPC.exe --play-tapes "$W/captures/tapes/tasks.tapes" $1 2>&1 | grep runs; done
llvm-profdata merge $11.profraw $12.profraw -o $1.profdata; F="$R/runtime/src/$(echo $N | cut -d' ' -f1).cpp"
llvm-cov report ./K2XPC.exe -instr-profile=$1.profdata "$F" | tail -3; llvm-cov export ./K2XPC.exe -instr-profile=$1.profdata "$F" > e.json
py -3.14 -B - <<'P'
import json
for f in json.load(open('e.json'))['data'][0]['files']:
    L=open(f['filename'],encoding='utf-8').read().split('\n'); s=f['segments']
    for a,b in zip(s,s[1:]):
        if a[2]==0 and a[3] and not a[5]:
            t=L[a[0]-1][a[1]-1:b[1]-1] if a[0]==b[0] else L[a[0]-1][a[1]-1:]+' ..'
            if t.strip(): print(a[0],t[:170])
P
