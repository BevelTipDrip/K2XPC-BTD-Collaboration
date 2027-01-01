// Settings of the port itself: what the "PC SETTINGS" pages change. Kept as text in userdata/port_settings.txt; KZ_HEIGHT and KZ_FPS override them for a run.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <string>
struct PortSettings { int width = 1280, height = 720; int fps = 30; int fov = 80; int weapon_fov = 60; int aim_fov = 70; bool direct_input = true; int display = 1; bool vibration = true; int counter = 0; int msaa = 0, post_height = 0; unsigned fx_off = 0; int cut_fps = 30; bool trophies = true; int shadows = 0, lod = 100; }; // cut_fps: 30 cut scenes at the console's rate (ORIGINAL), 1 at FRAME RATE (UNLOCKED) // fps: 30, 45, 60, 75, 90, 120, 0 the monitor's refresh, -2 half of it, -1 UNCAPPED, FPS_VRR, FPS_CUSTOM. counter: 0 off, 1 FPS, 2 DETAILED // display: 0 a window, 1 borderless over the whole monitor, 2 exclusive fullscreen // direct_input: the controller turns the view in every frame, as the mouse does (kbm.cpp); off: the console's 15 Hz // these are what the console does. The last three are horizontal angles: the world, the weapon and arms, the world while aiming
extern std::atomic<int> shot_live;                                     // tests: the next frame goes to live_N.bmp (gpu/state.cpp)
constexpr int FPS_VRR = -3; // FRAME RATE: VRR: a little below the most the screen can do. At its own rate a screen with G-Sync or FreeSync falls back to fixed refreshes, and a picture that comes late waits for the next of them
constexpr int FPS_CUSTOM = -4; // FRAME RATE: CUSTOM: the player's own number, typed in the launcher (CUSTOM FPS CAP), to a thousandth: custom_fps in port_settings.txt, in thousandths, 59997 for 59.997. A beat that gives way to a late frame (gcm.cpp), the same on every system: it does not follow the screen
constexpr int CAP_LEAST = 30000, CAP_MOST = 1000000;
double custom_fps();                                                   // that number; any thread and without a lock
int cap_read(const std::filesystem::path& settings);                   // the launcher: the number in this port_settings.txt, 60000 without one
bool cap_write(const std::filesystem::path& settings, int thousandths); // puts it there and leaves the rest of the file as it is
int cap_parse(const std::wstring& text);                               // "59.997", "59,997", " 60 fps": thousandths; 0: not a number from 30 to 1000
std::string cap_text(double fps);                                      // "59.997", "60"
// Menus, loading screens and films: at most `most` frames a second, whatever FRAME RATE says (0: no such limit). A rate that is no higher stays as it is. display: the screen's refresh rate, 0 when it is not known; custom: custom_fps()
inline int menu_rate(int fps, double display, double custom, int most) {
    const double rate = fps == -1 || fps == FPS_VRR ? 1e9 : fps == FPS_CUSTOM ? custom : fps == 0 || fps == -2 ? (display > 1 ? display : 60) / (fps ? 2 : 1) : fps; return most > 0 && rate > most + 1 ? most : fps; // + 1: a screen of 60.1 Hz goes on being followed
}
inline double vrr_rate(double hz) { return hz > 40 ? std::floor(hz * .9875 + .01) : 60; } // 240: 237, 165: 162, 144: 142
PortSettings port_settings();                                          // any thread
void port_settings_load();
bool gpu_integrated();                                                 // gpu/vk.cpp: no graphics card of its own, only what is built into the processor. Makes a Vulkan instance: not for every frame
// The rows of the pages DISPLAY (up to GFX_QUALITY), GRAPHICS (up to GFX_PAD), CONTROLLER (up to GFX_ACCESS), ACCESSIBILITY (up to GFX_CHEATS), CHEATS (up to GFX_TROPHIES; from GFX_LEVELS on in the main menu only) and TROPHIES > OPTIONS, each a value between two arrows; SATURATION, SHADOW DISTANCE, LEVEL OF DETAIL, CHARACTER DETAIL and VIBRATION STRENGTH are sliders
#ifdef _WIN32
#define GFX_LINUX_ROWS
#else
#define GFX_LINUX_ROWS GFX_LEAD, // LEAD BEFORE REFRESH: only where the frames follow the screen's own refresh
#endif
enum { GFX_DISPLAY, GFX_ASPECT, GFX_RESOLUTION, GFX_FPS, GFX_CUT_FPS, GFX_AHEAD, GFX_WAIT, GFX_RESERVE, GFX_PRESENT, GFX_LINUX_ROWS GFX_COUNTER, GFX_SATURATION, GFX_HDR, GFX_HDR_WHITE, GFX_HDR_PEAK, GFX_FOV, GFX_WEAPON_FOV, GFX_AIM_FOV, GFX_QUALITY, GFX_MSAA = GFX_QUALITY, GFX_SHADOWS, GFX_SHADOW_RANGE, GFX_SHADOW_STEADY, GFX_SHADOW_EDGE, GFX_SHADOW_SOFT, GFX_LOD, GFX_CHARACTERS, GFX_POST_RES, GFX_MOTION, GFX_DOF, GFX_BLOOM, GFX_LENS, GFX_GRAIN, GFX_COLOR, GFX_VIGNETTE, GFX_PAD, GFX_VIBRATION = GFX_PAD, GFX_INPUT, GFX_GYRO, GFX_GYRO_TYPE, GFX_GYRO_SENS, GFX_ZONE_LEFT, GFX_ZONE_RIGHT, GFX_ACCESS, GFX_HEAD_BOB = GFX_ACCESS, GFX_STRENGTH, GFX_CHEATS, GFX_AMMO = GFX_CHEATS, GFX_GRENADES, GFX_GOD, GFX_CROSSHAIR, GFX_LEVELS, GFX_ELITE, GFX_TROPHIES, GFX_ROWS };
// shadows: the width of the largest shadow map, 0: as many times the console's 1024 as the picture is larger. lod: how far detail reaches, in per cent of the console's (spurs.cpp, detail_view)
// GFX_ZONE_LEFT, GFX_ZONE_RIGHT: how far a stick may stand off its middle without doing anything, per cent, 0 the console's 29 (stick_zone.h)
// GFX_GYRO: 0 off, 1 while looking through a weapon's sights and in vehicles, whose guns always aim, 2 always. It turns the view as INPUT DELAY: REDUCED does the stick, so the two go together. GFX_GYRO_TYPE: 0 player space, 1 world space (gyro.h). GFX_GYRO_SENS: how far the view turns for the controller's own turn, per cent
// msaa: 0 the console's two samples and its filter, 2, 4, 8 (1, one sample shown, only for tests: KZ_MSAA=1; it was no faster). post_height: 0 the console's 640x360, or the lines of the pictures the post effects work on. fx_off: gpu/post.h, GFX_MOTION is bit 0 and so on
void display_mode_changed(); // gpu/vk.cpp: the window takes the new DISPLAY MODE
void picture_shape_changed(); // gpu/vk.cpp: a window takes the shape of the picture
void pad_rumble_stop();     // input.cpp: all motors off
extern std::atomic<unsigned> msaa_unsafe;                              // samples (2 | 4 | 8) this card cannot be trusted with (gpu/depth_test.cpp): the menu shows OFF for them and passes them over
const char* gfx_label(int row);
std::string gfx_value(int row);
int gfx_now(int row);                                                  // a row's value as it is kept; any thread and without a lock
unsigned frames_ahead();                                               // FRAMES AHEAD: how many frames the game may be ahead of the card, 0 to 2 (kept as -1, 1, 2; 0 is AUTO). KZ_FRAMES_AHEAD=0 .. 4 overrides it. Any thread and without a lock
// PRESENT MODE: how a picture gets to the screen (gpu/vk.cpp, swap_create). 0 AUTO: each at once where nothing of ours holds the rate (UNCAPPED, VRR), else 1 MAILBOX: at each refresh the newest, one that came before it in the same refresh is never seen. 2 FIFO: each waits for
// a refresh of its own; none is lost, and one that waits is older. The Steam Deck makes everything FIFO while its own frame limit is on, whatever is chosen here
// FRAME RESERVE: how long a done frame waits before it is handed over, per cent of a frame's time, so that one that takes longer does not show (gpu/vk.cpp: pace_take, beat_steer, line_right; linux/src/display_sync.cpp: choose). 0 to 100; -1 AUTO; -2: AUTO where
// nothing else was said (KZ_PRESENT_RESERVE not set: development), which is a whole frame behind a limiter, as before there was a choice. KZ_PRESENT_RESERVE=0, 1 (100 %) or per cent overrides the menu, "auto" (our releases) leaves it to it
inline int frame_reserve() { static const int given = [] { const char* e = getenv("KZ_PRESENT_RESERVE"); if (!e) return -2; if (*e == 'a') return -1; const int v = atoi(e); return v <= 1 ? std::max(v, 0) * 100 : std::min(v, 100); }(); if (given >= 0) return given; const int s = gfx_now(GFX_RESERVE); return s > 0 ? s : s < 0 ? 0 : given; }
// AUTO at a rate of the game's own, where the frames do not follow the screen: a quarter of a frame, at most 4 ms, at least `least`. With 1 ms at 60, a card that took 1.5 ms longer showed, and a screen with G-Sync went to and fro between one and two refreshes a picture
// (kb, fixed-refresh-60-2026-12-30)
inline double reserve_auto(double frame, double least) { return std::max(least, std::min(frame * .25, 4e6)); }
inline double reserve_ns(double frame, double usual) { const int p = frame_reserve(); return p < 0 ? usual : p ? frame * p / 100 : std::min(usual, 1e6); } // at a rate of the game's own. frame: a frame's time; usual: what AUTO is there
// LEAD BEFORE REFRESH: how long before the screen's refresh a frame is handed over, ns (KZ_BEAT=3, Linux). AUTO 9 ms: measured on the Steam Deck at 60 Hz, where the compositor chooses the picture 2 to 5 ms before the refresh and takes note of a frame up to 4 ms after our call
inline double refresh_lead() { static const double given = [] { const char* e = getenv("KZ_LEAD"); return e && *e != 'a' ? atof(e) * 1e6 : 0.; }(); if (given > 0) return given;
#ifndef _WIN32
    if (const int v = gfx_now(GFX_LEAD)) return v * 1e6;
#endif
    return 9e6; }
