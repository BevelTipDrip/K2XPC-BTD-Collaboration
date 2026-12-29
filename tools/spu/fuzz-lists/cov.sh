# cov.sh ROUNDS: which regions of lists.cpp/h, forward.cpp, shadows.cpp, geometry.cpp the tapes and random runs reach. Needs a tree with the fuzz tool in it: puts it in and takes it out again
S="<scratch>/lists"; R="<workspace>/spu-work/animation"; cd "$S"; mkdir -p cov; py -3.14 -B fuzzall.py on; bash mk.sh 5; cd "$R"; . ./env.sh; cd build/svc
ninja -t commands kz2 > "$S/cmds.txt"
py -3.14 -B - "$S" <<'P'
import sys,re,subprocess
S=sys.argv[1]; L=open(S+'/cmds.txt').read().split('\n'); k=[l for l in L if l.strip()][-1]
i=k.index('lld-link.exe')+len('lld-link.exe'); args=k[i:]; args=args[:args.rindex('&&')] if '&&' in args else args
for n in ('lists','forward','shadows','geometry'):
    c=[l for l in L if re.search(r'runtime\\src\\%s\.cpp"?\s*$'%n,l) and ' -c ' in l][0]
    c=re.sub(r'/Fo\S*%s\.cpp\.obj'%n,lambda m:'/Fo"'+S+'/cov/'+n+'.obj"',c); c=re.sub(r'/Fd\S+','',c); c=c.replace(' -- ',' -fprofile-instr-generate -fcoverage-mapping -- ',1); r=subprocess.run(c,capture_output=True,text=True); print(n,r.returncode,r.stderr[-400:])
    a='CMakeFiles\\kz2.dir\\runtime\\src\\'+n+'.cpp.obj'; assert a in args,n; args=args.replace(a,'"'+S+'/cov/'+n+'.obj"')
args=re.sub(r'/out:\S+','/out:"'+S+'/cov/K2XPC.exe"',args); args=re.sub(r'/implib:\S+','/implib:"'+S+'/cov/x.lib"',args); args=re.sub(r'/pdb:\S+','/pdb:"'+S+'/cov/x.pdb"',args)
args+=' "C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/Llvm/x64/lib/clang/19/lib/windows/clang_rt.profile-x86_64.lib" /include:__llvm_profile_runtime'
r=subprocess.run('lld-link.exe '+args,capture_output=True,text=True,shell=True); print('link',r.returncode,(r.stdout+r.stderr)[-1500:])
P
cd "$S"; py -3.14 -B fuzzall.py off; cd cov; G="<workspace>/K2XPC-upstream/build/package/test-tapes/game/k2xpc_game.dll"; T="<workspace>/captures/tapes/tasks.tapes"; rm -f *.profraw
for e in elf06 elf07 elf08; do LLVM_PROFILE_FILE="$S/cov/$e.profraw" KZ_LIST_TRANSFERS=0 KZ_NATIVE=0 KZ_SHADOW_PARTS=2 KZ_GAME_MODULE="$G" KZ_ROUNDS=1 KZ_TAPE_NEAR=0 KZ_GEOMETRY_NATIVE=1 KZ_FORWARD_NATIVE=1 KZ_SHADOWS_NATIVE=1 TAPE_FUZZ=${1:-3} ./K2XPC.exe --play-tapes "$T" $e 2>&1 | grep "runs"; done
llvm-profdata merge *.profraw -o a.profdata; F=""; for n in lists.cpp lists.h forward.cpp shadows.cpp geometry.cpp; do F="$F $R/runtime/src/$n"; done
llvm-cov report ./K2XPC.exe -instr-profile=a.profdata "$R/runtime/src/lists.cpp" "$R/runtime/src/lists.h" "$R/runtime/src/forward.cpp" "$R/runtime/src/shadows.cpp" "$R/runtime/src/geometry.cpp" | awk '{print $1,$2,$3,$4,$(NF-3),$(NF-2),$(NF-1),$NF}' | tail -9
llvm-cov export ./K2XPC.exe -instr-profile=a.profdata "$R/runtime/src/lists.cpp" "$R/runtime/src/lists.h" "$R/runtime/src/forward.cpp" "$R/runtime/src/shadows.cpp" > e.json
py -3.14 -B - "$R" <<'P'
import json,sys
for f in json.load(open('e.json'))['data'][0]['files']:
    L=open(f['filename'],encoding='utf-8').read().split('\n'); s=f['segments']
    for a,b in zip(s,s[1:]):
        if a[2]==0 and a[3] and not a[5]:
            t=L[a[0]-1][a[1]-1:b[1]-1] if a[0]==b[0] else L[a[0]-1][a[1]-1:]+' ..'
            if t.strip(): print(f['filename'].split('\\')[-1].split('/')[-1],a[0],t[:150])
P
