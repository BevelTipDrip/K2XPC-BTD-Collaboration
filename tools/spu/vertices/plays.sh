# plays.sh TAPE ROUNDS [VAR=..]: the unchanged jobs with the scratch build
cd <scratch>/particles/w01/fz; P="<workspace>/K2XPC-upstream/build/package/test-tapes/game/k2xpc_game.dll"; mkdir -p build/svc/tapes; cp build/svc/kz2.exe build/svc/tapes/K2XPC.exe
T=$1; N=$2; shift; shift; env KZ_ROUNDS=$N KZ_NATIVE=0 KZ_GAME_MODULE="$P" KZ_TAPE_NEAR=0 KZ_VERTICES_NATIVE=1 "$@" timeout 550 ./build/svc/tapes/K2XPC.exe --play-tapes "<workspace>/captures/tapes/$T.tapes" wws01 2>&1 | grep -v "native code"