// INPUT WAIT: at a rate of the game's own the main thread waits before the camera reads the input (input_soon, gcm.cpp). AUTO (0): as late as it can, with 0.4 to 3 ms to spare; ms: at least so many to spare, and no wait where there is not that much; below 0: no wait
inline double input_spare() { return gfx_now(GFX_WAIT); }
unsigned shadow_soft();                                                // SHADOW EDGES and SHADOW SOFTENING DISTANCE: in how many of the sun's maps, from the nearest on, the edges are soft (gpu/shader_fp.cpp, soft_shadow); 0: ORIGINAL; any thread
bool shadow_steady();                                                  // STEADY SHADOWS: every step of the sun's shadows as sharp as the nearest (gpu/pipeline.cpp); any thread and without a lock
void gfx_step(int row, int way);                                       // the next value (1) or the one before (-1); saved at once. Resolution and frame rate go round, angles stop at their limits
bool gfx_cut_warning();                                                // true once after CUTSCENE FRAME RATE was set to UNLOCKED: the menu asks whether the player means it
void gfx_cut_original();                                               // the answer was no
float picture_shape();                                                 // width / height of the picture: 16 / 9, or what ASPECT RATIO makes it. Any thread
constexpr int GFX_SLIDERS = 5; constexpr int gfx_slider_row(int k) { return k == 0 ? GFX_LOD : k == 1 ? GFX_SATURATION : k == 2 ? GFX_SHADOW_RANGE : k == 3 ? GFX_CHARACTERS : GFX_STRENGTH; }
constexpr bool gfx_is_slider(int row) { for (int k = 0; k < GFX_SLIDERS; k++) if (gfx_slider_row(k) == row) return true; return false; }
bool head_bob();                                                       // HEAD BOB: OFF the view does not follow the walking animation (head_bob.cpp)
int vibration_percent();                                               // how strong the controller vibrates: 0 with VIBRATION OFF, 100 as in the game. VIBRATION STRENGTH at 0 is VIBRATION OFF; what it was before is kept
float gfx_slider(int row); void gfx_slider(int row, float v); int gfx_slider_steps(int row); int lod_percent(); int shadow_percent(); int character_percent(); // one of them as a place on its slider, 0..1; the steps between both ends; LEVEL OF DETAIL's value for the visibility program and SHADOW DISTANCE's (shadow_range.cpp) and CHARACTER DETAIL's (soldier_detail.cpp), any thread and without a lock
// GFX_SATURATION: how strong the colours of the whole picture are, per cent, 100 the game's own. Applied as the picture goes to the screen (gpu/saturation.cpp); at 100 nothing is done at all
// GFX_HDR: 1 the picture goes to the screen as HDR10, if the screen shows HDR (gpu/hdr.cpp). GFX_HDR_WHITE, GFX_HDR_PEAK: how bright white and the brightest lights are, nits; 0 AUTO: the desktop's white, the screen's peak
void gfx_default();                                                    // the angles of the console
