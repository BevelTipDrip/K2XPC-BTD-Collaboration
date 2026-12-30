# sundraw.sh "4096 4097" [ENV=..]: draws every frame in build/runs/suncap for each value of the trial setting (KZ_SHADOWS: 4096, 4097 is SOFT) into build/runs/${OUT:-sunpic}/VALUE; ONLY=text: only the files with it in their names
cd "$(dirname "$0")/../.."; V=$1; shift; export V O=${OUT:-sunpic}; for v in $V; do mkdir -p build/runs/$O/$v; done
one(){ b=$(basename "$1" .kzc); for v in $V; do env KZ_SHADOWS=$v "${@:2}" build/svc/rsxreplay.exe "$1" --height ${H:-1440} --shot build/runs/$O/$v/${b}_ > build/runs/$O/$v/$b.txt 2>&1; done; }; export -f one
ls build/runs/suncap/*${ONLY}*.kzc | xargs -d '\n' -P 3 -I{} bash -c 'one "$@"' _ {} "$@"
