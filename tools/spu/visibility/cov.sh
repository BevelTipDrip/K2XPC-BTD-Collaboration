S=<scratch>/visibility; cd $S; sh dbg.sh cov; cd dbg; rm -f *.profraw; export PATH="/c/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/Llvm/x64/bin:$PATH"
sed 's#^KZ_LIST#LLVM_PROFILE_FILE=a%p.profraw KZ_LIST#' ../fzd.sh > ../fzc.sh; sh ../fzc.sh 150 | grep "runs,\|FATAL"; FZ_HZB=1 KZ_HZB=1 FZ_WHAT=1983 sh ../fzc.sh 12 | grep "runs,\|FATAL"; cp ../fzd.sh /dev/null
llvm-profdata merge *.profraw -o a.profdata; R="<workspace>/spu-work/sound/runtime/src/visibility.cpp"
llvm-cov report ./K2XPC.exe -instr-profile=a.profdata "$R" | tail -3 | cut -c1-200; llvm-cov export ./K2XPC.exe -instr-profile=a.profdata "$R" > e.json
py -3.14 -B - <<'P'
import json
for f in json.load(open('e.json'))['data'][0]['files']:
    L=open(f['filename'],encoding='utf-8').read().split('\n'); s=f['segments']
    for a,b in zip(s,s[1:]):
        if a[2]==0 and a[3] and not a[5]:
            t=L[a[0]-1][a[1]-1:b[1]-1] if a[0]==b[0] else L[a[0]-1][a[1]-1:]+' ..'
            if t.strip(): print(a[0],a[1],t[:170])
P
