# go.sh NAME SHOT_EVERY CAPTURE_FROM CAPTURE_FLIPS PAD SECONDS [SAVE_FROM]: one windowless, muted run of build/svc/kz2.exe
cd "$(dirname "$0")/../.."; R=build/runs/$1; mkdir -p $R/shots $R/userdata; cp -r ${7:-build/runs/a1}/userdata/dev_hdd0 $R/userdata/
[ "$3" != 0 ] && export KZ_CAPTURE=$R/c.kzc KZ_CAPTURE_FROM=$3 KZ_CAPTURE_FLIPS=$4
KZ_NO_WINDOW=1 KZ_MUTE=1 KZ_SHOT=$2 KZ_SHOT_DIR=$R/shots KZ_PAD="$5" timeout $6 ${EXE:-build/svc/kz2.exe} "../BCES00081/USRDIR/EBOOT.elf" $R/userdata > $R/log.txt 2>&1; echo "$1 exit $? $(grep FATAL $R/log.txt) last $(ls $R/shots | tail -1)"
