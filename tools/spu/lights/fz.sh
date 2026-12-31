# fz.sh PROGRAM ROUNDS [ONE] [SEED]
S=<scratch>/agent-lights; cd "$S/fz"; W="<workspace>"
KZ_NATIVE=0 KZ_GAME_MODULE="$W/K2XPC-upstream/build/package/test-tapes/game/k2xpc_game.dll" KZ_ROUNDS=1 KZ_TAPE_NEAR=0 KZ_LIGHTS_NATIVE=1 KZ_SCHEDULE_NATIVE=1 TAPE_FUZZ=$2 ${3:+env FUZZ_ONE=$3} ${4:+env FUZZ_SEED=$4} timeout -k 2 ${FZT:-60} ./K2XPC.exe --play-tapes "$W/captures/tapes/tasks.tapes" $1 2>&1
