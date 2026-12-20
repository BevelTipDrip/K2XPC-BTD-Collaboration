# postcap.sh OUTDIR FROM STEP COUNT [sands.py args]: captures of the post effects (memory before and after every stage) for tests/post. Holds game data.
cd "$(dirname "$0")/../.."; O=$1; mkdir -p build/runs/postcap "$O"; rm -f build/runs/postcap/*.bin; python tools/bench/sands.py pc KZ_POST_CAPTURE=$2,$3,$4 "${@:5}"; mv build/runs/postcap/*.bin "$O"/
