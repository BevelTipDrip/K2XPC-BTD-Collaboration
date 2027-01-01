# Voice chat

In an online match whoever is near you hears you, enemies too. It is **off** until you switch it on, for hearing as well as for talking.

| | |
|---|---|
| F7 | on, off |
| T, held | talk to everybody within 40 m, the 8 nearest at most |
| Y (Z on German and Swiss keyboards), held | radio to your own side, wherever it is |

**To mute somebody:** pause menu, OPTIONS, MUTE PLAYERS. Everybody who is here and has voice chat is on the page, whoever you heard last at the top; pressing a row mutes that player or lets you hear them again. They are not told, and still hear you. It is kept by name, in `userdata/voice_muted.txt`, for later matches too; somebody who changes their name has to be muted again.

What voice chat says in the game is in the game's language. The launcher is English.

Keys are places on the keyboard, and the program names them as your keyboard does. T and Y can be changed: PC SETTINGS, MOUSE AND KEYBOARD. If you give F7 to something else there, voice is switched in the launcher only (and with the back buttons of a Steam Deck). In the launcher, MORE, VOICE CHAT has the same switch, the loudness, the sounds of the two sides, a third state in which you only hear, and CHECK YOUR MIC: hold the button, speak, and hear yourself as the others do.

On the screen you see "YOU" while you talk, and the names of those of your own side who are talking. Enemies are only heard. When you are shot your voice breaks off; lying wounded you can press again and call.

- **The microphone** is open only while voice is on, during a match, with somebody else in it, and up to four seconds longer; and in the launcher on the page CHECK YOUR MIC, when you go there. Nothing is recorded or kept. Only what is said while the key is held is sent, and only to those the key is for.
- **When in doubt nothing is sent.** Not what was said before the key was down (the first few hundredths of a second after it are lost for that), nor while a menu is open or another window is in front, nor later when the connection was away for a while. A controller's button that was held into a menu has to be let go first.
- **The microphone you chose** is the only one that is opened. If it is unplugged, voice pauses and says so until it is back or you choose another one. If you chose none, it follows the system's default one.
- **Off** means off, at the next start too: such a copy sends nothing it did not send before, and nobody sends it voices.
- **Without online play** none of this runs.
- **Controllers:** the d-pad's up, held for 0.3 seconds, talks to those near you. A shorter press goes to the game when you let go, so SHOW DIRECTION and the zoom of a sniper rifle work as before. This is only so while voice is on, during a match, on your feet; if your own layout has something that is held on that button, it stays the game's. No radio and no switch there: the launcher switches voice on.
- **Steam Deck:** R4 held talks, L4 held is the radio, both together for a second switch voice on or off. While both are held nothing is sent. They do nothing until voice was on once. If you gave one of them another job in Steam, that job stays and ours keeps out: K2XPC notices when another button or key always goes down with it. It cannot notice a job that presses nothing, such as switching the motion sensors.
- **Linux and Steam Deck:** built in, tried without the game. See above for the Deck's buttons.

## How it works
- `peers.cpp`: which copies in the match understand messages of ours, and what each can do. An old copy never gets one.
- `voice.cpp`: who is where, who gets a voice, the queue of each speaker, loudness and direction. Voices are Opus, 20 ms each, 24 kbit/s, about 50 packets a second while somebody talks. They go through the match server; no player learns another's address.
- `voice_pad.h`: the buttons of controllers. The Deck's back buttons are read from its own reports beside Steam (`linux/src/steam_hid.cpp`), without Steam through SDL.
- `voice_gate.h`: takes away the noise between the words before anything is sent, as the filters would bring it up to the loudness of the voice. It learns the room while the microphone is open, and costs 60 ms. In a pause nothing is sent; only that the key goes down and up is said. Not removed: noise under the words themselves, and other people's voices in the room if they are less than about 24 dB quieter.
- `voice_filter.h`: the helmet of the Helghast, the radio of the ISA and that of the Helghast. Both radios are fitted to the game's own, and around both is the same short tone at the beginning and the end and a little static in between. A tone comes only where somebody begins or ends as a radio: not in the middle of a sentence when an ISA player crosses the 16 m, not for the next one while somebody else is on the radio, and not at every one of many short presses.
- `mic.h`: the microphone. `mic.cpp` is the same everywhere, `mic_windows.cpp` is Windows' part, `linux/src/mic_linux.cpp` Linux' (SDL 3: PipeWire, PulseAudio or ALSA).
- `mic_check.cpp`, `launcher_online.cpp`: the launcher's page. PLAY leads to it by itself when voice is on and the microphone was never tested on this PC. The player did not choose the page then, so the microphone is only named and stays closed until TEST MY MIC is pressed; PLAY WITHOUT TESTING goes on.

Linux knows a microphone by its name, as SDL numbers them anew at every start. Two of the same name are "name#1" and "name#2" while both are there; with one of them gone the other is not taken for the chosen one. If both are unplugged and come back the other way round, that cannot be told. It cannot be told why one does not open, so whatever is there and gives nothing counts as refused by the system.

**Known, on Linux with PulseAudio:** SDL waits for the next piece of sound before it closes a microphone. If none comes any more, that waiting never ends. It is done on a thread of its own, so nothing else waits, but that thread and SDL's memory for the device stay until K2XPC ends. One for each such microphone; the same device is not opened again meanwhile. Seen with PulseAudio only; a Steam Deck has PipeWire.

What was chosen is in `userdata/voice.txt`, always written as a whole. When a match ends the log has one line about it: whether voice was on, how much was sent and received, how many of the others could hear. No names in it.

## Tests
`KZ_VOICE_BOTS=20` with online play on opens MUTE PLAYERS in a SKIRMISH as well: the bots stand in for players, and 19 more rows are made up. `bash tests/voice/run.sh SPEECH.f32` needs no game, and no microphone is opened. `tests/voice/launcher.sh` goes through the launcher's page off screen. SPEECH.f32 is any speech as 48 kHz, one channel, 32-bit float: `ffmpeg -i speech.wav -ar 48000 -ac 1 -f f32le SPEECH.f32`.

On Linux: `bash linux/build.sh build/linux/voice_tests build/linux/mic_tests`, then the same `voice_tests SPEECH.f32 1` (2, 3) there, and `linux/tests/mic.sh pipewire` or `pulseaudio` for the microphone. `back_tests pipe` and, on a Deck, `back_tests deck` try the back buttons. `mic.sh` starts sound servers of its own with pretended microphones that are plugged in and out.

**SDL 3.4.22 and PulseAudio:** the sound of a microphone could come later and later. `linux/sdl.sh` puts in the two lines that end it (`linux/sdl/pulse_recording.patch`, as in SDL's main branch); `mic.sh pulseaudio` notices an SDL without them. PipeWire, which SDL takes first, is not affected.
