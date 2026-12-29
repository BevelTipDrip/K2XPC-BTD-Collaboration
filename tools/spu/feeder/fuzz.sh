# fuzz.sh TIMES [SEED] : builds the player with fuzz.inc in it, runs it, puts the player back
C="<workspace>/spu-work/sound"; S="<scratch>/feeder"; cd "$C"; . ./env.sh
if [ "$FAST" = "" ]; then cp runtime/src/job_tapes.cpp $S/job_tapes.now; py -3.14 -B - <<'P'
p='runtime/src/job_tapes.cpp'; s=open(p,encoding='utf-8').read(); S='<scratch>/feeder/'
def rep(a,b):
    global s; assert s.count(a)==1,(s.count(a),a); s=s.replace(a,b)
rep("static u32 steps; static void guard(u32 ea, u32 size) { if (++steps > 1000 + 4 * current->steps) { strange = 0; throw Left(); }","static u8* page_at(u32 ea); static bool wide_guard(u32 ea, u32 size); static u32 steps; static void guard(u32 ea, u32 size) { if (++steps > 1000 + 4 * current->steps) { strange = 0; throw Left(); } if (wide_guard(ea, size)) return;")
rep("int play(int argc, char** argv) {", open(S+'fuzz.inc').read()+open(S+'stress.inc').read()+"\nint play(int argc, char** argv) { if (getenv(\"STRESS\")) return stress(argc, argv); if (getenv(\"FUZZ\")) return fuzz(argc, argv);")
rep("#include <algorithm>","#include <algorithm>\n#include <bit>\n#include <random>")
open(p,'w',encoding='utf-8',newline='\n').write(s)
P
ninja -j 6 -C build/svc kz2 2>&1 | grep -A5 "error"; mkdir -p $S/fz; cp build/svc/kz2.exe $S/fz/K2XPC.exe; cp $S/job_tapes.now runtime/src/job_tapes.cpp; fi
KZ_NATIVE=0 KZ_GAME_MODULE="<workspace>/K2XPC-upstream/build/package/test-tapes/game/k2xpc_game.dll" KZ_TAPE_NEAR=0 KZ_FEEDER_NATIVE=1 FUZZ=$1 SEED=${2:-0} $S/fz/K2XPC.exe --play-tapes "<workspace>/captures/tapes/${TAPE:-level2}.tapes" wws03 2>&1 | grep -v "native code"
