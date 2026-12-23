# PC SETTINGS in the main menu; GRAPHICS, POST PROCESSING, MOUSE AND KEYBOARD and CONTROLLER in the pause menu's OPTIONS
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

**The graphics page** has one row per entry of `settings` in `port_settings.cpp`, in the style of the game's own button mapping (`ArrowedListbox`): `< 1920X1080 >`. Each value is a list with a single entry whose caption the port changes; left and right never reach the list but
`kbm_menu_side`, which also repeats them while they are held. `PORTD`: was left or right pressed, `PORTG2`: move row 2 that way, `PORTT2`: its text, `PORTR`: the angles of the console again. This dialect of Lua ignores new globals, so the page asks `IsVisible()` of its list instead of keeping a flag.
The controls page (INPUT.md) uses `PORTK5` (row 5 pressed), `PORTV5` (its value as text), `PORTC` (did a value change), `PORTS0.2` and `PORTs` (mouse sensitivity), `PORTW0.2` and `PORTw` (vehicle sensitivity, the second slider; the action rows are numbered after both). Its rows come from `kbm_row_label`.

**The controller page** (CONTROLLER) is another list of the same kind, `listPortPad`, with the rows from `GFX_PAD` on (VIBRATION, INPUT DELAY), and **POST PROCESSING** one more, `listPortPost`, from `GFX_POST` on; `GD` sends
their numbers counted over all lists. The pause menu's OPTIONS had places for six entries (`item0` to `item5`, tags 10 to 15); ours add a seventh, `item6`. An entry without a place stops the page's script.

## MSAA and POST PROCESSING
MSAA (GRAPHICS, below RESOLUTION): ORIGINAL (the console's two samples with its filter), OFF (one sample, since 22 December 2026), 2X, 4X, 8X (RENDERER.md). OFF is not faster. AMD cards that misread multisampled depth (RX 6600, RX 6800 XT and their relatives) show OFF and pass over the values that would bring the lines back. POST PROCESSING: RESOLUTION (ORIGINAL 640x360, up to the size of the picture), and MOTION BLUR,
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
- `KZ_DISPLAY_SYNC=0` keeps to the timer; `KZ_DISPLAY_SYNC=1` follows the main monitor also without a window (measurements; runs with `KZ_NO_WINDOW` keep to the timer otherwise).
  `KZ_PRESENT_LOG=1` logs the time of every flip, present and followed blank (`build/runs/pace.py RUN` counts the refreshes between flips).

## Quit to desktop
QUIT TO DESKTOP is the last entry of the main menu (below CREDITS) and of the pause menu (below OPTIONS). It opens the game's own popup (`popupgeneric.jsp`, "Are you sure you want to close
the game?"); OK calls `ceTrace("PORTQ")`, which asks the game to quit the way closing the window does (`sysutil_request_exit`: the system event 0x0101; the game saves what it saves and
exits). In the pause menu it is `gMenu[5]`; a developer build would put its debug entries there, the retail game has none.

## Field of view
The game's cameras are data (class 0xF61B84): `+68` zoom, `+6C` the horizontal angle of the world, `+70` the one of weapon and arms. The soldier's camera has 80 and 60, a weapon's sights have their own at `+C` of each sight setting (a pistol 70 and 50). `camera_angles` in `kbm.cpp` changes
these numbers for the player's camera and for the sights of the weapon in hand, and the engine goes from one to the other by itself. FIELD OF VIEW, WEAPON FOV and AIMING FOV stand for 80, 60 and 70; everything else changes in proportion. Telescopic sights (less than 40 degrees) keep their power.
The camera copies its angle (`+130`) when a level begins, so that copy is changed as well. The mouse stays exact (measured at 110 degrees: 0.0001 degrees per frame). Cut scenes, mounted guns and vehicles are not changed.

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
