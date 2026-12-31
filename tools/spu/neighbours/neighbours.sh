# neighbours.sh ROUNDS : builds the player with neighbours.inc in it, runs both tests side by side, puts the source back. CODE, MODULE, TAPES: as for groups/groups.sh
H="$(cd "$(dirname "$0")" && pwd -W)"; cd "$CODE" || exit 1; . ./env.sh; O="$CODE/build/svc/neighbours"; mkdir -p "$O"
if [ "$FAST" = "" ]; then cp runtime/src/job_tapes.cpp "$O/job_tapes.now"; py -3.14 -B - "$H" <<'P'
import sys; p='runtime/src/job_tapes.cpp'; s=open(p,encoding='utf-8').read()
def rep(a,b):
    global s; assert s.count(a)==1,(s.count(a),a); s=s.replace(a,b)
rep("int play(int argc, char** argv) {", open(sys.argv[1]+'/neighbours.inc',encoding='utf-8').read()+"\nint play(int argc, char** argv) { if (getenv(\"NEIGHBOURS\")) return neighbours(argc, argv);")
rep("#include <algorithm>","#include <algorithm>\n#include <random>\n#include <thread>"); open(p,'w',encoding='utf-8',newline='\n').write(s)
P
ninja -j 12 -C build/svc kz2 2>&1 | grep -A5 "error"; cp build/svc/kz2.exe "$O/K2XPC.exe"; cp "$O/job_tapes.now" runtime/src/job_tapes.cpp; fi
export KZ_NATIVE=0 KZ_GAME_MODULE="$MODULE" KZ_TAPE_NEAR=0 KZ_SKIN_GROUPS=16 NEIGHBOURS=1
for t in level2 tasks; do (r=$("$O/K2XPC.exe" --play-tapes "$TAPES/$t.tapes" 2>&1 | grep -v "^\[0\]"); echo "== $t"; echo "$r") & done; (r=$(TAKING=$1 "$O/K2XPC.exe" --play-tapes "$TAPES/tasks.tapes" 2>&1 | grep -v "^\[0\]"); echo "$r") & wait
