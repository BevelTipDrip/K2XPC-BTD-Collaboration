# run.sh [VAR=..]: the scratch player on the kdtree tape (or TAPE, PROG)
cd <scratch>/kdtree
env KZ_NATIVE=0 KZ_GAME_MODULE="<workspace>/K2XPC-upstream/build/package/test-tapes/game/k2xpc_game.dll" KZ_ROUNDS=${ROUNDS:-12} "$@" timeout 110 ./bin/${EXE:-K2XPC.exe} --play-tapes "<workspace>/captures/tapes/${TAPE:-kdtree}.tapes" ${PROG:-elf04} 2>&1 | grep -v "native code"
