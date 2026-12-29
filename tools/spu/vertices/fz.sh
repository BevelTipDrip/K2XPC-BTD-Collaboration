# fz.sh TIMES [SEED] [VAR=..]: changed jobs
cd <scratch>/particles/w01/fz; P="<workspace>/K2XPC-upstream/build/package/test-tapes/game/k2xpc_game.dll"; mkdir -p build/svc/tapes; cp build/svc/kz2.exe build/svc/tapes/K2XPC.exe
N=$1; S=${2:-0}; shift; shift; env KZ_FUZZ=$N KZ_SEED=$S KZ_NATIVE=0 KZ_GAME_MODULE="$P" KZ_TAPE_NEAR=0 KZ_VERTICES_NATIVE=1 "$@" timeout 550 ./build/svc/tapes/K2XPC.exe --play-tapes "<workspace>/captures/tapes/${TAPE:-level2}.tapes" wws01 2>&1 | grep -v "native code"
