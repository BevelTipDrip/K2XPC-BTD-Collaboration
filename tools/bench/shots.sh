# shots.sh NAME EVERY [ENV..]: the Corinth Sands benchmark at 1440p without a limit, a picture every EVERY frames
cd "$(dirname "$0")/../.."; mkdir -p build/cache_t; cp build/cache_good/*.bin build/cache_t/; N=$1; E=$2; shift 2
env KZ_HEIGHT=1440 KZ_FPS=240 KZ_GPU_CACHE=build/cache_t "$@" timeout 170 bash build/runs/go.sh $N $E 0 0 "10:start,10.6:cross,15:cross,20:cross,25:cross,30:cross,35:cross,50:r1~2,55:lookr~1.5,58:lookl~1.5,61:walk~2.5,66:r1~2,70:lookl~2,73:walk~3,78:r1~2,82:lookr~2,90:quit" 125 build/runs/usr
