cd "<workspace>/spu-work/animation/build/svc"; cp -u kz2.exe tapes/K2XPC.exe
KZ_LIST_TRANSFERS=0 KZ_NATIVE=0 KZ_GAME_MODULE="<workspace>/K2XPC-upstream/build/package/test-tapes/game/k2xpc_game.dll" KZ_ROUNDS=1 KZ_TAPE_NEAR=0 KZ_GEOMETRY_NATIVE=1 TAPE_FUZZ=$1 ${2:+env FUZZ_ONE=$2} timeout ${3:-300} ./tapes/K2XPC.exe --play-tapes "<workspace>/captures/tapes/tasks.tapes" elf08 2>&1
