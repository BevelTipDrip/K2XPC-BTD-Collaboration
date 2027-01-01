# c.sh [NAME=VALUE ..]  (CHAIN, STEPS, SEED, CHANGE, MUCH, RARE)
W=${W:-$(cd "$(dirname "$0")/../../../.." && pwd -W)}; cd "${CODE:-$W/spu-work/sound}"; mkdir -p build/svc/chain; cmp -s build/svc/kz2.exe build/svc/chain/K2XPC.exe || cp build/svc/kz2.exe build/svc/chain/K2XPC.exe
env "$@" KZ_NATIVE=0 KZ_ROUNDS=1 KZ_TAPE_NEAR=0 KZ_REVERB_NATIVE=1 KZ_GAME_MODULE="$W/K2XPC-upstream/build/package/test-tapes/game/k2xpc_game.dll" timeout 100 ./build/svc/chain/K2XPC.exe --play-tapes "$W/captures/tapes/${TAPE:-blood-reverb}.tapes" elf20 2>&1 | grep -v "native code"
