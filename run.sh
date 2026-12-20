# builds and boots the v1.00 executable: ./run.sh [seconds]
cd "$(dirname "$0")" && . ./env.sh && ninja -C build/rel -j 8 kz2 | grep -E "error|FAILED" ; timeout "${1:-30}" ./build/rel/kz2.exe "../Killzone 2  BCES00081/PS3_GAME/USRDIR/EBOOT.elf"; echo "exit $?"
