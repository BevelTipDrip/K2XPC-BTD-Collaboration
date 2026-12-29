#!/bin/bash
# perfmain.sh NAME PROGRAM AFTER SECONDS: samples the game's main thread (the busiest one of that name), by the clock of the frame recording (CLOCK_MONOTONIC), and writes time, address and function of each sample: NAME.main.gz
N=$1; cd ~/K2XPC-BTD/auto/perf; for i in $(seq 1 240); do P=$(pgrep -x "$2" | head -1); [ -n "$P" ] && break; sleep 0.5; done; [ -z "$P" ] && { echo "no game"; exit 1; }
for i in $(seq 1 600); do [ "$(ps -o etimes= -p $P | tr -d ' ')" -ge "$3" ] && break; sleep 0.5; done
T=$(for t in /proc/$P/task/*; do [ "$(cat $t/comm)" = main ] && awk -v t=${t##*/} '{s=$0; sub(/.*\) /,"",s); split(s,f," "); print f[12], t}' $t/stat; done | sort -rn | head -1 | cut -d' ' -f2)
perf record -k CLOCK_MONOTONIC -e cycles:u -F 2500 -g -o $N.data -t $T -- sleep "$4" > $N.txt 2>&1
perf script -i $N.data -F time,ip,sym,dso 2>/dev/null | gzip > $N.main.gz; rm -f $N.data $N.data.old; ls -la $N.*; echo perf done
