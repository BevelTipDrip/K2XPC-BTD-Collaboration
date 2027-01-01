# run.sh EXE TAPE [VAR=..]: plays a tape with exe/EXE
S=<scratch>; X=$1; T=$2; shift 2; cd $S/exe/$X
env KZ_LIST_TRANSFERS=0 KZ_NATIVE=0 KZ_GAME_MODULE="<workspace>/K2XPC-upstream/build/package/test-tapes/game/k2xpc_game.dll" KZ_TAPE_NEAR=0 KZ_VISIBILITY_NATIVE=1 KZ_VISIBLE=1 KZ_VISIBILITY_PIECES=0 KZ_ROUNDS=12 "$@" timeout ${TO:-100} ./K2XPC.exe --play-tapes "<workspace>/captures/tapes/$T.tapes" elf13 2>&1 | grep -v "native code:"
