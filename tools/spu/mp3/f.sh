# f.sh PROGRAM CHAINS SEED TAPE: only through k2xtapes.py (it lets FUZZ, SEED and STEPS through)
cd "<workspace>"; FUZZ=$2 SEED=${3:-0} K2X_CODE="<workspace>/spu-work/light" py -3.14 -B kb/tools/k2xtapes.py play $1 --tape ${4:-level2} --set KZ_MP3_NATIVE=1 | sed -n '/^with/,$p' | grep -v "messages:"
