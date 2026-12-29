#!/bin/sh
# As root on the Deck, for one round of tests of about 15 minutes (kb/issues/deck-pacing.md):   ssh -t deck 'sudo sh K2XPC-BTD/auto/misses.sh'
# 1. the processor's deepest sleep state (C3) on again, as it was
# 2. when the test script says so: a trace of 75 seconds: who works when around each refresh (gamescope, the kernel's display code). It only looks
# 3. when it says so: the graphics core is no longer switched off between frames (GFXOFF); at the end it is switched on again
# Nothing here outlives a restart, and nothing is written to the system.
D=/home/deck/K2XPC-BTD/auto/root; mkdir -p "$D"; cd "$D" || exit 1; rm -f go-* done-* end gfx-is-off; chown deck "$D"
G=$(ls -d /sys/kernel/debug/dri/*/amdgpu_gfxoff 2>/dev/null | head -n 1)
back() { if [ -e "$D/gfx-is-off" ]; then printf '\001\000\000\000' > "$G"; rm -f "$D/gfx-is-off"; echo "The graphics core's power saving is on again."; fi; }
trap back EXIT; trap 'exit 1' INT TERM HUP
wait_for() { i=0; while [ ! -e "$D/$1" ]; do sleep 1; i=$((i + 1)); if [ $i -gt 900 ]; then echo "Nothing came for 15 minutes: ending."; exit 1; fi; done; }

for s in /sys/devices/system/cpu/cpu*/cpuidle/state3/disable; do echo 0 > "$s"; done
echo "1 of 3: the processor's deep sleep is on again. Please leave this window open; the tests go on by themselves."

wait_for go-trace
E="-e drm:drm_vblank_event -e drm:drm_vblank_event_delivered -e amdgpu_dm:amdgpu_dm_atomic_commit_tail_begin -e amdgpu_dm:amdgpu_dm_atomic_commit_tail_finish"
F="-l drm_mode_atomic_ioctl -l amdgpu_dm_atomic_check -l commit_tail -l dc_update_planes_and_stream -l amdgpu_gfx_off_ctrl -l smu_cmn_send_smc_msg_with_param -l sdma_v5_2_ring_begin_use"
W='next_comm ~ "gamescope*" || prev_comm ~ "gamescope*" || next_comm ~ "kworker*"'; K='comm ~ "gamescope*" || comm ~ "kworker*"'
trace-cmd record -C mono -b 8192 -o misses.dat -p function_graph --max-graph-depth 1 $F $E -e sched:sched_switch -f "$W" -e sched:sched_waking -f "$K" sleep 75 > trace.log 2>&1 ||
trace-cmd record -C mono -b 8192 -o misses.dat $E -e sched:sched_switch -f "$W" -e sched:sched_waking -f "$K" sleep 75 >> trace.log 2>&1
chown deck misses.dat trace.log 2>/dev/null; touch done-trace
echo "2 of 3: the trace is done ($(du -h misses.dat 2>/dev/null | cut -f1))."

wait_for go-gfx
if [ -n "$G" ]; then touch gfx-is-off; printf '\000\000\000\000' > "$G"; echo "3 of 3: the graphics core stays on between frames now (reads $(od -An -tu4 -N4 "$G" | tr -d ' '), 0 is right)."; else echo "3 of 3: this kernel has no switch for it."; fi
wait_for end
echo "Done. Everything is as before."
