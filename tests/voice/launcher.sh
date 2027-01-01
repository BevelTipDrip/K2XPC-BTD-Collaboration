# tests/voice/launcher.sh PACKAGE [OUT]: the page CHECK YOUR MIC, off screen, with sound files as four microphones: quiet, silent, noisy, good. PACKAGE: a folder with K2XPC.exe that is ready to play and hosts on this PC;
# its userdata/voice.txt and player.cfg are put back afterwards. Pictures in OUT (build/tests/launcher_mic). No microphone is opened, nothing is heard. 75 seconds. SPEECH.f32 as for run.sh in $SPEECH
P=$(cd "$1" && pwd -W); cd "$(dirname "$0")/../.."; O=${2:-build/tests/launcher_mic}; rm -rf "$O"; mkdir -p "$O"; O=$(cd "$O" && pwd -W); V="$P/userdata/voice.txt"; [ -f "$V" ] && cp "$V" "$O/voice_before.txt"; rm -f "$V"; N="$P/userdata/player.cfg"; [ -f "$N" ] && cp "$N" "$O/player_before.cfg"; rm -f "$N"; : > "$O/empty.txt"
python - "$SPEECH" "$O" <<'P'
import array, random, sys
x = array.array('f'); d = open(sys.argv[1], 'rb').read(); x.frombytes(d); r = random.Random(1)
def put(n, v): open(f'{sys.argv[2]}/{n}.f32', 'wb').write(array.array('f', v).tobytes())
put('quiet', (s * .03 for s in x)); put('silent', [0.] * 96000); put('noise', (r.gauss(0, .02) for _ in range(240000))); put('good', (s + r.gauss(0, .0008) for s in x))
P
export KZ_LAUNCHER_STAY=1 # PLAY starts nothing
K="2:right,2.4:enter,3:right,3.2:right,3.4:right,3.6:right,3.8:enter,5:right,5.2:right,5.4:enter,6.6:right,6.8:enter,8:enter,9.4:hold=2"; for t in 13 19 25; do K="$K,$t.6:right,$t.8:right,$((t + 1)):enter,$((t + 1)).3:left,$((t + 1)).5:left,$((t + 2)).6:hold=2.5"; done # MORE, VOICE CHAT, CHECK YOUR MIC, SWITCH VOICE ON
KZ_NO_UPDATE=1 KZ_ONLINE_PUBLIC="$O/empty.txt" KZ_LAUNCHER_CLIP="$O/empty.txt" KZ_LAUNCHER_SHOTS="$O" KZ_LAUNCHER_KEYS="$K,34:esc,34.3:esc,34.6:esc,34.9:esc,35.2:esc" KZ_MIC_DUMP="$O/heard.f32" KZ_VOICE_TEST="$O/quiet.f32;$O/silent.f32;$O/noise.f32;$O/good.f32" timeout 60 "$P/K2XPC.exe" > "$O/out.txt" 2>&1 &
p=$!; while kill -0 $p 2> /dev/null; do if grep -a -q "loaded: entry" "$O/out.txt"; then kill $p; echo "stopped: it was about to start the game"; fi; sleep .1; done # a key that hits PLAY must not open a window
V1=$(cat "$V" 2>/dev/null)
# PLAY with voice on and a microphone that was never checked: its page comes, and the microphone stays closed. Enter held a little longer does nothing there. Then once PLAY WITHOUT TESTING, which is the chosen button, and once TEST MY MIC. No name is saved, so it is asked for first
for s in no yes; do rm -rf "$O/home" "$O/play_$s"; mkdir -p "$O/home" "$O/play_$s"; rm -f "$N"; printf 'on 1\nused 1\n' > "$V"; [ $s = yes ] && H=",7:left,7.5:enter,9:hold=2" || H=",8:enter"
  KZ_ACCOUNT_HOME="$O/home" KZ_NO_UPDATE=1 KZ_ONLINE_PUBLIC="$O/empty.txt" KZ_LAUNCHER_CLIP="$O/empty.txt" KZ_LAUNCHER_SHOTS="$O/play_$s" KZ_LAUNCHER_KEYS="2:enter,3:=TESTER,4:enter,4.5:repeat,5:repeat$H,14:esc,14.3:esc,14.6:esc,14.9:esc" KZ_VOICE_TEST="$O/good.f32" timeout 30 "$P/K2XPC.exe" > "$O/play_$s.txt" 2>&1; done
page() { grep -a -c "its page first" "$O/play_$1.txt"; }; opened() { grep -a -c "test speech begins" "$O/play_$1.txt"; }; plays() { grep -a -c "would start the game" "$O/play_$1.txt"; }; PLAY="$(page no) $(opened no) $(plays no), $(page yes) $(opened yes) $(plays yes) $(grep -a -c "mic check: good" "$O/play_yes.txt")"
if [ -f "$O/voice_before.txt" ]; then cp "$O/voice_before.txt" "$V"; else rm -f "$V"; fi; if [ -f "$O/player_before.cfg" ]; then cp "$O/player_before.cfg" "$N"; else rm -f "$N"; fi
n=$(grep -a -c "mic check: quiet$\|mic check: nothing$\|mic check: noise$\|mic check: good$" "$O/out.txt"); got=$(grep -a -o "mic check: [a-z]*$" "$O/out.txt" | cut -d' ' -f3 | tr '\n' ' ')
[ "$got" = "quiet nothing noise good " ] && echo "$V1" | grep -q "^checked test3" && echo "$V1" | grep -q "^mic test3" && [ -s "$O/heard.f32" ] && [ "$PLAY" = "1 0 1, 1 1 0 1" ] && echo "all right: $got; PLAY opened no microphone before TEST MY MIC" || { echo "FAILED: $got ($n), PLAY: $PLAY"; echo "$V1"; exit 1; }
