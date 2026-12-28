#!/bin/bash
# count.sh NAME PROGRAM [SECONDS]: on the Deck, beside a run of k2xdeck.py: what the processor's own counters say of each thread while the first view stands still. How many instructions a clock, and how often it did not know where the
# next code is: in the small cache (32 KB), in the lists of pages (64 and 512). Needs perf, no rights. From the PC: ssh deck 'bash ~/K2XPC-BTD/auto/count.sh NAME K2XPC-lean' (goes to auto/perf/NAME.count)
N=$1; S=${3:-10}; O=~/K2XPC-BTD/auto/perf; mkdir -p $O; for i in $(seq 1 240); do P=$(pgrep -x "$2" | head -1); [ -n "$P" ] && break; sleep 0.5; done; [ -z "$P" ] && { echo "no game"; exit 1; }
for i in $(seq 1 240); do [ "$(ps -o etimes= -p $P | tr -d ' ')" -ge 56 ] && break; sleep 0.5; done
{ echo "code on large pages: $(awk '/^[0-9a-f]+-[0-9a-f]+ /{x=($2 ~ /x/)} /^AnonHugePages/{if (x) s+=$2} END{print s/1024 " MB"}' /proc/$P/smaps)"
for set in cycles:u,instructions:u,branch-misses:u,L1-icache-load-misses:u bp_l1_tlb_miss_l2_hit:u,bp_l1_tlb_miss_l2_tlb_miss:u,cycles:u,de_dis_uop_queue_empty_di0:u L1-dcache-load-misses:u,l2_cache_req_stat.ls_rd_blk_c:u,l2_cache_req_stat.ic_fill_miss:u,instructions:u; do
  echo "== $set"; perf stat --per-thread -p $P -x '|' -e $set -- sleep $S 2>&1 | grep '|' | grep -v 'not counted' | cut -d'|' -f1,2,4; done; } > $O/$N.count 2>&1
echo "counted: $(wc -l < $O/$N.count) lines"
