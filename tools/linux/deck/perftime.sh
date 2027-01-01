#!/bin/bash
# perftime.sh NAME AFTER SECONDS [HZ]: as perfall.sh, but with the time of each sample on the recorder's clock (CLOCK_MONOTONIC): who ran while the others waited
N=$1; for i in $(seq 1 240); do P=$(pgrep -x K2XPC | head -1); [ -n "$P" ] && break; sleep 0.5; done; [ -z "$P" ] && { echo "no game"; exit 1; }
for i in $(seq 1 600); do [ "$(ps -o etimes= -p $P | tr -d ' ')" -ge "$2" ] && break; sleep 0.5; done
grep -E 'r-xp' /proc/$P/maps | awk '{print $1,$3,$6}' > /tmp/perf-$N.maps
perf record -e cycles:u -k CLOCK_MONOTONIC -F ${4:-1999} -o /tmp/perf-$N.data -p $P -- sleep "$3" > /tmp/perf-$N.txt 2>&1
perf script -i /tmp/perf-$N.data -F comm,tid,time,ip,sym,dso 2>/dev/null | gzip > /tmp/perf-$N.gz; rm -f /tmp/perf-$N.data; ls -la /tmp/perf-$N.gz | awk '{print $5}'; tail -2 /tmp/perf-$N.txt
