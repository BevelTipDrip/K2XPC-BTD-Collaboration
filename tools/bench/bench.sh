# bench.sh NAME [ENV=VALUE...] (1.29: the intro allows SKIP after 18 s of it: paused at 27 s, skipped at 27.6; then a title screen wants START; H= height, FPS= cap, 240 to measure): Corinth Sands (the beach) from the checkpoint with fixed input at 1080p and 120 fps; prints the frame times of 46..88 s
cd "$(dirname "$0")/../.."; N=$1; shift; P="27:start,27.6:cross,39:start,42:cross,45:cross,48:cross,51:cross,54:cross,57:cross,79:r1~2,84:lookr~1.5,87:lookl~1.5,90:walk~2.5,95:r1~2,99:lookl~2,102:walk~3,107:r1~2,111:lookr~2,119:quit"
env KZ_HEIGHT=${H:-1080} KZ_FPS=${FPS:-120} KZ_FRAMES=build/runs/$N.ft "$@" bash build/runs/go.sh $N 0 0 0 "$P" 155 ${SAVE:-build/runs/usr} | grep -v "exit 0"
python build/runs/ft.py build/runs/$N.ft $N
