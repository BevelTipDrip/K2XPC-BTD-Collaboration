cd "<workspace>/spu-work/sound"; cp $S/job_tapes.keep runtime/src/job_tapes.cpp; py -3.14 -B $S/fuzz.py; . ./env.sh; ninja -j 5 -C build/svc kz2 2>&1 | grep -A7 "error"
