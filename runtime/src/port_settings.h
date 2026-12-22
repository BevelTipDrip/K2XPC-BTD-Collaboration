// Settings of the port itself: what the "PC SETTINGS" pages change. Kept as text in userdata/port_settings.txt; KZ_HEIGHT and KZ_FPS override them for a run.
#pragma once
#include <atomic>
#include <string>
struct PortSettings { int width = 1280, height = 720; int fps = 30; int fov = 80; int weapon_fov = 60; int aim_fov = 70; bool direct_input = true; int display = 1; bool vibration = true; int counter = 0; int msaa = 0, post_height = 0; unsigned fx_off = 0; int cut_fps = 30; bool trophies = true; }; // cut_fps: 30 cut scenes at the console's rate (ORIGINAL), 1 at FRAME RATE (UNLOCKED) // fps: 30, 45, 60, 75, 90, 120, 0 the monitor's refresh, -2 half of it, -1 UNCAPPED. counter: 0 off, 1 FPS, 2 DETAILED // display: 0 a window, 1 borderless over the whole monitor, 2 exclusive fullscreen // direct_input: the controller turns the view in every frame, as the mouse does (kbm.cpp); off: the console's 15 Hz // these are what the console does. The last three are horizontal angles: the world, the weapon and arms, the world while aiming
PortSettings port_settings();                                          // any thread
void port_settings_load();
bool gpu_integrated();                                                 // gpu/vk.cpp: no graphics card of its own, only what is built into the processor. Makes a Vulkan instance: not for every frame
// The rows of the pages GRAPHICS (up to GFX_POST), POST PROCESSING (up to GFX_PAD), CONTROLLER (up to GFX_TROPHIES) and TROPHIES > OPTIONS, each a value between two arrows
enum { GFX_DISPLAY, GFX_ASPECT, GFX_RESOLUTION, GFX_MSAA, GFX_FPS, GFX_CUT_FPS, GFX_COUNTER, GFX_FOV, GFX_WEAPON_FOV, GFX_AIM_FOV, GFX_POST, GFX_POST_RES = GFX_POST, GFX_MOTION, GFX_DOF, GFX_BLOOM, GFX_LENS, GFX_GRAIN, GFX_COLOR, GFX_VIGNETTE, GFX_PAD, GFX_VIBRATION = GFX_PAD, GFX_INPUT, GFX_TROPHIES, GFX_ROWS };
// msaa: 0 the console's two samples and its filter, 2, 4, 8 (1, one sample shown, only for tests: KZ_MSAA=1; it was no faster). post_height: 0 the console's 640x360, or the lines of the pictures the post effects work on. fx_off: gpu/post.h, GFX_MOTION is bit 0 and so on
void display_mode_changed(); // gpu/vk.cpp: the window takes the new DISPLAY MODE
void picture_shape_changed(); // gpu/vk.cpp: a window takes the shape of the picture
void pad_rumble_stop();     // input.cpp: all motors off
extern std::atomic<unsigned> msaa_unsafe;                              // samples (2 | 4 | 8) this card cannot be trusted with (gpu/depth_test.cpp): the menu shows OFF for them and passes them over
const char* gfx_label(int row);
std::string gfx_value(int row);
void gfx_step(int row, int way);                                       // the next value (1) or the one before (-1); saved at once. Resolution and frame rate go round, angles stop at their limits
bool gfx_cut_warning();                                                // true once after CUTSCENE FRAME RATE was set to UNLOCKED: the menu asks whether the player means it
void gfx_cut_original();                                               // the answer was no
float picture_shape();                                                 // width / height of the picture: 16 / 9, or what ASPECT RATIO makes it. Any thread
void gfx_default();                                                    // the angles of the console
