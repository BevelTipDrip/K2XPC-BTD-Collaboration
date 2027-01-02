#!/bin/bash
# memmain.sh NAME PROGRAM AFTER SECONDS [CYCLES]: on the Deck: the main thread's memory accesses, sampled by the processor itself (AMD's IBS: one instruction every CYCLES clocks, with the address it read, how long that took and where the
# data came from), by the clock of the recordings (CLOCK_MONOTONIC). Writes time, place in the program, function, address, clocks and source of each: auto/perf/NAME.mem.gz. Needs no rights (swfilt=1).
N=$1; mkdir -p ~/K2XPC-BTD/auto/perf; cd ~/K2XPC-BTD/auto/perf; rm -f $N.*; for i in $(seq 1 240); do P=$(pgrep -x "$2" | head -1); [ -n "$P" ] && break; sleep 0.5; done; [ -z "$P" ] && { echo "no game"; exit 1; }
for i in $(seq 1 600); do [ "$(ps -o etimes= -p $P | tr -d ' ')" -ge "$3" ] && break; sleep 0.5; done
T=$(for t in /proc/$P/task/*; do [ "$(cat $t/comm)" = main ] && awk -v t=${t##*/} '{s=$0; sub(/.*\) /,"",s); split(s,f," "); print f[12], t}' $t/stat; done | sort -rn | head -1 | cut -d' ' -f2)
grep -E 'r-xp' /proc/$P/maps | awk '{print $1,$3,$6}' > $N.maps
perf record -k CLOCK_MONOTONIC -e ibs_op/swfilt=1/u -c ${5:-160000} -d -W -o $N.data -t $T -- sleep "$4" > $N.txt 2>&1
perf script -i $N.data -F time,ip,sym,symoff,addr,weight,data_src 2>/dev/null | gzip -1 > $N.mem.gz; rm -f $N.data; ls -la $N.*; tail -2 $N.txt; echo mem done
