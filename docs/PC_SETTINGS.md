# PC SETTINGS in the main menu; PC DISPLAY, GRAPHICS, MOUSE AND KEYBOARD, CONTROLLER and MODIFIERS in the pause menu's OPTIONS
Code: `runtime/src/port_menu.cpp` (menu), `port_settings.cpp` (values), `gcm.cpp` and `display_sync.cpp` (frame rate), `gpu/state.cpp` `backend_height` (resolution).

## The menu
The engine's menus are SVML pages with Lua scripts, packed per language in `LocalCachePS3/lumps/<Language>/CachedJspMainMenu.core` inside `data_ps3.psarc`. The disc is never changed and no game data is shipped:
when the engine opens the archive, `port_menu_overlay` unpacks the 19 packages, adds the entry, the list and a few script functions to the main menu page, and presents them as if they stood behind the end of the archive
(`ArchiveOverlay`: changed table of contents plus appended data). Each edit must match exactly once, otherwise that package stays as it is and the log says so. `KZ_NO_PORT_MENU=1` turns it off.
- Package layout: a table of object sizes, then the objects. A page is {varint size, string}; a string is {FE, u16 length} or {FF, u32 length}; the main menu page is written back in the long form, because with the controls list it is longer than 65,535. Compiled scripts further on are aligned to 4, so the page grows in steps of 16.
- The menu exists twice: in the packages, and as 18 files `Interface/SVO/SVML/<language>/kin/menu/mainmenu.jsp`, from which it comes after the game went online. Both get the additions. The files need a second block each, so the block table grows and what stood behind it moves to the end.
- The pause menu is another page, `kin/menu/campaign/options.jsp`, in `CachedJspIngameSP.core` and in 18 files of its own. GRAPHICS is the fourth entry of its OPTIONS; `gfx_list` and `gfx_functions` write the same rows and scripts for both menus.
- The pause menu of a match is a third page, `kin/menu/online/game/options.jsp` in `CachedJspIngameMP.core`, nearly the same as the second: `edit_paused` writes both. Different are the numbers of three tags and that RESTART is missing (`edit_pause`, `edit_match_pause`).
- **Some files are in the archive under two spellings** (`Lumps/English/CachedJspIngameSP.core` and `lumps/English/cachedjspingamesp.core`) with the same data; the engine ignores case and takes either. Both entries have to be changed: changing only one, with its block sizes in place, gave the other one broken data and the game's unpacker (SPU elf05) stopped while a mission loaded.
- A package that needs one block more than before gets new places for its block sizes at the end of the table.
- Pages whose script text changed are compiled by the engine from the text.
- The engine caches parts of the archive in `/dev_hdd1/BCES00081/fios`. `fs_cache_dir` keeps a checksum of the additions beside that folder and empties it when they change; otherwise the old menu comes from the cache.

Scripts talk to the port through `ceTrace`, which does nothing in the retail game.

**The pages DISPLAY and GRAPHICS** (`listPortDisplay`, `listPortGraphics`; in the pause menus the first is called PC DISPLAY, since the game has a DISPLAY of its own) have one row per entry of `settings` in `port_settings.cpp`, in the style of the game's own button mapping (`ArrowedListbox`): `< 1920X1080 >`. Each value is a list with a single entry whose caption the port changes; left and right never reach the list but
`kbm_menu_side`, which also repeats them while they are held. `PORTD`: was left or right pressed, `PORTG2`: move row 2 that way, `PORTT2`: its text, `PORTR`: the angles of the console again. This dialect of Lua ignores new globals, so the page asks `IsVisible()` of its list instead of keeping a flag.
The controls page (INPUT.md) uses `PORTK5` (row 5 pressed), `PORTV5` (its value as text), `PORTC` (did a value change), `PORTS0.2` and `PORTs` (mouse sensitivity), `PORTW0.2` and `PORTw` (vehicle sensitivity, the second slider; the action rows are numbered after both). Its rows come from `kbm_row_label`.

**The controller page** (CONTROLLER) is another list of the same kind, `listPortPad`, with the rows from `GFX_PAD` on (VIBRATION, INPUT DELAY). DISPLAY has the rows before `GFX_QUALITY`, GRAPHICS those from there to `GFX_PAD`; `GD` sends
Below the dead zones it has CUSTOM CONTROLS and its rows (remapping, sliders, presets): INPUT.md, last section.
their numbers counted over all lists. The pause menu's OPTIONS had places for six entries (`item0` to `item5`, tags 10 to 15); ours add a seventh, `item6`. An entry without a place stops the page's script.

