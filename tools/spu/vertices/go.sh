P=<scratch>/particles; cd "<workspace>/spu-work/particles" && . ./env.sh && py -3.14 -B $P/w01/fz/build.py 2>&1 | grep -E "error|Error" | head -20; sh $P/w01/fz/fz.sh "$@"
