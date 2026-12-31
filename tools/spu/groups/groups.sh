# groups.sh TIMES : builds the player with groups.inc in it, runs both tests, puts the sources back. CODE: a checkout with build/svc; MODULE: the game code of the tapes' player; TAPES: where the tapes are
H="$(cd "$(dirname "$0")" && pwd -W)"; cd "$CODE" || exit 1; . ./env.sh; O="$CODE/build/svc/groups"; mkdir -p "$O/keep"
if [ "$FAST" = "" ]; then for f in job_tapes.cpp particle_groups.h particle_update.cpp; do cp runtime/src/$f "$O/keep/"; done; py -3.14 -B - "$H" <<'P'
import sys; H=sys.argv[1]+'/'; p='runtime/src/job_tapes.cpp'; s=open(p,encoding='utf-8').read()
def rep(a,b):
    global s; assert s.count(a)==1,(s.count(a),a); s=s.replace(a,b)
rep("static u32 steps; static void guard(u32 ea, u32 size) { if (++steps > 1000 + 4 * current->steps) { strange = 0; throw Left(); }","static u8* page_at(u32 ea); static bool wide_guard(u32 ea, u32 size); static u32 steps; static void guard(u32 ea, u32 size) { if (++steps > 1000 + 4 * current->steps) { strange = 0; throw Left(); } if (wide_guard(ea, size)) return;")
f=open(H+'../feeder/fuzz.inc',encoding='utf-8').read(); f=f[:f.index('static int fuzz(')]
rep("int play(int argc, char** argv) {", f+open(H+'groups.inc',encoding='utf-8').read()+"\nint play(int argc, char** argv) { if (getenv(\"PGROUPS\")) return groups_test(argc, argv);")
rep("#include <algorithm>","#include \"particle_groups.h\"\n#include <algorithm>\n#include <bit>\n#include <random>"); open(p,'w',encoding='utf-8',newline='\n').write(s)
for p,a,b in (('runtime/src/particle_groups.h','extern const u32 how;','extern u32 how;'),('runtime/src/particle_update.cpp','const u32 how = [] {','u32 how = [] {')):
    t=open(p,encoding='utf-8').read(); assert t.count(a)==1; open(p,'w',encoding='utf-8',newline='\n').write(t.replace(a,b))
P
ninja -j 12 -C build/svc kz2 2>&1 | grep -A5 "error"; cp build/svc/kz2.exe "$O/K2XPC.exe"; for f in job_tapes.cpp particle_groups.h particle_update.cpp; do cp "$O/keep/$f" runtime/src/$f; done; fi
export KZ_NATIVE=0 KZ_GAME_MODULE="$MODULE" KZ_TAPE_NEAR=0 KZ_FEEDER_NATIVE=1 KZ_UPDATE_NATIVE=1 KZ_VERTICES_NATIVE=1 PGROUPS=$1
[ "$1" = 0 ] && exit 0 # only built
for t in ${TAPE:-level2 tasks}; do for p in wws03 wws02; do (r=$("$O/K2XPC.exe" --play-tapes "$TAPES/$t.tapes" $p 2>&1 | grep -v "native code\|^\[0\]"); echo "== $t $p"; echo "$r") & done; done; wait
