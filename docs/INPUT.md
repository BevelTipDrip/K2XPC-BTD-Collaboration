# Keyboard, mouse and controllers
Code: `runtime/src/kbm.cpp` (keyboard, mouse, menus, prompts, options), `hands.h`, `gpu/icons.cpp` (key caps), `input.cpp` and `ds4.cpp` (controllers), `port_menu.cpp` (options page). Functions of the engine that are answered natively: `tools/ppurecomp/hooks.txt`.

## How it gets in
Nothing passes through a controller. The engine asks a joystick object a few questions, and `kbm.cpp` hooks those functions (`orig_X` is the engine's version, `sub_X` ours):

| v1.00 | question | answer |
|---|---|---|
| 0x80578 | one update per logic tick | takes the state of keys and mouse for this tick; presses shorter than a tick are kept |
| 0x80D38, D80, DE0, E40, F08 | is action N down, pressed, released, how far, ignore it until released | from the bindings, `or` the controller |
| 0x80888 | movement | WASD: full value at once |
| 0x80A78 | looking | mouse counts |

Actions are the engine's own 55 (`EDeviceFunction`), so on foot, tank, exoskeleton and guns can have different keys. Windows side: raw input (`WM_INPUT`), scan codes (WASD stays a block on every layout), names from the layout.
SWITCH GRENADE (Z, `grenadeswitch`) is the engine's action 53, the d-pad down: frag or Teslite grenade in the last fight, where the game hands out both (found by logging which action a scripted d-pad down presses). A controls.txt from before it gets Z only when no other action on foot has Z.
Some actions are ours: 1/2/3 choose by the inventory group of the weapon in hand (data +0x70: 0 primary, 1 secondary) and press "next weapon" until it fits; a heavy weapon takes the primary's place in this game, so 1 and 3 lead to the same slot.
The wheel steps through a weapon's sights (weapon +0x188 of the list at data +0x1E0). Holding to aim sets the profile's own switch (+0x60) for the call; holding to sprint clears soldier +0x402 on release.
Crouching is held by the engine while its button is held (measured: the eye drops 0.38 m while C is down and comes back on release). CROUCH TOGGLE (`crouch_toggle 1` in

**Real-time cut scenes.** X on a controller skips them (Corinth Sands' landing, for one); START only pauses. With keyboard and mouse
Enter (either one) is X while a cut scene runs, held as long as Enter is (kbm_menu_pad). A cut scene is told by what the engine asks of
its joystick: function 12 but not FIRE (in play it asks for both; kbm.cpp, cut_scene). The skip reads the pad's X itself, not a joystick
function: pressing or holding function 12 did nothing. In play Enter stays unbound, since X would jump. The log says "kbm: a cut scene"
and "kbm: play". Checked: Enter at 55 s ended the landing scene and play began, as X does.

**SKIP on 1.29.** 1.29's intro page takes X only once a timer of 18 s (game time) has run; 1.01 took it at once. (Since 21 December 2026 the port's edit makes it half a second: LOADING is hardly ever seen.) The port's edit of
that page (port_menu.cpp, edit_intro, all 19 languages) reports the moment with ceTrace("PORTF"). Paused before it, the film's menu
shows LOADING with a bar filling in real time, drawn over the film's frames (pause_screen.cpp, flip_hidden) while the game runs on
unheard (audio_hush), since a frozen game would stop the timer too; Enter and X do nothing, Esc or START go back to the film. When the
timer runs out the menu becomes PAUSED with SKIP and the game stands still; SKIP then ends the film at once (measured: 0.1 s). Should
the report not come, 21 s of game time stand in for it. Dropped on the way: tapping X until taken (clicks), holding X (never taken),
ending the film's file (its player stalls), and a black screen over the wait.

**Movies.** X no longer skips the intro or the credits. START (controller) or Esc / the PAUSE key stops the movie and shows PAUSED with one entry, SKIP: X, Enter, Space or a click
skips, START, Esc or O goes back. The menu's background movie, the dummy and attract movies are left alone. The game's movie player has a dozen threads, paces pictures
by the sound and waits on conditions with 4 s time limits; stopping only the sound clock or only the decoders left it stuck. So the whole game stands still
(movie_pause.cpp): game threads wait at their next system or library call, sound ports and the game's clock stop (the time base, system time, sound block times),
and time limits of waits run on that clock, so none passes during a pause. Checked: after a pause the movie matched an unpaused run frame for frame; SKIP reaches the title.
**INPUT DELAY** (PC SETTINGS > CONTROLLER; REDUCED by default, ORIGINAL keeps the console's): the engine reads the stick once per 15 Hz logic tick and frames show a blend of two
ticks. Measured from the moment the game sees the stick to the first turned frame: 70 ms (38 to 105) original, 19 ms (6 to 26) reduced. Reduced integrates the stick
500 times a second with the engine's own response (dead zone 22 %, power 3.53, measured at five deflections) and speeds, as mouse counts; the late turn shows it in the next
frame and the engine is handed exactly that turn, so a turn is as large as in the original (1.30 degrees for 0.3 s against 1.17 or 1.46 depending on the ticks). Like the mouse
it leaves out the engine's smoothing and pull towards targets (+30C). Movement, firing and everything else still follow the 15 Hz ticks.
Tools: `KZ_LATENCY=1` logs input, shown view and flips; `tools/bench/latin.sh` measures (`KZ_TEST_RX` sets the scripted stick). The camera of each frame (0x68A048) is hooked through hooks.txt: it is also called directly at D24E4 (Corinth Sands), which an entry in the table
of indirect calls did not catch, so there the late turn was missing for mouse and controller alike. Corinth Sands now: 13 ms reduced, 76 ms original.
While aiming the engine slows looking down by the sights' zoom inside its smoothing (+30C), which the direct modes leave out; the counts handed to the engine now carry
the zoom themselves, as the late turn already showed them. Before, an aimed stick turn came out 2.2 times too large and jumped at every tick; the same held for the mouse,
which now also turns by the zoom while aiming, as the view between ticks did. Aimed, measured with R3: a 0.3 s turn is 0.52 degrees (original 0.47 to 0.59), and the view
starts moving 10 ms after the game sees the stick (original 64 ms; 0.004 degree threshold). Scripts can press `l3` and `r3` now (`AIM=1 tools/bench/latin.sh`).
**Aiming with the controller, REDUCED (15 December 2026).** On 1.29 the weapon's sights are found through +304 of its table (1.01: +2F8, which on 1.29 found nothing, so the factor stayed 1 and
the controller turned at hip speed while aiming: 2.5 times too fast). The sights' factor (0.4 for the rifle's sight) now slows the controller only, and its speed rises as the game's does: measured
with ORIGINAL, full deflection takes about half a second to the top speed (58 degrees a second), a small push gets there at once, and letting go stops at once; `stick_main` lets the value rise by
2.3 of the top speed per second. Degrees after 0.5 / 1 / 2 s at full deflection: ORIGINAL 13.2 / 43.0 / 103.0, REDUCED now 16.4 / 46.4 / 106.4 (60 ms earlier: the delay that REDUCED removes),
before 73 / 148 / 298. `tools/bench/adsrate.py NAME SAVE` measures (live pad word `rx/N` holds the right stick at N). The mouse is not changed: it is not slowed by the sights on 1.29.
**From the hip as well (16 December 2026).** The game's speed build-up is the same from the hip: measured with ORIGINAL (`AIM=0 tools/bench/adsrate.py`), full deflection reaches the top speed
(150 degrees a second) after about 0.4 s, 2.3 of the top speed per second, as aimed. REDUCED had gone straight to the top speed; now `stick_main` lets the speed rise the same way, aimed or not.
Degrees at full deflection after 0.2 / 0.5 / 1 / 2.5 s: ORIGINAL 3.5 / 30.7 / 105.6 / 330.6, REDUCED now 6.7 / 41.7 / 116.8 / 341.8 (the same curve about 70 ms earlier), before 28.9 / 74.1 / 149.0 / 374.2.
Small pushes reach their lower top speed almost at once, in both. The mouse is not changed.
INPUT DELAY applies to the mouse as well: ORIGINAL leaves out the late turn, so the mouse view moves with the game's 15 Hz ticks and their blend, as the console's view did;
its counts and the absence of the stick's smoothing stay. Measured from the first mouse movement to the first change of the camera: 4.5 ms reduced, 34 ms (5 to 68) original.
Before, the setting changed only the controller, so a mouse player saw no difference. `KZ_LATENCY=1` also logs the camera of each frame ("lat view").

**Input read just in time, REDUCED (21 December 2026).** The engine starts a frame when the GPU is done with the last one, reads the input for its camera, and its commands are complete
1 to 2 ms later. The queue thread starts on them only at the blank on which the engine's vertical blank handler (48F40) lets the frame go, so they waited: at 60 fps about 9 ms, at 120 fps 1.5 to 3.5.
Now the main thread waits right before the camera reads the input (`input_soon` in gcm.cpp, called from the camera hooks in kbm.cpp) until that blank, less the time from the camera to the game's
flip that 95% of the last 30 frames kept to, less a margin (0.4 to 3 ms, more when over 5% of frames come after their blank). The frame leaves at the same blank, with newer input. As NVIDIA's Reflex does.
Mouse and controller alike; ORIGINAL, UNCAPPED and `KZ_JIT=0` do not wait; `KZ_JIT_LOG` logs each frame. Measured with `tools/bench/latency.py` and `latgaps.py` (camera to the queue showing that frame),
1440p, Corinth Sands, flicks: 60 fps 13.7 -> 5.0 ms (input read 8.9 ms later), 120 fps 6.5 -> 4.7 ms (4.1 ms later). Frame rate unchanged (sands.py: 240 limit 215.8 -> 215.0 fps, noise; 120 limit 119.9 both);
at 120 fps frames come a little less evenly (99% 8.8 -> 9.2 ms), all well inside one refresh. No frames shown late during the flicks. Tried before and taken back: handing the engine's blank on later
(the flip moved, not the camera) and calling the flip handler later (the engine does not wait for it).
Not done: frames are flipped about 2 ms after the blank and the blank follows the monitor's, so with V-sync the picture still waits for the next refresh. Moving the engine's blank to just before the
monitor's could take up to most of a frame more; it needs measuring in a real window. `KZ_TIMELINE` shows "camera", "game flip", "lets a frame go" and "input wait".

**Vehicles, REDUCED (16 December 2026).** Tanks, exoskeletons and mounted guns turn by the mouse through the same 81F10 hook, but their camera (also vtable F72DF0, `vehicle_view` in kbm.cpp) hangs
on the vehicle, not on the soldier, so the soldier's late turn never reached it. Now, with REDUCED, the vehicle's view shows the engine's newest state instead of the blend of the last two, plus the
mouse movement since that state, times how far the vehicle turned per degree asked (learnt per camera from its own ticks; the tank's turret: about 0.23). Several cameras of this kind are worked
out per frame; only one whose states follow the mouse is changed. When a new state differs from the guess, the difference fades out over about 40 ms instead of jumping. Tested on the tank
(Corinth River save): steady turn, frame by frame 0.12 to 0.4 degrees for a steady 0.23 average, no tick steps. Exoskeleton and mounted guns: same path, not tested here (no save there).
`KZ_CAM_LOG=1` logs each vehicle camera per frame. ORIGINAL leaves vehicles as the engine has them.
Side to side only the tank is turned early (its controller, table F71D14, in the 81F10 hook): on exoskeletons and mounted guns the player found the early horizontal turn worse, so there the view keeps
the engine's own horizontal turning (the blend) and only up and down are shown early. Not measured: the player tests exos and guns.
**VEHICLE SENSITIVITY** (MOUSE AND KEYBOARD, second row; `vehicle_sensitivity` in controls.txt, 1..41, default 10): the turning speed for tanks, exoskeletons and mounted guns in place of MOUSE SENSITIVITY. Since 21 December 2026 it and `sensitivity` are 0.1..41 in tenths, and AIM SENSITIVITY (`aim_sensitivity`, 10..200 per cent, default 100) counts while the weapon's sights in use are not the first of its list (none).
controls.txt, the CROUCH row under SPRINT) turns a press into a held button until the next press; sprinting or jumping lets it go, a pause keeps it, another life or level starts standing.
Tested live: tap, tap, hold kept the player down, up, down.

## Aiming
- The caller multiplies the look value by the top turning speed (character data +0x2A8 for a soldier's heading, +0x74 elsewhere, +0x88 pitch), the sights' factor and the tick. The mouse is divided by exactly that: 0.005 degrees times sensitivity (1..41, default 10) per count, at any frame rate. Measured: 2000 counts = 100.000 degrees.
- In the tank the mouse did not turn the view: the looking hook (81F10) reads the turning speeds from a soldier at +10 of the controller, which a tank's controller does not have. Then the speeds last seen on foot are used, so a count turns by the same angle (15 December).
- The aim help and smoothing of the stick (+0x30C of the soldier's controller, +0x104 of a mounted gun's) is left out while the mouse is in use.
- **The game's logic runs at 15 Hz** and frames blend the last two states, so a mouse would lag about 100 ms. `camera_update` (camera object, 0x68A048, per drawn frame) adds what the blend lacks: all the mouse did until now minus the part already in the blend. Camera and mouse agree to 0.0001 degrees in every frame at 120 fps. The weapon is drawn relative to the camera and needs nothing.
- **Arms and weapon** hang on the soldier's matrix (a held weapon is *hand bone x soldier*, `sub_00187490`), and so does the camera. `sub_00678680` blends the matrix of everything that moves; for the player's soldier it then gets the same turn, about the eye, so the weapon keeps its place on the screen however fast the mouse is. The camera follows by itself and must not be turned again (`body_turned`). Until 14 Dec 2026 only the camera was turned and the weapon trailed by up to 100 ms. `KZ_CAM_LOG=1` logs both per frame.
- A shot uses the aim of the moment the button went down; the rest of the movement counts for the next tick.
- Movement and shots still happen on the 15 Hz ticks, as on the console.

**WEAPON SWAY** (`weapon_sway_reduced` in controls.txt). REDUCED from the first start (21 December 2026): without that line, as in a controls.txt from 1.0.3, it is REDUCED; SET TO DEFAULT gives REDUCED too. The weapon in hand trails behind its owner's turning: 190CB0 (called by 1911B0 and its versions for the kinds of weapons, all through tables) pushes two springs of the weapon's
model, sideways (+158) and up and down (+15C), with the turning speed times a factor of the weapon's AimLagSettings (its resource +120: +14 and +1C turning, +18 and +20 walking; docs/V129.md had the type, not the place). REDUCED sets all
four factors to 0 for the weapon of the player's soldier for the length of that call, while keyboard and mouse are in use: the weapon keeps its place in the view, one to one with the mouse (at first, on 21 December 2026, a fifth of the turning was left;
the player saw it linger). The walking animation, breathing and recoil stay. `KZ_SWAY`, `KZ_SWAY_WALK`: how much of each push is left, for tests. `tools/bench/sway.py` + `guntrack.py` follow the weapon on the screen.
**Aiming, REDUCED** (`arms_placed` in kbm.cpp): what one sees is a model of its own: bones (skeleton at +160 of the soldier's rep, the weapon's from bone 64 on) x the matrix at +170 x the place in front of the eye (160450, a quarter of the size), drawn by 1606F8.
Some weapons swing past their place when raised (part of the animation; the revolver 3.5 px of 720 for a quarter of a second), and walking swings the sights. While the sights are in use the weapon is held where it rests in the view, by adding what is missing to +170
for that call. The place is learnt per weapon and sights when nothing moves, and kept in `userdata/aim_rests.txt`. Shots, reloading, blows and weapon changes let go of it (more than about 9 cm away, or the fire key). The world's copy of the weapon (18CD20, hand bone x soldier) is not
what is drawn. `tools/bench/gunfilm.py` films any steps, `gunplot.py` draws the weapon's way over the screen. 22A588 does the same for the bodies one sees of others (their resource +2B0) and is left alone. `KZ_SWAY_LOG=1` logs the springs.

## Valves and charges
The console player holds L1 and R1 and turns the controller. Here both mouse buttons are held (the engine's actions GrabLeftHand and GrabRightHand, so they follow the player's own keys for fire and aim) and the mouse goes round in circles of any size, or left (anticlockwise) and right (clockwise) in straight strokes, or A and D are held. One circle is a third of a turn of a valve, half a turn of a charge.
- The wheel turns the way the mouse turns, clockwise or anticlockwise. In strokes the buttons have to be let go on the way back, as on the console.
- `Turning` tells circles from strokes by how much the mouse went up and down in the last third of a second, and follows the direction averaged over 80 ms, so that a trembling hand turns nothing. `tests/pad` draws circles of many sizes, speeds and shapes and strokes, in both directions.
- `Hands`: at the end of the reach the hands open, go back and take hold again by themselves. Without both buttons they are open and wait at the beginning.
- `sub_00120670` is the valve, `sub_00121DE8` the one who turns it, called during the valve's update; our values are written after its own. Controller +104 and +108 are 0 while a hand **holds on** and 1 while it is open. An earlier version had that the wrong way round, which turned valves into their stop.
- The hint's words are exchanged while `sub_000BF958` lays them out (every language: docs/LANGUAGES.md).
- Charges (Blood Meridian, 16 December 2026): the console shows "Hold" with the right grab button, then a hint to tilt the controller. With keyboard and mouse the second says "Tilt the mouse";
  with an Xbox controller the first asks for both LB and RB (the left stick only turns things while both are held, input.cpp) and the second says "Move the left analog stick". The texts were read from the
  game's English data (data_ps3.psarc, `build/runs/psarc.py`), matched whole so that other "Hold" hints stay; the rule list is in HOOK(000C49B0). Not seen in a test run: the player checks it at the charge.
- 17 December 2026: with the mouse the charge's "Hold" is always the port's own text with the right button (the engine's GrabRightHand, the aim key), in every language; the player found that the right button alone arms it.
- The sniper rifle (Salamun Bridge, Visari Square), with the mouse: "Press [button] to change zoom mode" says "Scroll [wheel] to change zoom mode" while SNIPER ZOOM IN and OUT are on the wheel (a cap of the wheel rolled either way, icons.cpp mouse 9; otherwise the key of SNIPER ZOOM IN stands for the engine's ZoomModeSwitch), and "Hold the wireless controller steady for increased accuracy" says "Hold the mouse steady". Seen in a test with the text forced on another hint; the two at their places not yet.
- Checked on 14 Dec 2026 in the first mission with the buttons held: the floodgate valve was turned anticlockwise, back clockwise to its stop, and then opened. A and D and strokes in this version were only tested outside the game, a charge was not tried.

## Menus
Keys work as the buttons the menus know: arrows or WASD, Enter or Space accept, Esc or Backspace back, Q and E for L1 and R1, X square, Z triangle, Tab select. What was down when a menu opened does nothing in it, and what is down when it closes does nothing in the game.
The cursor: every list entry (0x46B1A0), slider (0x471E10) and the button legend (0x4933D8) reports its place while it is drawn; the function that gives the menu its buttons (0xAFC370) chooses the entry under the cursor in the same frame with the engine's own function (`choose_entry`: a widget's +10 is the id of its tag, 484570 finds the tag, 490510 chooses by number and P(11F2520) asks for the click sound); a list to the side is entered with a press. Left button accepts, works the arrows of value rows, drags sliders, and works on the legend; right button goes back; the wheel moves the selection. The pointer is a real Windows cursor, shown only while a menu is drawn.
- Only the tip of the cursor counts. A row answers as far as its bar would light up (since 21 December 2026; before, only its words did, and the strips between two rows were dead). In taller entries only what can be seen counts: the words (label +C8 width, +100 place, alignment in its text at +E8), boxes, pictures and sliders, collected while the entry is drawn (`seen_parts`). Entries that were not drawn in this frame (+64) do not answer: the lists of pages one has left stay in memory and used to. `tools/bench/mb.py` draws these boxes over pictures of the menus.
- A tall entry in a list that does not listen is the description of a mission; it is no button.

## DualSense (PS5 controllers), 16 December 2026
`ds4.cpp` reads DualSense and DualSense Edge controllers (054C:0CE6, 0DF2) as themselves, over USB and Bluetooth, beside the DualShock 4: its input report (0x01 over USB, 0x31 over Bluetooth with one byte more in front:
sticks 1-4, triggers 5-6, buttons 8-10 with the DualShock 4's bit meanings, gyro 16-21, accelerometer 22-27), its factory calibration (feature 0x05, the layout `ds4_parse_calib` reads for USB; reading it also switches
Bluetooth to full reports), and its own output report (0x02 over USB, 0x31 over Bluetooth with sequence, tag and CRC): the PS3's two motors on the compatible vibration (right on/off, left by strength), the light bar
dim orange, the player 1 light. Create or a touch pad click is SELECT, Options is START. The prompts are the game's PlayStation ones. Its sensors turn valves and arm charges as a PS4 controller's do.
Checked: 30 decode checks in `tests/pad` (USB and Bluetooth layouts, every button, triggers, sensors); live on a DualSense over USB: found as PS5, sticks resting at 126-132, accelerometer flat on the desk 400 (1 g = 399),
no yaw. Not checked: buttons pressed live, rumble felt, Bluetooth on real hardware. The launcher reads XInput controllers only.

## Prompts
In the game an icon is looked up by action (0x289410), button (0x289390) or stick (0x289488) on a 1024x512 sheet of HUD pictures. While keyboard and mouse were used last, the lookup returns key caps that stand in the empty part of a copy of that sheet, four times as fine, which the renderer uses instead (`gpu/icons.h`). The grenade tab and the two "turn the controller" pictures are replaced in place.
**Xbox controllers (16 December 2026).** While an XInput controller was used last (`pad_xbox_prompts`, input.cpp; before any is used: when no PS4 controller is connected), the copy of the sheet carries
Xbox buttons of our own drawing (gpu/icons.cpp `draw_pad`, in the dark style of the game's caps) over the game's PlayStation pictures, at the same places and sizes, so the game's own lookups find them
unchanged: the 16 buttons (slots 0..15: triangle, circle, cross, square, L2, R2, L1, R1, START, SELECT, L3, R3, d-pad; Y, B, A, X, LT, RT, LB, RB, MENU, VIEW, LS, RS, the d-pad stays), both sticks,
the greyed and large L1/R1, the grenade tab and the two "turn the controller" pictures (the left stick with an arrow round it: an Xbox controller turns valves with LB+RB held and the left stick).
Menus: `[A]`, `[B]`, `[Y]`, `[X]`, `[LB]` .. as text (the d-pad keeps the game's picture); the valve hints say "turn the left stick". A PS4 controller keeps the game's own pictures. `KZ_PROMPTS=xbox` or `=ps`
forces one for tests. Checked in pictures: "Press RB to Fire", the RT on the grenade tab, the pause menu's `[A] SELECT [B] BACK`; keyboard and PlayStation prompts unchanged. A hint laid out while
the keyboard was in use keeps pointing at its key cap, which the Xbox sheet does not carry, until the game lays it out again (seen only when switching in the middle of a hint).
In menus `<buttonimage name=ok>` becomes `[ENTER]` (0x2D1888). "PRESS START BUTTON" on the title screen is plain text and unchanged: Enter or a click does it. `KZ_ICONS_OUT`, `KZ_CURSOR_OUT` write the pictures to a file.

## Settings
PC SETTINGS > MOUSE AND KEYBOARD, saved in `userdata/controls.txt` (readable, one `action key` per line). Choosing a key takes it from another action of the same group (on foot or vehicle); Delete leaves an action without a key, Esc cancels.

## Tests without a window
`KZ_KBM="12:w~2,15:look/400/0~1"` holds keys from a time on and moves the mouse by counts per second; `KZ_KBM_LIVE=file` takes words from a file: key names, `look/x/y`, `cursor/x/y` (1280x720), `goto/x/y`, `path/x/y/x/y..`, `circle/RADIUS/HZ` (negative: anticlockwise), `face/x/y`, `give/NAME` (a weapon), `quit`. `KZ_KBM_LOG=1` says what happens, `KZ_CAM_LOG=1` logs camera against mouse per frame, `KZ_TEST_UNLOCK=1` opens every mission for that run, `KZ_RAW_TEST=1` logs raw input even without focus. `tests/pad/run.sh` checks circling and the hands.
