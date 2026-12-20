# mission.sh NAME MISSION SECTION [SAVE]: starts a live game in that section (both counted from 0)
cd "$(dirname "$0")/../.."; (sh build/runs/lk.sh $1 ${4:-build/runs/usr2} 3000 &); sleep 24; d() { i=0; while [ $i -lt $1 ]; do printf "down "; i=$((i+1)); done; }
python build/runs/ks.py $1 C:/Users/games/AppData/Local/Temp/q0.png enter .~2 enter .~1 enter .~1 down enter .~3 $(d $2) .~.3 enter .~3 $(d $3) .~.3 enter .~3 enter .~${LOAD:-35}
