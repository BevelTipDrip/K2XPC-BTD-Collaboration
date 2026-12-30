# rk.sh NAME RANKS [ENV..]: one Skirmish match of a minute
R="body_count 1;body_count_kills 5;assassination 0;search_retrieve 0;capture_hold 0;search_destroy 0;bots 15"
n=$1; k=$2; shift 2
RULES="ranks $k;$R" STEPS="${STEPS:-=}" START=${START:-150} AFTER="${AFTER:-~10 enter ~2 enter ~3 = enter ~3 =}" EVERY=${EVERY:-5} timeout 220 python tools/bench/skirrules.py $n "$@" > build/runs/$n.out 2>&1
