# k.sh NAME SECONDS KBM-SCRIPT [SAVE]: scripted keyboard and mouse run
cd "$(dirname "$0")/../.."; rm -rf build/runs/$1; KZ_KBM="$3" KZ_KBM_LOG=1 sh build/runs/go.sh $1 ${SHOT:-60} 0 0 "${PAD-10:cross,15:cross,20:cross,25:cross,30:cross,35:cross,40:cross,45:cross}" $2 ${4:-build/runs/usr}
