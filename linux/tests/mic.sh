#!/bin/bash
# linux/tests/mic.sh, on Linux, in a folder with mic_tests (bash linux/build.sh build/linux/mic_tests) and lib/libSDL3.so.0: the microphone against sound servers of its own, with pretended microphones. It never
# sees the player's sound server, and no hardware. Each part has a server of its own; all at once, 20 seconds.
#   mic.sh pipewire       the installed PipeWire (with WirePlumber, pipewire-pulse and pactl)
#   mic.sh pulseaudio [P] PulseAudio, installed or unpacked in P. Its servers have speakers, as every real one does: SDL 3.4.22 crashes in SDL_strdup (SDL_pulseaudio.c, ServerInfoCallback) at one that has none
D=$PWD; T=$(mktemp -d); K=$1; P=${2%/}; L=$P/usr/lib/x86_64-linux-gnu; [ $K = pipewire ] || { M=$(dirname "$(find "$P/usr/lib" -name module-null-source.so | head -1)"); LIBS=$L:$L/pulseaudio:$M; }
in_it() { exec env -i HOME="$r" XDG_RUNTIME_DIR="$r" PATH="$P/usr/bin:/usr/bin:/bin" LD_LIBRARY_PATH="$LIBS" PULSE_SERVER="unix:$s" SDL_AUDIO_DRIVER=$K LANG=C.UTF-8 "$@"; }
one() { local n=$1 r=$T/$1 h=() s; mkdir -m 700 "$r"; s=$r/s
    if [ "$n" = nobody ]; then :; elif [ $K = pipewire ]; then s=$r/pulse/native
        in_it pipewire > "$r/server.txt" 2>&1 & h+=($!); for i in $(seq 40); do [ -S "$r/pipewire-0" ] && break; sleep .1; done; in_it wireplumber -p policy >> "$r/server.txt" 2>&1 & h+=($!); in_it pipewire-pulse >> "$r/server.txt" 2>&1 & h+=($!); for i in $(seq 40); do [ -S "$s" ] && break; sleep .1; done; sleep 1; (in_it pactl load-module module-null-sink sink_name=speakers sink_properties=device.description=Speakers) > /dev/null
    else printf 'load-module module-native-protocol-unix socket=%s auth-anonymous=1\nload-module module-null-sink sink_name=speakers sink_properties=device.description=Speakers\n%s\n' "$s" "$2" > "$r/pa"
        in_it pulseaudio -n -F "$r/pa" -p "$M" --daemonize=no --exit-idle-time=-1 --use-pid-file=no --disable-shm=yes > "$r/server.txt" 2>&1 & h+=($!); for i in $(seq 40); do [ -S "$s" ] && break; sleep .1; done; fi
    (cd "$D" && in_it timeout 60 ./mic_tests "$n") > "$r/out" 2>&1; echo "$n: exit $?" >> "$r/out"; [ ${#h[@]} = 0 ] || kill "${h[@]}"; }
one none & one nobody & one many & one play & [ $K = pipewire ] || one stops & [ $K = pipewire ] || one late & [ $K = pipewire ] || one silent "load-module module-pipe-source source_name=q file=$T/pipe source_properties=device.description=Quiet" & wait
cat "$T"/*/out; ! grep -q "BAD\|exit [1-9]" "$T"/*/out; r=$?; [ $r = 0 ] || tail -n 5 "$T"/*/server.txt; rm -rf "$T"; exit $r
