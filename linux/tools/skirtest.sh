# on the Deck: skirtest.sh NAME: the packed AppImage in a hidden gamescope with a copy of the player's data; one short Skirmish match with RANKS AND UNLOCKS, pictures into scr_NAME
n=$1; pgrep -x K2XPC && { echo "a K2XPC runs"; exit 1; }
T=/dev/shm/k2dev; U=$T/br/K2XPC/userdata; mkdir -p $T/xdg $T/br/K2XPC; chmod 700 $T/xdg; cd $T
[ -d $U ] || { cp -r ~/K2XPC/game ~/K2XPC/k2xpc.cfg ~/K2XPC/deck.cfg $T/br/K2XPC/; mkdir -p $U; for f in ~/K2XPC/userdata/*; do case $f in *bug_reports|*.log) ;; *) cp -rL "$f" $U/;; esac; done; }
rm -rf scr_$n; mkdir -p scr_$n; rm -f $U/k2xpc.log; echo > kbm.txt
printf 'ranks 1\nbody_count 1\nbody_count_kills 5\nassassination 0\nsearch_retrieve 0\ncapture_hold 0\nsearch_destroy 0\nbots 15\n' > $U/skirmish.txt; grep -v "^aim_scaled " $U/controls.txt > c.tmp 2>/dev/null; echo "aim_scaled 1" >> c.tmp; cp c.tmp $U/controls.txt
export XDG_RUNTIME_DIR=$T/xdg PIPEWIRE_RUNTIME_DIR=/run/user/1000 GAMESCOPE_ZENITY_DISABLE=1 HOME=$T/br KZ_MUTE=1 KZ_STEADY_CLOCK=0 XDG_CURRENT_DESKTOP=gamescope; unset DISPLAY WAYLAND_DISPLAY
KZ_FAST_START=1 KZ_LOG_TIME=1 KZ_ZOOM_LOG=1 KZ_CAM_LOG=1 KZ_RANK_TEST="8=20,5=1" KZ_KBM_LIVE=$T/kbm.txt KZ_SCREEN_SHOT=$T/scr_$n/ KZ_SCREEN_EVERY=${EVERY:-240} timeout 210 gamescope --backend headless -W 1280 -H 800 -w 1280 -h 800 -- /dev/shm/k2pack/K2XPC-x86_64.AppImage --play > gs_$n.txt 2>&1 &
g=$!; k() { echo "$1" > kbm.txt; sleep .15; echo > kbm.txt; sleep $2; }; h() { echo "$1" > kbm.txt; sleep $2; }
sleep 14; k escape 2; k enter 3; k down 1; k down 1; k enter 3; k enter 1
i=0; until grep -aq "a bot enters" $U/k2xpc.log || [ $i -gt 60 ]; do sleep 1; i=$((i+1)); [ $i = 14 ] && k enter 1; done; k enter 3; k enter 4; k enter 3
h "look/200/0" 1; h "mouse2" 1; h "mouse2 look/200/0" 1; h "" 1
i=0; until grep -aq "is booked" $U/k2xpc.log || [ $i -gt 110 ]; do sleep 1; i=$((i+1)); done; sleep 4; k enter 5; k enter 5; k enter 4; echo quit > kbm.txt; wait $g; echo "exit $?"
grep -aE "FATAL|K2XPC [0-9]|native code|rror|skirmish: (the|[0-9])|zoom:|save complete" $U/k2xpc.log | cut -c1-200 | tail -30; cat $U/skirmish_week.txt; ls scr_$n | wc -l; pgrep -a K2XPC
