#!/bin/bash
# perfgpu.sh NAME PROGRAM AFTER SECONDS [HZ]: on the Deck: where the port's own drawing threads are ("gpu ..."), by cycles, often enough to tell lines apart. Writes thread, address, function and module of each sample: auto/perf/NAME.perf.gz and
# NAME.perf.maps. To name lines: the same build with its names (tools/linux/deck/read/lines.py).
N=$1; mkdir -p ~/K2XPC-BTD/auto/perf; cd ~/K2XPC-BTD/auto/perf; rm -f $N.*; for i in $(seq 1 240); do P=$(pgrep -x "$2" | head -1); [ -n "$P" ] && break; sleep 0.5; done; [ -z "$P" ] && { echo "no game"; exit 1; }
for i in $(seq 1 600); do [ "$(ps -o etimes= -p $P | tr -d ' ')" -ge "$3" ] && break; sleep 0.5; done
T=$(for t in /proc/$P/task/*; do case "$(cat $t/comm)" in gpu*) echo ${t##*/};; esac; done | paste -sd,); grep -E 'r-xp' /proc/$P/maps | awk '{print $1,$3,$6}' > $N.perf.maps
perf record -e cycles:u -F ${5:-1999} -o $N.data -t $T -- sleep "$4" > $N.txt 2>&1
perf script -i $N.data -F comm,tid,ip,sym,dso 2>/dev/null | gzip -1 > $N.perf.gz; rm -f $N.data; ls -la $N.*; tail -2 $N.txt; echo mem done
