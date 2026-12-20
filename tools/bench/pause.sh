# pause.sh SAVE OUT "steps" ..: a game in its mission, then mb.py
(sh build/runs/lk.sh L1 $1 900 > /dev/null 2>&1 &); shift; sleep 31; python build/runs/ks.py L1 $TEMP/q0.png enter .~4 enter .~3 enter .~3 enter .~18 > /dev/null 2>&1; python build/runs/mb.py "$@"
