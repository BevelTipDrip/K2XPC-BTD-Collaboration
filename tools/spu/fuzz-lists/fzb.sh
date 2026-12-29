# a build with the fuzz tool in it, kept apart: fuzz.exe
S="<scratch>/lists"; cd "$S"; py -3.14 -B fuzzall.py on && bash mk.sh 60; r=$?; [ $r = 0 ] && cp "<workspace>/spu-work/animation/build/svc/kz2.exe" fuzz.exe; py -3.14 -B fuzzall.py off; exit $r