## SHADOW QUALITY, SHADOW DISTANCE, STEADY SHADOWS, LEVEL OF DETAIL and CHARACTER DETAIL
**SHADOW QUALITY** (`shadows` in port_settings.txt): AUTO (0: the maps grow with the picture, as always; the default), 1024 (ORIGINAL), 2048, 3072, 4096, 4096 SOFT (stored as 4097, `SHADOWS_SOFT`; issue 174). RENDERER.md, "Shadow maps of their own size" and "Soft shadows of the sun".
**SHADOW DISTANCE** (`shadow_distance`): 50 to 300 % on a slider, 100 % is the console's (`shadow_range.cpp`). How far from the eye soldiers, vehicles and loose things throw shadows; beyond it buildings and scenery keep the shadows of the level's light. The engine's sun (SunLight, vtable FB211C) holds how many steps there are (+104, at most 4) and where each ends (+110, metres): 3 steps to 40, 50 or 60 m in most levels, 4 to 100 m on the train. PPU and SPU programs read it every frame, so changing the numbers is all it takes; `lights` does it before the renderer sorts its lights (5104A0). Longer (since 29 December 2026, after 1.1.5): every step ends that much farther away, 8, 20 and 60 m become 24, 60 and 180 m at 300 %, so the places where a shadow turns coarser move away from the player. Up to 1.1.5 only a step behind the last was added, and nobody saw a difference (issue 160). A map then covers more ground: `sun_blur` in `gpu/pipeline.cpp` keeps its blur as narrow on the ground as at 100 %, as far as the map is fine enough, and SHADOW QUALITY AUTO takes larger maps, up to 4096. With 1024 chosen by hand, near shadows get softer. Shorter: only the last ends earlier. Indoor sections without a sun do not change.
**STEADY SHADOWS** (`shadow_steady`): OFF (as on the console, the default) or ON. The sun's maps (at the flood gate they end at 8, 20 and 60 m) each blur by the same number of texels, so on the ground by more in every farther one, and not evenly around the middle: at 8 and 20 m an edge changes its softness and its place as the player walks (issue 160). ON gives the farther maps the nearest one's blur on the ground: `sun_blur` in `gpu/pipeline.cpp` makes the sample offsets smaller in the 12 pixel programs of the sun, never closer together than the console's number of texels. So SHADOW QUALITY decides how much is left: 4096 best, 1024 nothing changes. Same samples, same draws.
**LEVEL OF DETAIL** (`lod`): 50 to 300 % on a slider, 100 % is the console's. The distances at which scenery changes to a simpler version, or ends, are that much longer or shorter (`detail_view` in `spurs.cpp`). Above 100 % the pieces of a building that is detailed only because of the option are not hidden one by one at the edges of windows and doorways (`detail_got`, issue 164). Soldiers do not go by it: at 1 %
in a test all of them were still drawn; they have the next row. The slider is the game's own (`_SliderMedium`), `GFX_SLIDER_WIDTH` in `kbm.h` tells the mouse which one it is; left and right move it by a step and stop at the ends. `PORTl`: where it stands.
**CHARACTER DETAIL** (`character_detail`, issue 173): 100 to 300 % on a slider, 100 % is the console's and the default. How far from the eye soldiers keep their finer models: the console changes them at 5, 10 and 15 m, 300 % at 15, 30 and 45 m (`soldier_detail.cpp`, `sub_004654A0` replaced). The vertices of a frame go to 22.5 MB
in 90 pieces, as on the console; while one frame needs more than 52 of them the option steps back towards 100 %, at 68 it does nothing. Cost at 300 %: the triangles of soldiers and their shadows rise by about a third of the whole frame's; RTX 3080 and i7-13700KF at 1440p without a limit within the noise (about 295 frames per second), processor time of all threads +9 %; Steam Deck in the landing at Corinth Sands +0.42 ms +- 0.22 a frame (11.1 ms), 4 %.
Tests: `KZ_SET_LIVE=FILE` (not in the package's exe) applies lines like `lod 50` put into FILE at once and saves nothing; `tools/bench/options.py` measures several settings in one run with it.

## HDR (25 December 2026)

Three rows on DISPLAY after SATURATION: `GFX_HDR`, `GFX_HDR_WHITE`, `GFX_HDR_PEAK` (`hdr`, `hdr_white`, `hdr_peak` in port_settings.txt; 0: AUTO). HDR.md. The list is as high as its rows, but at most 13, what the panel holds; then it scrolls.

## SATURATION (24 December 2026)
On DISPLAY, below FPS COUNTER (`saturation`): 0 to 200 % on a slider in steps of 5; 100 % (ORIGINAL) is the game's own picture and the default. It works at once on everything the game shows, menus, films and loading screens too; the FPS counter and trophy pop-ups are drawn on top, unchanged.
At 100 % the frame is copied to the screen exactly as before, no extra work. At any other value `gpu/saturation.cpp` lets it be drawn with `glsl/saturation.frag` in the place of that copy: the brightness (BT.709) stays, the distance from grey is multiplied; a colour the screen cannot show is taken only as far as it goes, so hue and brightness do not change.
A second slider in the list has the next width (`GFX_SLIDER_WIDTH` + its place in `gfx_slider_row`), by which the mouse knows it; `PORTl<row>`: where it stands. Tests: `KZ_SATURATION=n`; `tools/bench/saturation.py` compares pictures of a real window (`KZ_SHOT` pictures are taken before the effect and do not show it).

## MSAA and the post effects
MSAA (GRAPHICS): ORIGINAL (the console's two samples with its filter), OFF (one sample, since 22 December 2026), 2X, 4X, 8X (RENDERER.md). OFF is not faster. AMD cards that misread multisampled depth (RX 6600, RX 6800 XT and their relatives) show OFF and pass over the values that would bring the lines back. POST EFFECTS RESOLUTION (ORIGINAL 640x360, up to the size of the picture), and MOTION BLUR,
DEPTH OF FIELD, BLOOM, LENS REFLECTIONS, FILM GRAIN, COLOR GRADING, VIGNETTE, each ON or OFF (POST.md). All of them take effect at once, also in the pause menu. ORIGINAL and ON are what the game does.
**First launch** (no `port_settings.txt`): 1920x1080, FRAME RATE MONITOR (the monitor's refresh), CUTSCENE FRAME RATE UNLOCKED (cut scenes at that rate too; since 19 December 2026, when their crash was fixed), post effects at 1920x1080 (never more than the resolution), MSAA ORIGINAL, every effect ON, BORDERLESS. Settings missing from an older file take these too.

## FPS counter
FPS COUNTER (GRAPHICS, below FRAME RATE): OFF, FPS (frame rate of the last half second and its average frame time), DETAILED (also the 1 % low and the longest frame of the last
3 seconds, and a bar for each of the last frames, newest at the right; the top line is twice the usual frame time, longer frames are red). The times are those of the flips.
`gpu/counter.cpp`: a thread draws the panel four times a second with Direct2D at the size of the window's picture (Bahnschrift Condensed, the menus' dark panel and red bar);
it is laid over the picture top right when the frame is presented (`overlay.frag`, a render pass on the swapchain image), so F9 pictures, KZ_SHOT pictures and the pause
screen do not have it. Runs without a window have no counter. Checked by screen captures in a window: it reads 204 where the flips measured 203.

## Display mode
DISPLAY MODE (GRAPHICS, first row): WINDOWED, BORDERLESS (default: a window over the whole monitor) or FULLSCREEN. In both of the last the window covers the monitor; the swapchain then says
VK_EXT_full_screen_exclusive DISALLOWED (BORDERLESS: Windows composes it, switching away is instant) or ALLOWED (FULLSCREEN: the driver may give the monitor to the game alone). Taking it explicitly
(APPLICATION_CONTROLLED, `vkAcquireFullScreenExclusiveModeEXT`) was refused by NVIDIA's driver 621 with VK_ERROR_INITIALIZATION_FAILED, also with the window at full size and in front; the driver
says it can (`fullScreenExclusiveSupported`, logged). Whether it did in a session is not visible to the game. A change applies at once (`display_mode_changed`). F11 and Alt+Enter switch between a
window and the chosen kind for that run only. `KZ_FULLSCREEN=1` (older start scripts) makes WINDOWED borderless for a run.

## Vibration
VIBRATION (CONTROLLER): OFF keeps the motors of PS4 and XInput controllers still (`cellPadSetActDirect` sends zeros; the game is told it worked), stops them at once when switched off, and the
system setting the game can ask for (0x0156) says off.

## ACCESSIBILITY (30 December 2026)
A page of its own (`listPortAccess`, rows `GFX_ACCESS` up to `GFX_CHEATS`): fifth of PC SETTINGS, eighth of the pause menus' OPTIONS. The main menu's list had six places and PC SETTINGS now has seven entries: `itemMainmenu6` is the seventh. With too few places the page's script stops halfway, the last entry is missing and the old list stays visible under every page.

**HEAD BOB** (`head_bob`, 1 ON as on the console and the default, 0 OFF; `head_bob.cpp`). The logic's camera does not bob: it stands 153 cm above the feet, 115 crouched, and shots go by it. The drawn camera sits on a bone of the drawn soldier, so walking carries it up to 11 cm up and down, 3 to the side and 1.6 degrees of roll, and reloading, throwing, hitting and landing tilt or drop it further.
`sub_000E5978` (vtable +68 of the soldier's representation) says where the drawn camera is, after the pose and before the weapons are placed. With OFF the soldier is moved as a whole at that moment, until the camera is where the logic has it: arms and weapon keep their places on the screen. It comes and goes over a quarter of a second, takes at most 15 cm and 8 degrees, crouching is smoothed, and it only works while the player looks around on foot (not in scripts, ladders, vehicles, cut scenes). Explosions still shake the view. `KZ_BOB_LOG=1` logs each frame.

Looking around is never touched: sideways the view stays as it is drawn, up and down it takes the look angle itself (`looking_up`, kbm.cpp), and only height, place, roll and the animations' own nod are held still. The logic's camera must not be used for these two: it is placed before the soldier turns in the same step, so while turning it points up to 1/15 s behind him, and it follows up and down by 10 degrees a step at most. The first build copied it, and the view swung by up to 7 degrees while turning. `build/runs/looks.sh`, `flick.sh`, `sticks.sh` with `smooth3.py` measure it.

**VIBRATION STRENGTH** (`vibration_strength`, 0 to 100 % in steps of 5, 100 the default): both motors get that share. The game only switches the small motor on and off; controllers take a strength for it, but a PS3 controller does not: its small motor runs from half the strength on. 0 % is the same as VIBRATION OFF on the CONTROLLER page, and each shows the other; switched on again there, the last strength is back. `KZ_RUMBLE_LOG=1` logs what was asked for and what was sent.

## MODIFIERS (called CHEATS until 31 December 2026)
Only the page's name changed. The settings (`cheat_..`), `listPortCheats`, cheats.cpp and the second save folder `-CHEATS` keep their names: players have settings and saves with them.

`listPortCheats`, rows from `GFX_CHEATS` on (cheats.cpp). In the pause menus it is the eighth entry of OPTIONS and stops before `GFX_LEVELS`: what is unlocked is only chosen in the main menu. No new hook, so nobody rebuilds the game code: four functions the game calls through tables only get ours in front (`cheats_init`, which first looks whether they are what they should be). Most of it is the engine's own, left over from its makers' tests.

| Row | How |
|---|---|
| INFINITE AMMO | Every tick the engine tells each gun the player carries whether ammunition is endless (253E18 to 19B5B0). The counter shows the infinity sign by itself. NO RELOADING also keeps the magazine full. The reserve is kept as it was: the engine would make it two magazines, or add up what is left in a flamethrower |
| INFINITE GRENADES | The same question at the function for what is thrown or placed (A9AC14) |
| GOD MODE | Profile +54 = 1, "cannot die", also in a vehicle; what a hit takes is given back in the same tick, so blood, shaking and sounds stay. That is WITH HIT EFFECTS. NO HIT EFFECTS writes 2, "hits do nothing": the engine drops the hit before it takes anything, throws blood on the screen or jolts view and weapon (its own test, CE7A0). An explosion close by would still shake the picture, so `effect` in cheats.cpp takes the players off the shake an effect (38EEA8) puts into the engine's list; the shake of the player's own weapon and of scenes stays. Who falls 40 m for more than 3 s has left the level and may die. The field is part of the save: `cheats_clean` writes it as 0 |
| CROSSHAIR ON ELITE | 29A768 draws the crosshair; a weapon's resource has HideOnHighDifficulty (+25), which says no while it runs. DISPLAY CROSSHAIR still turns it off |
| M82 MAGAZINE FLIP | `m82_flip`, reload_flip.cpp, GitHub issue 188 by Ash01Live. Every second reload of the M82, beginning with the first, turns the taped double magazine round and puts its other end in; sounds follow. The animation is made from the game's own once (1.4 ms, 110 KB) at the first such reload; nothing of the game is changed on disc. OFF: with the next reload everything is the game's own again |
| UNLOCK ALL LEVELS | 84040, "is everything unlocked", says yes |
| UNLOCK ELITE DIFFICULTY | `campaigndifficultyselect.jsp` asked the same question; it now asks `PORTY`, so that levels and Elite are separate |

**Not in online play.** From the sign-in at a server to the sign-out, and in every match with other players, the first four do nothing, whatever is set, nor does M82 MAGAZINE FLIP, and MODIFIERS is grey in the pause menu (`net_online` in net.cpp). The settings stay and count again in the campaign and in SKIRMISH. AIM ASSIST and GYRO AIMING are off there too (ONLINE.md).

**Two campaigns.** With either UNLOCK on, saves go to `<name>-CHEATS` (`cheats_save_dir`), which begins as a copy of the player's. The switch happens in the main menu once the game is not saving (`PORTA`, polled by the page): the campaign part of PROFILE.DAT (B98 to 5B0D and bit 0 of 5B0E) is read from the other folder, settings stay, CONTINUE is looked up again (`MC()`), and the game saves. With both off the player's own campaign is back, byte for byte; the other one is kept for the next time. Without a save of one's own yet, the campaign is how the profile was before the first save was read. A save that does not fit is left alone and named in the log.

For tests: `KZ_CHEAT_LOG=1` writes health, magazines and grenades twice a second; `section.py` takes `DIFF=3` for Elite; `trophies.py` takes steps like `set:cheat_levels=1` with `KZ_SET_LIVE`.

## SKIRMISH: the options of Create Match, up to 31 bots (24 and 31 December 2026)

`edit_skirmish()` in port_menu.cpp adds to `botzonecreategame.jsp` what the multiplayer page has: BOT FACTION, FACTION BALANCING, FRIENDLY FIRE, ENEMIES ON RADAR, BADGE COMBINATIONS, WEAPONS (12, ON or OFF), the five game types with minutes or OFF and their limits, SET TO DEFAULT; and a 16th bot. The defaults are the game's own. What differs from them is kept in `userdata/skirmish.txt`.

- The page asks for its values through `ceTrace("PORTB5")`, sets them with `"PORTB5=2"` (weapons from 100 on); `rule_call()` answers.
- **A rule of the engine's pages**: a tag's number may not be larger than the number of tags before it, or the page crashes (490A48/490B50). `list:Clear()/AddItem()` only reuses rows that the page has.
- **16 bots**: the engine stops at 16 fighters in all (2DAAB8), so with the player only 15 joined. skirmish.cpp replaces 2DB4C0 and 2DB590 through the function table (no rebuild of the game code) and leaves the player out of that count, only when 16 bots are wanted. 17 fighters: one side has one more.
- **17 to 31 bots** (31 December 2026, GitHub issue 191: 16 bots and the player are 9 against 8): the page's list goes on to 31, `SetMaxPlayerCount` gets the next even number of places, 32 at most, and the same function in skirmish.cpp fills up to the number wanted. 31 bots and the player are 16 against 16, the 32 places of the online game. With 15 or fewer nothing changed.
- Checked: with 1 bot the match settings are byte for byte those of the game's own page; all 16 languages; matches of all five game types; a match to its end, the vote, the next map; on the Deck 60 fps. The six maps of the map packs with 16 bots: a minute of each match, all bots in, spawning, capturing and killing (24 December 2026). Not checked: a match longer than 7 minutes.
- **Until the player chooses** everything is as on the game's own page, with 1 bot.
- **The rules did nothing in 1.1.0** (GitHub issue 114, fixed 26 December 2026): the match got WEAPONS and BADGE COMBINATIONS, but the engine asks 7D678 ("is this the offline match with bots?", kind of network 5) in 22 places and then takes nothing as locked by rank **and nothing as taken out by the match**.
  Its functions call each other directly, so skirmish.cpp stands around them where tables lead (no rebuild of the game code): the character page's IsWeaponDisabled, IsAbilityDisabled, IsBadgeDisabled, IsBadgeCombosDisabled, and a bot entering the field (A3118 with +152 and +268 at 1), run with another kind of network for the length of the call. The player's own choice is gone over before he enters, since the engine would lock weapons by rank as well; his profile keeps what he chose.
- **RANKS AND UNLOCKS** (`ranks` in skirmish.txt, OFF at first; 30 December 2026, GitHub issue 144): Skirmish with the ranks, ribbons, medals, unlocks and multiplayer trophies of the online game. Nearly all of it is the engine's own; it only leaves the offline match out (7D678) or waits for a server. In skirmish.cpp and `edit_match_end`, `edit_match_quit` (port_menu.cpp):
  - **Locks**: IsWeaponLocked, IsAbilityLocked, IsAbilityComboLocked (A67720, A67740, A67844) and the player's equipment (A3118) count as online while the option is on. They read the rank points (+A54) and ribbons (+A6C, 24 of them) in the player's profile. Bots are not held to it. OFF: everything is free, as before, and nothing earned is lost.
  - **Booking**: after a match, and when a player quits one through the menu, `ceTrace("PORTZ")` calls the engine's way for a player who is not signed in (2E0AA8): ribbons from the match's numbers, points (times 1.5 for the winners), wins, trophies for wins, then the medals' trophies (9C258). The processor (F09940) lacks the table of ranks (+B4), which only a start with a server hands to it, so we lend it 2C7E78's. The score at the client (+E4) is set to the profile's first: with a difference the page of new ranks comes with none and cannot be left. Then the game's own pages follow: RANK PROGRESSION, new ranks, ribbons, medals, scores. Closing the game (QUIT TO DESKTOP too) in the middle of a match loses that match.
  - **Trophies of the map packs** (numbers of one round): 9C438 and 9C928 are asked once a second; the flamethrower's and the Boltgun's kills are counted with 9CAA8, as the engine does.
  - **Our own rule**: the weekly honor rank (four trophies, "Valor") came from the server's comparison of all players. Here it is the points of one calendar week, Monday to Sunday: 500, 1000, 1750, 2500; kept in `userdata/skirmish_week.txt`.
  - It is saved in the profile of the save in use; with an unlocking cheat on that is the second save (CHEATS), so the player's own stays as it is.
  - The pages postgame_entry and quitgame are small and use the package's short form of sizes ({81, 16 bits}); `edit_package` knows it now, and `edit_packages` edits several pages of one package. The update took a blank out of them in most languages; both spellings are taken.
  - Tests: `rk.sh NAME 1` plays a match of a minute (skirrules.py); `KZ_RANK_TEST="8=12,5=1"` gives twelve kills and a win (not in the Windows player build). On the Deck: `linux/tools/skirtest.sh`.
- **BADGES** (the online page's ALLOWED BADGES): the six badges, ON or OFF, `badge_1` .. `badge_6` in skirmish.txt (1 medic, 2 engineer, 3 tactician, 4 assault, 5 saboteur, 6 scout). A soldier without a badge can always be chosen, as online. A bot whose badge is out gets one that is left, in turn.
- **Bots and the M224-A1** (GitHub issue 192, 31 December 2026): bots got it and put it away for the pistol within a second. What a bot can use is a list in his configuration (class FB38E4, +3C how many, +40 entries `WP_ONLINE_MP_BOT_..`, class FB45A0, the gun's name at +14), compared with the name in the gun's ejector (class F9240C, +6C). All guns of a match are in it but the M224 (`ISA_M1_LMG`): its name is `gun_assault_rifle`. A gap in the original game; its own Skirmish gave bots only the first weapon of their badge, so nobody saw it. Before a fighter gets his weapons, `guns_known()` gives the M224 the name `sta3_lmg`, the other machine gun, for which the list has near and far. Only in the offline match; the gun itself stays as it is. The old text is part of the level's data and must not be freed.
- A badge has its own weapons: with only the shotgun left, engineers have it and all others the StA-18 pistol, which always stays.
- Tests: `tools/bench/skirrules.py`; `KZ_LUA_LOG=1`, `KZ_SKIRMISH_PLAIN=1`, `KZ_SKIRMISH_PAGE_FREE=1` (the page allows everything, the spawn has to sort it out). The log says what each fighter enters with.

## Trophies
TROPHIES is an entry of its own in the main menu, below PC SETTINGS. Its switch is a row like the others (`trophies` in port_settings.txt, 1 at first), only on that page: `gfx_list` leaves it out of the pause menu. See SERVICES.md.

## The frame rate
The engine's vertical-blank handler (v1.00: 0x48660) counts 0xEC1134 down from 2 and lets the next frame go at 0. Above 30 fps the counter is set to 1 before each call; at 120 fps the blanks come twice as often. The engine measures
its time step, so its speed stays the same.

CUTSCENE FRAME RATE (below FRAME RATE; `cut_fps` 30 or 1): ORIGINAL keeps cut scenes, and the 2 s after one, at 30 frames a second, as the console ran them; UNLOCKED lets them run at FRAME RATE and
asks first: the console never ran them faster, and one crashed above 30 until its cause was found and fixed (The Cruiser's Landing Bay: STATUS.md, 19 December 2026); the others were not tried at high rates. The question is the game's own popup (`cut_functions` in port_menu.cpp; "PORTX" asks whether it is due, "PORTU" undoes the choice).

FRAME RATE goes 30, 45, 60, 75, 90, 120, MONITOR (the monitor's refresh, e.g. MONITOR 144; `fps 0`), half of it (MONITOR 72 on 144 Hz; `fps -2`) and UNCAPPED (`fps -1`).
45 keeps the engine's own count of two blanks a frame, with blanks at 89.91 Hz (30: two at 59.94); the others let every blank go, at their rate times 1000/1001. UNCAPPED gives a blank 1000 times a second
from a timer that sleeps only (nothing spins), is never matched to the monitor, and shows each image at once (present mode IMMEDIATE: it may tear). With MAILBOX NVIDIA's driver held a window to the
monitor's 144 Hz. Measured at 1440p in Corinth Sands: 45.0, 74.9, 89.9 fps; UNCAPPED 219 to 221 fps windowless and 203 to 205 in a window (borderless and fullscreen), against 206 with the old limit of 240. The refresh is the one of the mode of the
monitor the window is on (`QueryDisplayConfig`, exact: 59.94 is 60000/1001), looked at again when the window moves.
- **A fixed refresh**: the blanks follow the monitor's own (`D3DKMTWaitForVerticalBlankEvent`) when its refresh is the rate or a whole multiple of it (120 on 120 Hz, 60 or 120 on 240 Hz,
  MONITOR 72 on 144 Hz: every second refresh). Each frame is then shown for the same number of refreshes; with a timer, 120 frames on a 144 Hz monitor show every fifth frame twice.
- **A variable refresh** (G-SYNC, FreeSync, Windows' dynamic refresh) shows each frame when it is presented, so even timing of the frames is all that matters: its blanks follow the
  presents and are not followed. It is recognised by the time between blanks: a whole number of periods with a fixed refresh (more than one when the thread missed some), anything with
  a variable one. Checked over 24 blanks when the monitor is opened and over every 256 blanks while they are followed (26 uneven ones: variable). The development machine's 144 Hz monitor
  is variable: 6.8 to 20.8 ms between blanks with the game closed. The log says which (`display: ...`).
- Otherwise a timer without drift, 59.94 Hz for 30 and 60, 119.88 Hz for 120, the mode's refresh for MONITOR. It waits on a high-resolution timer until 0.6 ms before the blank and spins
  only the rest (before: the last 1.6 ms; the thread now uses 0.14 instead of 0.50 Gcycles/s at 120).
- **Linux** (25 December 2026, linux/src/display_sync.cpp): the kernel says when the screen last began a refresh (`DRM_IOCTL_WAIT_VBLANK`, asked for none further; no special rights, whatever compositor runs). The timer keeps to a whole
  number of refreshes and changes by at most 0.15 ms a frame. The compositor takes the newest finished picture some milliseconds before a refresh; the times at which the GPU finishes frames
  (`VK_EXT_calibrated_timestamps`) are watched and the blanks shifted until that moment lies in the widest gap between them. 30 and 45 also follow a screen that fits only them and not twice as much (30 on 90 Hz): then one blank a frame.
  A variable refresh, a rate that does not fit (60 on 160 Hz), several screens none of which matches, or a driver that does not tell: the timer. `KZ_PRETEND_HZ=90` (tests): a screen of that refresh, negative: a variable one. Tools: build/linux/hold.sh, hold.py, shortrun.sh.
- **A frame limit from outside** (RTSS, the driver, 29 December 2026): recognised by its holding nearly every present back, and by holding those less that are handed over later on purpose (30 December 2026, issue 169); the blanks, the game's step and INPUT DELAY REDUCED then keep to its rhythm until it is gone (`pacing.cpp`, the log says "pacing: a frame limit from outside"). FRAME RATE should be at or above it. The own limit needs no second one.
- **When a picture goes out** (the same day): as long after the moment it shows as nearly all of the last ones needed, at most half a frame or 8 ms; with a followed fixed refresh not right before one. `KZ_PACING=0`: at once, as before.
- `KZ_DISPLAY_SYNC=0` keeps to the timer; `KZ_DISPLAY_SYNC=1` follows the main monitor also without a window (measurements; runs with `KZ_NO_WINDOW` keep to the timer otherwise).
  `KZ_PRESENT_LOG=1` logs the time of every flip, present and followed blank (`build/runs/pace.py RUN` counts the refreshes between flips).

## Quit to desktop
QUIT TO DESKTOP is the last entry of the main menu (below CREDITS) and of the pause menu (below OPTIONS). It opens the game's own popup (`popupgeneric.jsp`, "Are you sure you want to close
the game?"); OK calls `ceTrace("PORTQ")`, which asks the game to quit the way closing the window does (`sysutil_request_exit`: the system event 0x0101; the game saves what it saves and
exits). In the pause menu it is `gMenu[5]`; a developer build would put its debug entries there, the retail game has none.

## Field of view
The game's cameras are data (class 0xF61B84): `+68` zoom, `+6C` the horizontal angle of the world, `+70` the one of weapon and arms. The soldier's camera has 80 and 60, a weapon's sights have their own at `+C` of each sight setting (a pistol 70 and 50). `camera_angles` in `kbm.cpp` changes
these numbers for the player's camera and for the sights of the weapon in hand, and the engine goes from one to the other by itself. FIELD OF VIEW, WEAPON FOV and AIMING FOV stand for 80, 60 and 70; everything else changes in proportion. Telescopic sights (less than 40 degrees) keep their power.
The camera copies its angle (`+130`) when a level begins, so that copy is changed as well. The mouse stays exact (measured at 110 degrees: 0.0001 degrees per frame). Cut scenes and tanks are not changed.
Since the evening of 30 December 2026 mounted guns and exoskeletons follow too (`ride_angles`, `ride_cameras` in kbm.cpp). Their cameras have data of their own: a machine gun 80 for the world and for itself (settings +98), zoomed in 50 (settings +1CC, +C); an exoskeleton 80 for the world and 60 for the cockpit,
zoomed in 30; The Cruiser's anti-air gun 90. FIELD OF VIEW counts for the plain views, WEAPON FOV for the exoskeleton's cockpit (a machine gun is drawn with the world's angle), AIMING FOV for a gun's zoom; an exoskeleton's zoom keeps its power as a telescopic sight. The angles are set when a gun is first drawn,
before anyone gets on: set later, the view went to 80 on the way there and jumped. A saved game brings along the angle that was chosen when it was made; the chosen one is put in its place as soon as the level runs (before, only the first aiming did that).

## Aspect ratio
16:9 has 640x360, 854x480 and 960x540 below the console's size since 23 December 2026 (RENDERER.md, "Below 1280x720"); the other shapes begin at 720 lines or more.

The engine always draws a picture of 1280x720; the renderer makes every surface as much wider and higher as the player's picture is (`res_x`, `res_y` in `gpu/memory.h`; the same at 16:9). What makes it a wide view and not a wide picture:
- `aspect.cpp`: `sub_002772E8` returns the shape of the picture to the camera, the culling and the projection. `sub_002F6750` divides the angle from side to side by it to get the one from top to bottom; for a wide picture it goes on with 16:9, so top to bottom stays. FIELD OF VIEW keeps its meaning.
- `flat_draw` in `gpu/state.cpp`: what is drawn flat goes through a matrix that no camera of the world has: pixels to the page (HUD, films, layers) or a camera of 40 degrees 989 units before the page (menus). It is put on a 16:9 page in the middle, except whole layers, post effects, fades, and what is larger than the page. A film gets black sides.
- The HUD works out places in the world with the view it is handed: `sub_0027FB88` gets a copy with a 16:9 view.
- `KZ_ASPECT` = 0..4 (AUTO, 16:9, 16:10, 21:9, 32:9) with `KZ_HEIGHT` for a run (`KZ_HEIGHT` alone means 16:9); `KZ_SCREEN=WxH` pretends a screen, `KZ_INTEGRATED=1` graphics built into the processor (then at most 1080 lines and post effects ORIGINAL until the player chooses); `KZ_FLAT_LOG=1` lists each kind of flat draw once and where it was put.

## Settings
`userdata/port_settings.txt`: `msaa` 0 (ORIGINAL), 2, 4, 8; `post_resolution` 0 (ORIGINAL), 720, 1080 (until the player chooses), 1440, 2160; `motion_blur`, `depth_of_field`, `bloom`, `lens_reflections`, `film_grain`, `color_grading`, `vignette` 1 or 0; `fps` also 45, 75, 90, -1 (UNCAPPED); `counter` 0, 1 (FPS), 2 (DETAILED); `display` 0 (window), 1 (borderless, the default), 2 (fullscreen); `vibration` 1 or 0; `aspect` 0 (AUTO, the default), 1 (16:9), 2 (16:10), 3 (21:9), 4 (32:9); `resolution` the number of lines (0 until the player chooses; with another shape the nearest one is used); `fps` 30, 60 (until the player chooses), 120, 0 (MONITOR), -2 (half of it); `fov` 60..110 (80); `weapon_fov` 40..90 (60); `aim_fov` 40..100 (70). `KZ_HEIGHT` and `KZ_FPS` override for one run, and such a run does not change the file.
For tests the live word `gfx/ROW/STEPS` moves a row, counted from 0. `give/NAME` stops the game when the section does not have that weapon.
