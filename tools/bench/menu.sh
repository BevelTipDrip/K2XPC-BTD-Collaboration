# menu.sh OUT "steps" ..: a fresh game with its main menu open, then mb.py
rm -rf build/runs/L1; (sh build/runs/lk.sh L1 build/runs/uv 900 > /dev/null 2>&1 &); sleep 30; python build/runs/ks.py L1 $TEMP/q0.png escape .~1 enter .~4 enter .~4 enter .~3 > /dev/null 2>&1; python build/runs/mb.py "$@"
